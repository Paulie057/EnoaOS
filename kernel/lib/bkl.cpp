// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "bkl.h"
#include "../arch/x86_64/percpu.h"

namespace {
volatile uint32_t locked;
volatile int owner = -1;
volatile uint64_t spins;
}

namespace bkl {

void lock() {
    int me = (int)this_cpu()->index;
    while (__atomic_exchange_n(&locked, 1u, __ATOMIC_ACQUIRE)) {
        while (locked) { asm volatile("pause"); spins = spins + 1; }
    }
    owner = me;
}

bool try_lock() {
    if (__atomic_exchange_n(&locked, 1u, __ATOMIC_ACQUIRE)) return false;
    owner = (int)this_cpu()->index;
    return true;
}

void unlock() {
    owner = -1;
    __atomic_store_n(&locked, 0u, __ATOMIC_RELEASE);
}

bool held() { return locked && owner == (int)this_cpu()->index; }
uint64_t contention() { return spins; }

}

extern "C" void bkl_lock() { bkl::lock(); }
extern "C" void bkl_unlock() { bkl::unlock(); }
