// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "acpi.h"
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

bool checksum_ok(const void* p, uint32_t len) {
    uint8_t sum = 0;
    for (uint32_t i = 0; i < len; i++) sum += ((const uint8_t*)p)[i];
    return sum == 0;
}

void parse_madt(const acpi::SdtHeader* h) {
    auto* base = (const uint8_t*)h;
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
    auto* p = (const uint8_t*)dsdt + sizeof(acpi::SdtHeader);
    uint32_t len = dsdt->length - sizeof(acpi::SdtHeader);
    for (uint32_t i = 0; i + 4 < len; i++) {
        if (memcmp(p + i, "_S5_", 4)) continue;
        if (!(i >= 1 && (p[i - 1] == 0x08 || (i >= 2 && p[i - 2] == 0x08 && p[i - 1] == '\\')))) continue;
        const uint8_t* q = p + i + 4;
        if (*q++ != 0x12) continue;            // PackageOp
        q += ((*q & 0xC0) >> 6) + 1;           // PkgLength
        q++;                                   // NumElements
        auto read = [&](uint16_t& out) {
            if (*q == 0x0A) { q++; out = *q++; }       // BytePrefix
            else if (*q == 0x00 || *q == 0x01) { out = *q++; } // ZeroOp / OneOp
            else out = *q++;
        };
        read(slp_typ_a); read(slp_typ_b);
        g.has_s5 = true;
        return;
    }
}

} // namespace

namespace acpi {

const Info& info() { return g; }

const SdtHeader* find(const char sig[4]) {
    for (uint32_t i = 0; i < g.table_count; i++)
        if (!memcmp(tables[i]->signature, sig, 4)) return tables[i];
    return nullptr;
}

void init(uint64_t rsdp_phys) {
    g.lapic_phys = 0xFEE00000;
    if (!rsdp_phys) panic("ACPI: bootloader nenasel RSDP");
    auto* rsdp = phys<Rsdp>(rsdp_phys);
    if (memcmp(rsdp->signature, "RSD PTR ", 8) || !checksum_ok(rsdp, 20)) panic("ACPI: neplatne RSDP");
    memcpy(g.oem, rsdp->oem_id, 6);
    g.revision = rsdp->revision;

    bool x = rsdp->revision >= 2 && rsdp->xsdt;
    auto* root = phys<SdtHeader>(x ? rsdp->xsdt : rsdp->rsdt);
    uint32_t n = (root->length - sizeof(SdtHeader)) / (x ? 8 : 4);
    auto* entries = (const uint8_t*)root + sizeof(SdtHeader);
    for (uint32_t i = 0; i < n && g.table_count < 32; i++) {
        uint64_t addr = x ? ((const uint64_t*)entries)[i] : ((const uint32_t*)entries)[i];
        auto* t = phys<SdtHeader>(addr);
        if (!checksum_ok(t, t->length)) continue;
        tables[g.table_count] = t;
        memcpy(g.tables[g.table_count], t->signature, 4);
        g.tables[g.table_count][4] = 0;
        g.table_count++;
    }

    if (auto* madt = find("APIC")) parse_madt(madt);
    else panic("ACPI: chybi MADT");

    fadt = (const Fadt*)find("FACP");
    if (fadt) {
        uint64_t dsdt = (fadt->h.length >= 148 && fadt->x_dsdt) ? fadt->x_dsdt : fadt->dsdt;
        if (dsdt) parse_s5(phys<SdtHeader>(dsdt));
    }
}

uint32_t isa_irq_to_gsi(uint8_t irq, uint16_t* flags) {
    for (uint32_t i = 0; i < g.override_count; i++)
        if (g.overrides[i].source == irq) { if (flags) *flags = g.overrides[i].flags; return g.overrides[i].gsi; }
    if (flags) *flags = 0;
    return irq;
}

void shutdown() {
    cpu::cli();
    if (fadt && g.has_s5 && fadt->pm1a_cnt) {
        if (fadt->smi_cmd && fadt->acpi_enable && !(cpu::inw(fadt->pm1a_cnt) & 1)) {
            cpu::outb(fadt->smi_cmd, fadt->acpi_enable);
            for (int i = 0; i < 300 && !(cpu::inw(fadt->pm1a_cnt) & 1); i++) pit::wait_ms(10);
        }
        cpu::outw(fadt->pm1a_cnt, (slp_typ_a << 10) | (1 << 13));
        if (fadt->pm1b_cnt) cpu::outw(fadt->pm1b_cnt, (slp_typ_b << 10) | (1 << 13));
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
    if (fadt && fadt->h.length >= 129 && (fadt->flags & (1 << 10))) {
        if (fadt->reset_reg.space == 1) cpu::outb((uint16_t)fadt->reset_reg.address, fadt->reset_value);
        else if (fadt->reset_reg.space == 0 && fadt->reset_reg.address) {
            auto* reg = (volatile uint8_t*)vmm::map_mmio(fadt->reset_reg.address, 1);
            *reg = fadt->reset_value;
        }
        pit::wait_ms(50);
    }
    cpu::outb(0xCF9, 0x02);                   // PCI reset control: hard reset (Intel/AMD chipsets)
    pit::wait_ms(1);
    cpu::outb(0xCF9, 0x06);
    pit::wait_ms(50);
    // 8042 reset line; bounded because PCs without an i8042 read 0xFF here
    for (int i = 0; i < 100000 && (cpu::inb(0x64) & 2); i++) cpu::pause();
    cpu::outb(0x64, 0xFE);
    pit::wait_ms(50);
    struct [[gnu::packed]] { uint16_t l; uint64_t b; } null_idt{0, 0};
    asm volatile("lidt %0; int3" :: "m"(null_idt)); // triple fault as last resort
    cpu::halt_forever();
}

}
