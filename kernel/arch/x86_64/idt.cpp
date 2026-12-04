#include "idt.h"
#include "gdt.h"
#include "pic.h"
#include "../../panic.h"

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
IrqHandler exception_handlers[32];
IrqHandler irq_handlers[16];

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

extern "C" uint64_t isr_stub_table[48];

extern "C" void isr_dispatch(InterruptFrame* f) {
    if (f->vector < 32) {
        if (exception_handlers[f->vector]) { exception_handlers[f->vector](f); return; }
        panic_exception(f);
    }
    if (f->vector >= 32 && f->vector < 48) {
        uint8_t irq = f->vector - 32;
        if (pic::is_spurious(irq)) return;
        if (irq_handlers[irq]) irq_handlers[irq](f);
        pic::eoi(irq);
    }
}

namespace idt {

void init() {
    for (int i = 0; i < 48; i++) {
        uint8_t ist = (i == 8) ? gdt::IST_DOUBLE_FAULT : 0;
        set_gate(i, isr_stub_table[i], ist, 0x8E); // present, ring 0, interrupt gate
    }
    Idtr idtr{sizeof(idt_table) - 1, (uint64_t)idt_table};
    asm volatile("lidt %0" :: "m"(idtr));
}

void set_exception_handler(uint8_t v, IrqHandler h) { if (v < 32) exception_handlers[v] = h; }

void set_irq_handler(uint8_t irq, IrqHandler h) {
    if (irq >= 16) return;
    irq_handlers[irq] = h;
    pic::unmask(irq);
}

}
