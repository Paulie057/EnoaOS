// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Legacy 8259 PIC: only remapped out of the exception range and masked (we use the APIC).
namespace pic {
void disable();
}

// 8254 PIT channel 2, polled - used to calibrate the LAPIC timer and for early delays.
namespace pit {
void wait_ms(uint32_t ms);   // busy-wait, ms <= 50 per call internally chunked
}
