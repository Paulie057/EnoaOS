// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "bkl.h"
#include "../sched/sched.h"

namespace {
volatile uint32_t locked;
volatile uint64_t spins;
}

namespace bkl {

void acquire() {
    while (__atomic_exchange_n(&locked, 1u, __ATOMIC_ACQUIRE))
        while (__atomic_load_n(&locked, __ATOMIC_RELAXED)) { asm volatile("pause"); spins = spins + 1; }
}

bool try_acquire() { return !__atomic_exchange_n(&locked, 1u, __ATOMIC_ACQUIRE); }

void release() { __atomic_store_n(&locked, 0u, __ATOMIC_RELEASE); }

void enter() {
    uint64_t flags;
    asm volatile("pushfq; pop %0; cli" : "=r"(flags) :: "memory");
    Thread* t = sched::current();
    if (!t->holds_bkl) { acquire(); t->holds_bkl = true; }
    if (flags & 0x200) asm volatile("sti" ::: "memory");
}

void leave() {
    uint64_t flags;
    asm volatile("pushfq; pop %0; cli" : "=r"(flags) :: "memory");
    Thread* t = sched::current();
    if (t->holds_bkl) { t->holds_bkl = false; release(); }
    if (flags & 0x200) asm volatile("sti" ::: "memory");
}

bool held() { Thread* t = sched::current(); return t && t->holds_bkl; }
uint64_t contention() { return spins; }

}
