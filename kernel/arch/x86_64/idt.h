#pragma once
#include <stdint.h>

// Register state pushed by isr.asm (lowest address first).
struct InterruptFrame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector, error;
    uint64_t rip, cs, rflags, rsp, ss;   // pushed by the CPU
};

using IrqHandler = void (*)(InterruptFrame*);

namespace idt {
void init();
void set_exception_handler(uint8_t vector, IrqHandler h); // overrides panic for that exception
void set_irq_handler(uint8_t irq, IrqHandler h);          // irq 0-15
}
