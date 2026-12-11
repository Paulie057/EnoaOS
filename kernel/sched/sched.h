// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

struct InterruptFrame;
struct Cpu;
struct Process;

enum class ThreadState : uint8_t { Ready, Running, Sleeping, Blocked, Dead };

struct Thread {
    uint64_t    rsp;            // saved kernel stack pointer (must stay first: used by switch.asm)
    uint64_t    id;
    char        name[24];
    ThreadState state;
    bool        holds_bkl;      // owns the big kernel lock (released while switched out)
    uint32_t    fs_grant;       // fs_policy scopes held right now (0 for user threads)
    uint8_t*    kstack;
    uint64_t    kstack_top;
    uint64_t    wake_tick;
    uint64_t    cpu_ticks;
    Process*    proc;           // nullptr = kernel thread
    Thread*     next;           // run queue / wait queue link
    Thread*     all_next;       // list of all threads
    alignas(16) uint8_t fpu[512];   // FXSAVE area
};

// Threads blocked on a condition, for code under the big kernel lock:
//   IrqGuard g; while (!cond) wq.wait();
// Wakers hold the big lock too, so the check and the sleep cannot miss them.
class SpinLock;
struct WaitQueue {
    Thread* head = nullptr;
    void wait();          // interrupts must be disabled by the caller
    // Sleep and release `held` (taken with interrupts off) without a gap for
    // a wake-up; returns with interrupts off and `held` released.
    void wait_unlocking(SpinLock& held);
    void wake_all();
};

namespace sched {

constexpr uint64_t KSTACK_SIZE = 64 * 1024;   // TLS handshakes (BearSSL) run on kernel threads
constexpr uint32_t TIME_SLICE  = 5;      // ticks (50 ms)

void    init();                           // current context becomes thread "kmain"
Thread* spawn_kernel(const char* name, void (*fn)(void*), void* arg);
Thread* create_user_thread(Process* p, const char* name, uint64_t entry, uint64_t user_stack, uint64_t arg);
Thread* current();
bool    running();

void yield();
void sleep_ms(uint64_t ms);
[[noreturn]] void exit();

void on_tick(uint64_t tick);              // timer IRQ (every CPU)
[[noreturn]] void run_ap(Cpu* c);         // an application processor enters its idle loop
void preempt_point();                     // tail of every interrupt
[[noreturn]] void kill_current_on_fault(InterruptFrame* f);

struct CpuSample { uint64_t total, busy; };
CpuSample cpu_sample(); // aggregate timer samples across online CPUs
uint64_t context_switches();
void     for_each(void (*fn)(Thread*, void*), void* ctx);
const char* state_name(ThreadState s);
}
