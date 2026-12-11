// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "idt.h"
#include "apic.h"
#include "gdt.h"
#include "../../panic.h"
#include "../../sched/sched.h"
#include "../../lib/bkl.h"

namespace {

struct [[gnu::packed]] IdtEntry {
    uint16_t offset_lo;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_hi;
    uint32_t zero;
};
struct [[gnu::packed]] Idtr { uint16_t limit; uint64_t base; };

alignas(16) IdtEntry idt_table[256];
IntHandler handlers[256];

void set_gate(int vec, uint64_t handler, uint8_t ist, uint8_t attr) {
    auto& e = idt_table[vec];
    e.offset_lo  = handler & 0xFFFF;
    e.selector   = gdt::KERNEL_CODE;
    e.ist        = ist;
    e.type_attr  = attr;
    e.offset_mid = (handler >> 16) & 0xFFFF;
    e.offset_hi  = handler >> 32;
    e.zero       = 0;
}

} // namespace

extern "C" uint64_t isr_stub_table[256];
static void dispatch(InterruptFrame* f);

extern "C" void isr_dispatch(InterruptFrame* f) {
    // The timer tick only needs the scheduler lock. Everything else (device
    // drivers, exceptions) runs under the big kernel lock: the interrupted
    // thread borrows it for the handler unless it already holds it. It is
    // given back before a possible switch, so no frame owns it across one.
    Thread* t = sched::current();
    bool took = f->vector != vector::TIMER && f->vector != vector::RESCHEDULE && t && !t->holds_bkl;
    if (took) { bkl::acquire(); t->holds_bkl = true; }
    dispatch(f);
    if (took) { t->holds_bkl = false; bkl::release(); }
    sched::preempt_point();
}

static void dispatch(InterruptFrame* f) {
    uint64_t v = f->vector;
    if (v < 32) {
        if (handlers[v])          handlers[v](f);
        else if (f->from_user())  sched::kill_current_on_fault(f);   // does not return
        else                      panic_exception(f);
    } else if(v==0x80){ // software syscall, never acknowledge as a hardware IRQ
        if(handlers[v])handlers[v](f);
        else if(f->from_user())sched::kill_current_on_fault(f);
    } else if (v == vector::SPURIOUS) {
        return;
    } else {
        if (handlers[v]) handlers[v](f);
        lapic::eoi();
    }
}

namespace idt {

void init() {
    for (int i = 0; i < 256; i++) {
        uint8_t ist = (i == 8) ? gdt::IST_DOUBLE_FAULT : 0;
        set_gate(i, isr_stub_table[i], ist, i==0x80?0xEE:0x8E);     // present, DPL0, interrupt gate
    }
    load();
}

void load() {
    Idtr idtr{sizeof(idt_table) - 1, (uint64_t)idt_table};
    asm volatile("lidt %0" :: "m"(idtr));
}

void set_handler(uint8_t v, IntHandler h) { handlers[v] = h; }

}
