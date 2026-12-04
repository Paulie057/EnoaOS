// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "timer.h"
#include "sched.h"
#include "../arch/x86_64/apic.h"
#include "../arch/x86_64/idt.h"

namespace {
volatile uint64_t tick_count;
void (*second_hook)();

void on_tick(InterruptFrame*) {
    tick_count = tick_count + 1;
    if (second_hook && tick_count % timer::HZ == 0) second_hook();
    sched::on_tick(tick_count);
}
}

namespace timer {

void init() {
    idt::set_handler(vector::TIMER, on_tick);
    lapic::start_timer(HZ, vector::TIMER);
}

uint64_t ticks()     { return tick_count; }
uint64_t uptime_ms() { return tick_count * (1000 / HZ); }
void set_second_hook(void (*fn)()) { second_hook = fn; }

}
