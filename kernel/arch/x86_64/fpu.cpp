// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "fpu.h"
#include "../../lib/string.h"
#include "../../panic.h"
#include "cpu.h"

namespace {
alignas(16) uint8_t clean_state[fpu::STATE_SIZE];
}

namespace fpu {

void init() {
    uint32_t a, b, c, d;
    cpu::cpuid(1, a, b, c, d);
    if (!(d & (1u << 24)) || !(d & (1u << 25))) panic("CPU nepodporuje FXSR/SSE");

    uint64_t cr0; asm volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 &= ~(1ULL << 2);           // EM: no x87 emulation
    cr0 |=  (1ULL << 1);           // MP
    cr0 &= ~(1ULL << 3);           // TS: no lazy switching
    asm volatile("mov %0, %%cr0" :: "r"(cr0));

    uint64_t cr4; asm volatile("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= (1ULL << 9) | (1ULL << 10);   // OSFXSR, OSXMMEXCPT
    asm volatile("mov %0, %%cr4" :: "r"(cr4));

    uint32_t mxcsr = 0x1F80;             // all SSE exceptions masked, round-to-nearest
    asm volatile("fninit; ldmxcsr %0" :: "m"(mxcsr));
    save(clean_state);
}

void init_state(uint8_t* area) { memcpy(area, clean_state, STATE_SIZE); }

}
