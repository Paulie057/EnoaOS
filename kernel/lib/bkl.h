// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Big kernel lock, owned by a thread (Thread::holds_bkl).
//
// Kernel threads, device interrupts and most system calls run under it, so
// that code still runs on one CPU at a time and IrqGuard sections keep their
// single-CPU meaning. The scheduler, the timer tick, idle loops, the memory
// allocators and the cheap system calls (sleep, yield, getpid, uptime) use
// their own spinlocks and run on all CPUs at once.
//
// When a thread that holds the lock blocks or is preempted, schedule()
// releases it and takes it back when the thread runs again (like Linux 2.4).
// Lock order: the big lock may be held while taking a spinlock, never the
// other way round.
namespace bkl {
void acquire();              // raw: interrupts disabled, sets nothing
void release();
bool try_acquire();
void enter();                // current thread takes the lock (no-op if it holds it already); IF off inside
void leave();                // current thread drops it
bool held();                 // by the current thread
uint64_t contention();       // spins spent waiting, for `cpu`
}
