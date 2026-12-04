#include "pic.h"
#include "cpu.h"
#include "idt.h"

namespace pic {

constexpr uint16_t PIC1 = 0x20, PIC1_DATA = 0x21, PIC2 = 0xA0, PIC2_DATA = 0xA1;

void init() {
    using namespace cpu;
    outb(PIC1, 0x11); io_wait();          // ICW1: init + ICW4
    outb(PIC2, 0x11); io_wait();
    outb(PIC1_DATA, 32); io_wait();       // ICW2: vector offsets
    outb(PIC2_DATA, 40); io_wait();
    outb(PIC1_DATA, 4); io_wait();        // ICW3: slave on IRQ2
    outb(PIC2_DATA, 2); io_wait();
    outb(PIC1_DATA, 0x01); io_wait();     // ICW4: 8086 mode
    outb(PIC2_DATA, 0x01); io_wait();
    outb(PIC1_DATA, 0xFB);                // mask all except cascade
    outb(PIC2_DATA, 0xFF);
}

void eoi(uint8_t irq) {
    if (irq >= 8) cpu::outb(PIC2, 0x20);
    cpu::outb(PIC1, 0x20);
}

void mask(uint8_t irq) {
    uint16_t port = irq < 8 ? PIC1_DATA : PIC2_DATA;
    cpu::outb(port, cpu::inb(port) | (1 << (irq & 7)));
}

void unmask(uint8_t irq) {
    uint16_t port = irq < 8 ? PIC1_DATA : PIC2_DATA;
    cpu::outb(port, cpu::inb(port) & ~(1 << (irq & 7)));
}

bool is_spurious(uint8_t irq) {
    if (irq != 7 && irq != 15) return false;
    uint16_t cmd = irq == 7 ? PIC1 : PIC2;
    cpu::outb(cmd, 0x0B);                 // read ISR
    if (cpu::inb(cmd) & 0x80) return false;
    if (irq == 15) cpu::outb(PIC1, 0x20); // master still saw the cascade IRQ
    return true;
}

} // namespace pic

namespace pit {

static volatile uint64_t tick_count = 0;

static void (*second_hook)();

static void on_tick(InterruptFrame*) {
    tick_count = tick_count + 1;
    if (second_hook && tick_count % HZ == 0) second_hook();
}

void set_second_hook(void (*fn)()) { second_hook = fn; }

void init() {
    uint32_t divisor = 1193182 / HZ;
    cpu::outb(0x43, 0x36);                // channel 0, lo/hi, mode 3
    cpu::outb(0x40, divisor & 0xFF);
    cpu::outb(0x40, divisor >> 8);
    idt::set_irq_handler(0, on_tick);
}

uint64_t ticks() { return tick_count; }

void sleep_ms(uint64_t ms) {
    uint64_t end = tick_count + (ms * HZ + 999) / 1000;
    while (tick_count < end) cpu::hlt();
}

} // namespace pit
