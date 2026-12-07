// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// System tick driven by the LAPIC timer.
namespace timer {
constexpr uint32_t HZ = 100;
void     init();
uint64_t ticks();
uint64_t uptime_ms();
uint64_t uptime_us();                    // TSC-interpolated once calibrated (after 1 s)
void     set_second_hook(void (*fn)());   // called from IRQ context once per second
}
