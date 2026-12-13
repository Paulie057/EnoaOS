// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "acpi.h"
#include "../../../common/acpi_shutdown.h"
#include "../../../common/firmware_validation.h"
#include "cpu.h"
#include "pic.h"
#include "../../mm/pmm.h"
#include "../../mm/vmm.h"
#include "../../lib/string.h"
#include "../../lib/print.h"
#include "../../panic.h"

namespace {

struct [[gnu::packed]] Rsdp {
    char     signature[8];
    uint8_t  checksum;
    char     oem_id[6];
    uint8_t  revision;
    uint32_t rsdt;
    uint32_t length;
    uint64_t xsdt;
    uint8_t  ext_checksum;
    uint8_t  reserved[3];
};

struct [[gnu::packed]] GenericAddress { uint8_t space, width, offset, access; uint64_t address; };

struct [[gnu::packed]] Fadt {
    acpi::SdtHeader h;
    uint32_t firmware_ctrl, dsdt;
    uint8_t  reserved0, preferred_pm_profile;
    uint16_t sci_int;
    uint32_t smi_cmd;
    uint8_t  acpi_enable, acpi_disable, s4bios_req, pstate_cnt;
    uint32_t pm1a_evt, pm1b_evt, pm1a_cnt, pm1b_cnt, pm2_cnt, pm_tmr, gpe0, gpe1;
    uint8_t  pm1_evt_len, pm1_cnt_len, pm2_cnt_len, pm_tmr_len, gpe0_len, gpe1_len, gpe1_base, cst_cnt;
    uint16_t p_lvl2_lat, p_lvl3_lat, flush_size, flush_stride;
    uint8_t  duty_offset, duty_width, day_alarm, mon_alarm, century;
    uint16_t iapc_boot_arch;
    uint8_t  reserved1;
    uint32_t flags;
    GenericAddress reset_reg;
    uint8_t  reset_value;
    uint16_t arm_boot_arch;
    uint8_t  minor_version;
    uint64_t x_firmware_ctrl, x_dsdt;
};

acpi::Info g;
const acpi::SdtHeader* tables[32];
const Fadt* fadt;
uint16_t slp_typ_a, slp_typ_b;

template <typename T> const T* phys(uint64_t p) { return (const T*)pmm::phys_to_virt(p); }

const enoa::BootInfo* boot_info;
bool range(uint64_t p,uint64_t n){
    return firmware::acpi_range((const enoa::MemRegion*)boot_info->mem_regions,boot_info->mem_count,p,n);
}
const acpi::SdtHeader* checked_table(uint64_t addr){
    if(!range(addr,sizeof(acpi::SdtHeader)))return nullptr;
    auto* t=phys<acpi::SdtHeader>(addr);
    if(!firmware::table_length(t->length)||!range(addr,t->length)||
       !firmware::checksum((const uint8_t*)t,t->length))return nullptr;
    return t;
}

void parse_madt(const acpi::SdtHeader* h) {
    auto* base = (const uint8_t*)h;
    if(!firmware::madt_layout(base,h->length))panic("ACPI: neplatne MADT zaznamy");
    g.lapic_phys = *(const uint32_t*)(base + 36);
    for (uint32_t off = 44; off + 2 <= h->length;) {
        uint8_t type = base[off], len = base[off + 1];
        if (len < 2) break;
        const uint8_t* e = base + off;
        switch (type) {
        case 0:  // processor local APIC
            if ((*(const uint32_t*)(e + 4) & 3) && g.cpu_count < 64) g.cpu_apic_ids[g.cpu_count++] = e[3];
            break;
        case 1:  // IOAPIC
            if (g.ioapic_count < 8) g.ioapics[g.ioapic_count++] = {e[2], *(const uint32_t*)(e + 4), *(const uint32_t*)(e + 8)};
            break;
        case 2:  // interrupt source override
            if (g.override_count < 16) g.overrides[g.override_count++] = {e[3], *(const uint32_t*)(e + 4), *(const uint16_t*)(e + 8)};
            break;
        case 5:  // 64-bit LAPIC address override
            g.lapic_phys = *(const uint64_t*)(e + 4);
            break;
        }
        off += len;
    }
}

// Find \_S5 package in the DSDT AML without a full interpreter (classic trick).
void parse_s5(const acpi::SdtHeader* dsdt) {
    if(!dsdt||memcmp(dsdt->signature,"DSDT",4))return;
    auto* p=(const uint8_t*)dsdt+sizeof(acpi::SdtHeader);
    g.has_s5=firmware::s5_package(p,dsdt->length-sizeof(acpi::SdtHeader),slp_typ_a,slp_typ_b);
}

} // namespace

