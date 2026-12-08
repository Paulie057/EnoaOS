// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Spinlock for short sections shared between CPUs. Always taken with
// interrupts disabled (lock_irqsave), so an interrupt on the same CPU can
// never spin on a lock its own CPU holds.
// Host unit tests (ENOA_HOST_TEST) link kernel sources into a Linux program,
// where cli/sti would fault: there the interrupt flag is left alone.
class SpinLock {
public:
    uint64_t lock_irqsave() {
        uint64_t flags = 0;
#ifndef ENOA_HOST_TEST
        asm volatile("pushfq; pop %0; cli" : "=r"(flags) :: "memory");
#endif
        lock();
        return flags;
    }
    void unlock_irqrestore(uint64_t flags) {
        unlock();
#ifndef ENOA_HOST_TEST
        if (flags & 0x200) asm volatile("sti" ::: "memory");
#else
        (void)flags;
#endif
    }
    void lock() {                                   // interrupts already disabled
        while (__atomic_exchange_n(&locked_, 1u, __ATOMIC_ACQUIRE))
            while (__atomic_load_n(&locked_, __ATOMIC_RELAXED)) asm volatile("pause");
    }
    void unlock() { __atomic_store_n(&locked_, 0u, __ATOMIC_RELEASE); }
    bool held() const { return locked_; }
private:
    volatile uint32_t locked_ = 0;
};

class SpinGuard {
public:
    explicit SpinGuard(SpinLock& l) : l_(l), flags_(l.lock_irqsave()) {}
    ~SpinGuard() { l_.unlock_irqrestore(flags_); }
    SpinGuard(const SpinGuard&) = delete;
    SpinGuard& operator=(const SpinGuard&) = delete;
private:
    SpinLock& l_;
    uint64_t flags_;
};
