// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Big kernel lock. A CPU holds it whenever it runs kernel code; it is
// released only while the CPU runs user code or sleeps in its idle loop.
// So kernel code still runs on one CPU at a time and every IrqGuard section
// keeps its single-CPU meaning, while user programs run on all CPUs at once.
// Ownership belongs to the CPU, not the thread: a thread switched in by the
// scheduler inherits the lock of the CPU that runs it.
namespace bkl {
void lock();                 // interrupts must be disabled
bool try_lock();
void unlock();
bool held();                 // by this CPU
uint64_t contention();       // spins spent waiting, for `cpu`
}

extern "C" void bkl_lock();
extern "C" void bkl_unlock();
