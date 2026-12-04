// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Single-CPU critical section: saves RFLAGS, disables interrupts, restores on scope exit.
// (When SMP arrives this grows a real spinlock.)
class IrqGuard {
public:
    IrqGuard() { asm volatile("pushfq; pop %0; cli" : "=r"(flags_) :: "memory"); }
    ~IrqGuard() { if (flags_ & 0x200) asm volatile("sti" ::: "memory"); }
    IrqGuard(const IrqGuard&) = delete;
    IrqGuard& operator=(const IrqGuard&) = delete;
private:
    uint64_t flags_;
};
