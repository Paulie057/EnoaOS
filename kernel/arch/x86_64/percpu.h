// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

struct Thread;

// Per-CPU data, reached through GS: in the kernel GS_BASE points here, in
// user mode it is parked in KERNEL_GS_BASE (swapgs on every ring change).
// The first three fields are used by syscall.asm: keep their offsets.
struct alignas(64) Cpu {
    Cpu*     self;              // gs:0
    uint64_t kstack;            // gs:8   kernel stack of the running thread (syscall entry)
    uint64_t user_rsp;          // gs:16  scratch for the user stack pointer
    uint32_t index;             // 0 = bootstrap processor
    uint32_t apic_id;
    Thread*  cur;
    Thread*  idle;
    uint32_t slice_left;
    bool     need_resched;
    bool     online;
    uint64_t ticks;             // local timer interrupts
    uint64_t idle_ticks;
    volatile bool wake_sent;    // a RESCHEDULE IPI is on its way (cleared by the handler)
    uint64_t wakeups;           // RESCHEDULE IPIs received
    // GDT + TSS
    alignas(16) uint64_t gdt[7];
    struct [[gnu::packed]] Tss {
        uint32_t reserved0;
        uint64_t rsp[3];
        uint64_t reserved1;
        uint64_t ist[7];
        uint64_t reserved2;
        uint16_t reserved3;
        uint16_t iomap_base;
    } tss;
};

constexpr int MAX_CPUS = 16;
extern Cpu cpus[MAX_CPUS];
extern int cpu_count;          // started (online) CPUs

inline Cpu* this_cpu() { Cpu* c; asm volatile("mov %%gs:0, %0" : "=r"(c)); return c; }

// The running thread, read with one instruction: a thread can be preempted and
// moved to another CPU between `this_cpu()` and `->cur`, never inside a load.
inline Thread* this_thread() {
    Thread* t;
    asm volatile("mov %%gs:%c1, %0" : "=r"(t) : "i"(__builtin_offsetof(Cpu, cur)));
    return t;
}
