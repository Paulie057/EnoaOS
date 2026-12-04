// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// x87/SSE state. The kernel itself is built with -mgeneral-regs-only, so the
// FPU registers always belong to the current thread; the scheduler swaps them eagerly.
namespace fpu {
constexpr uint32_t STATE_SIZE = 512;   // FXSAVE area

void init();                           // enable SSE, build the clean initial state
void init_state(uint8_t* area);        // fill a new thread's area with the clean state
inline void save(uint8_t* area)    { asm volatile("fxsave64 (%0)" :: "r"(area) : "memory"); }
inline void restore(uint8_t* area) { asm volatile("fxrstor64 (%0)" :: "r"(area) : "memory"); }
}