namespace acpi {

const Info& info() { return g; }

const SdtHeader* find(const char sig[4]) {
    for (uint32_t i = 0; i < g.table_count; i++)
        if (!memcmp(tables[i]->signature, sig, 4)) return tables[i];
    return nullptr;
}

void init(const enoa::BootInfo* bi) {
    boot_info=bi;
    uint64_t rsdp_phys=bi->rsdp_phys;
    g.lapic_phys = 0xFEE00000;
    if(!range(rsdp_phys,20))panic("ACPI: RSDP mimo ACPI pamet");
    auto* rsdp=phys<Rsdp>(rsdp_phys);
    if(memcmp(rsdp->signature,"RSD PTR ",8)||!firmware::checksum((const uint8_t*)rsdp,20))
        panic("ACPI: neplatne RSDP");
    if(rsdp->revision>=2){
        if(!range(rsdp_phys,sizeof(Rsdp))||rsdp->length<sizeof(Rsdp)||
           rsdp->length>firmware::MAX_RSDP||!range(rsdp_phys,rsdp->length)||
           !firmware::checksum((const uint8_t*)rsdp,rsdp->length))
            panic("ACPI: neplatne rozsirene RSDP");
    }
    memcpy(g.oem,rsdp->oem_id,6);
    g.revision=rsdp->revision;
    bool x=rsdp->revision>=2&&rsdp->xsdt;
    auto* root=checked_table(x?rsdp->xsdt:rsdp->rsdt);
    if(!root||memcmp(root->signature,x?"XSDT":"RSDT",4)||!firmware::root_layout(root->length,x))
        panic("ACPI: neplatne RSDT/XSDT");
    uint32_t n=(root->length-sizeof(SdtHeader))/(x?8:4);
    auto* entries=(const uint8_t*)root+sizeof(SdtHeader);
    for(uint32_t i=0;i<n&&g.table_count<32;i++){
        uint64_t addr=0;
        memcpy(&addr,entries+i*(x?8:4),x?8:4);
        auto* t=checked_table(addr);
        if(!t)continue;
        tables[g.table_count]=t;
        memcpy(g.tables[g.table_count],t->signature,4);
        g.tables[g.table_count][4]=0;
        g.table_count++;
    }
    if(auto* madt=find("APIC"))parse_madt(madt);
    else panic("ACPI: chybi platne MADT");
    fadt=(const Fadt*)find("FACP");
    // All legacy power registers through Flags must be present.
    if(fadt&&fadt->h.length<116)fadt=nullptr;
    if(fadt){
        g.power=platform_acpi::power((const uint8_t*)fadt,fadt->h.length);
        g.fixed_power=platform_acpi::fixed_power((const uint8_t*)fadt,fadt->h.length);
        uint64_t dsdt=(fadt->h.length>=148&&fadt->x_dsdt)?fadt->x_dsdt:fadt->dsdt;
        if(dsdt)parse_s5(checked_table(dsdt));
    }
    if(auto* table=find("MCFG"))g.mcfg=platform_acpi::mcfg((const uint8_t*)table,table->length);
}

uint32_t isa_irq_to_gsi(uint8_t irq, uint16_t* flags) {
    for (uint32_t i = 0; i < g.override_count; i++)
        if (g.overrides[i].source == irq) { if (flags) *flags = g.overrides[i].flags; return g.overrides[i].gsi; }
    if (flags) *flags = 0;
    return irq;
}

void shutdown() {
    cpu::cli();
    if (fadt && g.has_s5) {
        auto p = acpi_shutdown::ports((const uint8_t*)fadt, fadt->h.length);
        if (p.valid) {
            uint16_t a = cpu::inw(p.a);
            if (a != 0xffff && !acpi_shutdown::sci_enabled(a) && p.smi && p.enable) {
                cpu::outb(p.smi, p.enable);
                for (int i = 0; i < 300; ++i) {
                    a = cpu::inw(p.a);
                    if (a == 0xffff || acpi_shutdown::sci_enabled(a)) break;
                    pit::wait_ms(10);
                }
            }
            uint16_t b = p.b ? cpu::inw(p.b) : 0;
            if (acpi_shutdown::sci_enabled(a) && b != 0xffff) {
                // Preserve SCI_EN and other control bits; program sleep type
                // before asserting SLP_EN in the firmware-defined blocks.
                uint16_t value_a = acpi_shutdown::sleep_value(a, slp_typ_a, false);
                uint16_t value_b = acpi_shutdown::sleep_value(b, slp_typ_b, false);
                cpu::outw(p.a, value_a);
                if (p.b) cpu::outw(p.b, value_b);
                cpu::outw(p.a, value_a | 0x2000);
                if (p.b) cpu::outw(p.b, value_b | 0x2000);
            } else kprintf("ACPI: PM1 shutdown refused (SCI or register unavailable)\n");
        }
    }
    pit::wait_ms(100);
    cpu::outw(0x604, 0x2000);   // QEMU fallbacks
    cpu::outw(0xB004, 0x2000);
    pit::wait_ms(100);
    kprintf("Vypnuti selhalo - muzes vypnout pocitac.\n");
    cpu::halt_forever();
}

void reboot() {
    cpu::cli();
    if (fadt) {
        const auto& reset = g.fixed_power.reset;
        if (reset.state == platform_acpi::RegState::Io) {
            cpu::outb(uint16_t(reset.address), fadt->reset_value);
            pit::wait_ms(50);
        } else if (reset.state == platform_acpi::RegState::Memory) {
            auto* reg = static_cast<volatile uint8_t*>(vmm::map_mmio(reset.address, 1));
            *reg = fadt->reset_value;
            pit::wait_ms(50);
        }
    }
    cpu::outb(0xCF9, 0x02);                   // PCI reset control: hard reset (Intel/AMD chipsets)
    pit::wait_ms(1);
    cpu::outb(0xCF9, 0x06);
    pit::wait_ms(50);
    // Never touch the legacy reset port when the firmware excludes i8042.
    if(g.power.legacy_i8042_allowed()){
        for(unsigned i=0;i<100000;i++){
            uint8_t status=cpu::inb(0x64);
            if(status==0xff)break;
            if(!(status&2)){cpu::outb(0x64,0xfe);pit::wait_ms(50);break;}
            cpu::pause();
        }
    }
    struct [[gnu::packed]] { uint16_t l; uint64_t b; } null_idt{0, 0};
    asm volatile("lidt %0; int3" :: "m"(null_idt)); // triple fault as last resort
    cpu::halt_forever();
}

}
