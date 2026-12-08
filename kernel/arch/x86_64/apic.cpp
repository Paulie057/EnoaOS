// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "apic.h"
#include "acpi.h"
#include "cpu.h"
#include "pic.h"
#include "../../mm/vmm.h"
#include "../../panic.h"

namespace {

volatile uint32_t* lapic_regs;
uint32_t ticks_per_ms;

inline uint32_t lr(uint32_t reg)          { return lapic_regs[reg / 4]; }
inline void     lw(uint32_t reg, uint32_t v) { lapic_regs[reg / 4] = v; }

enum : uint32_t {
    LAPIC_ID = 0x20, LAPIC_TPR = 0x80, LAPIC_EOI = 0xB0, LAPIC_SVR = 0xF0,
    LAPIC_ICR_LO = 0x300, LAPIC_ICR_HI = 0x310, LAPIC_LVT_TIMER = 0x320, LAPIC_TIMER_INIT = 0x380, LAPIC_TIMER_CUR = 0x390, LAPIC_TIMER_DIV = 0x3E0,
};

struct IoApicMap { volatile uint32_t* regs; uint32_t gsi_base; uint32_t count; uint8_t id; };
IoApicMap ioapics[8];
uint32_t ioapic_n;

uint32_t io_read(IoApicMap& a, uint32_t reg)          { a.regs[0] = reg; return a.regs[4]; }
void     io_write(IoApicMap& a, uint32_t reg, uint32_t v) { a.regs[0] = reg; a.regs[4] = v; }

} // namespace

namespace lapic {

void init() {
    pic::disable();
    uint64_t base = cpu::rdmsr(0x1B);
    cpu::wrmsr(0x1B, base | (1 << 11));                     // APIC global enable
    lapic_regs = (volatile uint32_t*)vmm::map_mmio(acpi::info().lapic_phys, 4096);
    lw(LAPIC_TPR, 0);
    lw(LAPIC_SVR, 0x100 | vector::SPURIOUS);                // software enable
}

void init_ap() {
    uint64_t base = cpu::rdmsr(0x1B);
    cpu::wrmsr(0x1B, base | (1 << 11));
    lw(LAPIC_TPR, 0);
    lw(LAPIC_SVR, 0x100 | vector::SPURIOUS);
}

void start_timer_ap(uint32_t hz, uint8_t vec) {
    lw(LAPIC_TIMER_DIV, 0x3);
    lw(LAPIC_LVT_TIMER, vec | (1 << 17));
    lw(LAPIC_TIMER_INIT, ticks_per_ms * 1000 / hz);
}

bool ipi_pending() { return lr(LAPIC_ICR_LO) & (1 << 12); }

void send_ipi(uint32_t apic_id, uint8_t vec) {
    for (int i = 0; i < 1000 && ipi_pending(); i++) cpu::pause();    // previous IPI still being sent
    lw(LAPIC_ICR_HI, apic_id << 24);
    lw(LAPIC_ICR_LO, vec);                                  // fixed, physical, edge
}

void send_init(uint32_t apic_id) {
    lw(LAPIC_ICR_HI, apic_id << 24);
    lw(LAPIC_ICR_LO, 0x4500);                               // INIT, level assert
    for (int i = 0; i < 100000 && ipi_pending(); i++) cpu::pause();
}

void send_startup(uint32_t apic_id, uint8_t page) {
    lw(LAPIC_ICR_HI, apic_id << 24);
    lw(LAPIC_ICR_LO, 0x4600 | page);                        // STARTUP
    for (int i = 0; i < 100000 && ipi_pending(); i++) cpu::pause();
}

void eoi()     { lw(LAPIC_EOI, 0); }
uint32_t id()  { return lr(LAPIC_ID) >> 24; }
uint32_t timer_ticks_per_ms() { return ticks_per_ms; }

void start_timer(uint32_t hz, uint8_t vec) {
    lw(LAPIC_TIMER_DIV, 0x3);                               // divide by 16
    lw(LAPIC_LVT_TIMER, 1 << 16);                           // masked one-shot
    lw(LAPIC_TIMER_INIT, 0xFFFFFFFF);
    pit::wait_ms(20);
    uint32_t elapsed = 0xFFFFFFFF - lr(LAPIC_TIMER_CUR);
    ticks_per_ms = elapsed / 20;
    if (!ticks_per_ms) panic("LAPIC timer: kalibrace selhala");

    lw(LAPIC_LVT_TIMER, vec | (1 << 17));                   // periodic
    lw(LAPIC_TIMER_DIV, 0x3);
    lw(LAPIC_TIMER_INIT, ticks_per_ms * 1000 / hz);
}

}

namespace ioapic {

void init() {
    auto& info = acpi::info();
    if (!info.ioapic_count) panic("IOAPIC nenalezen");
    for (uint32_t i = 0; i < info.ioapic_count; i++) {
        auto& m = ioapics[ioapic_n++];
        m.regs = (volatile uint32_t*)vmm::map_mmio(info.ioapics[i].phys, 4096);
        m.gsi_base = info.ioapics[i].gsi_base;
        m.id = info.ioapics[i].id;
        m.count = ((io_read(m, 1) >> 16) & 0xFF) + 1;
        for (uint32_t r = 0; r < m.count; r++) io_write(m, 0x10 + r * 2, 1 << 16);   // mask all
    }
}

uint32_t gsi_count() {
    uint32_t n = 0;
    for (uint32_t i = 0; i < ioapic_n; i++) n += ioapics[i].count;
    return n;
}

void route_isa_irq(uint8_t irq, uint8_t vec) {
    uint16_t flags;
    uint32_t gsi = acpi::isa_irq_to_gsi(irq, &flags);
    for (uint32_t i = 0; i < ioapic_n; i++) {
        auto& m = ioapics[i];
        if (gsi < m.gsi_base || gsi >= m.gsi_base + m.count) continue;
        uint32_t idx = gsi - m.gsi_base;
        uint64_t entry = vec;
        if ((flags & 3) == 3)        entry |= 1 << 13;    // active low
        if (((flags >> 2) & 3) == 3) entry |= 1 << 15;    // level triggered
        entry |= (uint64_t)lapic::id() << 56;
        io_write(m, 0x10 + idx * 2 + 1, entry >> 32);
        io_write(m, 0x10 + idx * 2, (uint32_t)entry);
        return;
    }
    panic("IOAPIC: GSI %u nema radic", gsi);
}

}
