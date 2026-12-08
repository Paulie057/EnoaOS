// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "spinlock.h"
#include "sync.h"
#include "../sched/sched.h"

// Sleeping lock for longer sections (file systems, drivers). Safe on several
// CPUs: the state is guarded by a spinlock, waiters sleep in a WaitQueue that
// takes the scheduler lock before the spinlock is dropped, so an unlock
// cannot slip between the check and the sleep. A holder of the big kernel
// lock gives it up while it sleeps here.
class Mutex {
public:
    void lock() {
        if (!sched::running()) { locked_ = true; return; }   // early boot: one thread
        uint64_t f = guard_.lock_irqsave();
        while (locked_) {
            waiters_.wait_unlocking(guard_);
            guard_.lock();
        }
        locked_ = true;
        guard_.unlock_irqrestore(f);
    }
    void unlock() {
        uint64_t f = guard_.lock_irqsave();
        locked_ = false;
        waiters_.wake_all();
        guard_.unlock_irqrestore(f);
    }
private:
    SpinLock guard_;
    bool locked_ = false;
    WaitQueue waiters_;
};

class MutexGuard {
public:
    explicit MutexGuard(Mutex& m) : m_(m) { m_.lock(); }
    ~MutexGuard() { m_.unlock(); }
private:
    Mutex& m_;
};
