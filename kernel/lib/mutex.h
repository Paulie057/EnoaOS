// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "sync.h"
#include "../sched/sched.h"

// Sleeping lock: waiting threads block instead of spinning.
class Mutex {
public:
    void lock() {
        IrqGuard g;
        while (locked_) {
            if (sched::running()) waiters_.wait();
            else break;                      // early boot: single thread, cannot contend
        }
        locked_ = true;
    }
    void unlock() {
        IrqGuard g;
        locked_ = false;
        waiters_.wake_all();
    }
private:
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
