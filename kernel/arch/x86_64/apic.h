// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace vector {
constexpr uint8_t TIMER    = 32;
constexpr uint8_t KEYBOARD = 33;
constexpr uint8_t RESCHEDULE = 0xF0;   // IPI: wake an idle CPU, there is work in the run queue
constexpr uint8_t SPURIOUS = 0xFF;
}

// Local APIC of the current CPU.
namespace lapic {
void     init();
void     eoi();
uint32_t id();
void     start_timer(uint32_t hz, uint8_t vector);   // calibrated against the PIT
uint32_t timer_ticks_per_ms();
void     init_ap();                                   // an application processor's own LAPIC
void     start_timer_ap(uint32_t hz, uint8_t vector); // reuses the bootstrap calibration
void     send_init(uint32_t apic_id);
void     send_startup(uint32_t apic_id, uint8_t page);  // SIPI: start at page * 4 KiB in real mode
bool     ipi_pending();
void     send_ipi(uint32_t apic_id, uint8_t vector);    // fixed delivery, does not wait
}

// IOAPIC: routes external interrupts (GSIs) to LAPIC vectors.
namespace ioapic {
void init();
void route_isa_irq(uint8_t irq, uint8_t vector);   // applies ACPI overrides
uint32_t gsi_count();
}
