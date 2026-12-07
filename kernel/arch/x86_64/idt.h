// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Register state pushed by isr.asm (lowest address first).
struct InterruptFrame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector, error;
    uint64_t rip, cs, rflags, rsp, ss;   // pushed by the CPU
    bool from_user() const { return cs & 3; }
};

using IntHandler = void (*)(InterruptFrame*);

namespace idt {
void init();
void load();                     // application processors share the IDT
// Exceptions (<32) without a handler panic (kernel) or kill the process (user).
// Vectors >= 32 get an automatic LAPIC EOI after the handler.
void set_handler(uint8_t vector, IntHandler h);
}
