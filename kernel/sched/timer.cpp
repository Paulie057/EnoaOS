// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "timer.h"
#include "sched.h"
#include "../arch/x86_64/apic.h"
#include "../arch/x86_64/idt.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/percpu.h"

namespace {
volatile uint64_t tick_count;
void (*second_hook)();
uint64_t tsc_base, tsc_base_us;           // TSC at tick 100 and its uptime
volatile uint64_t tsc_hz;
uint64_t tsc_start;

void on_tick(InterruptFrame*) {
    this_cpu()->ticks++;
    if (this_cpu()->index != 0) { sched::on_tick(tick_count); return; }   // global time: bootstrap CPU
    tick_count = tick_count + 1;
    if (tick_count == 1) tsc_start = cpu::rdtsc();
    else if (tick_count == 1 + timer::HZ) {
        uint64_t now = cpu::rdtsc();
        tsc_base = now; tsc_base_us = (tick_count) * (1000000 / timer::HZ);
        tsc_hz = now - tsc_start;
    }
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
// After the first second the clock comes from the TSC: it advances even while
// the bootstrap CPU waits for the kernel lock, so busy-wait timeouts on other
// CPUs cannot stall.
uint64_t uptime_ms() { return tsc_hz ? uptime_us() / 1000 : tick_count * (1000 / HZ); }
uint64_t uptime_us() {
    uint64_t hz = tsc_hz;
    if (!hz) return tick_count * (1000000 / HZ);
    uint64_t d = cpu::rdtsc() - tsc_base;
    return tsc_base_us + d / hz * 1000000 + (d % hz) * 1000000 / hz;
}
void set_second_hook(void (*fn)()) { second_hook = fn; }

}

// Clock for the desktop (double-click timing); console.cpp references it weakly.
extern "C" uint64_t enoa_uptime_ms() { return timer::uptime_ms(); }
