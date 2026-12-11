// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// Scheduler. All shared scheduling state (run queue, thread list, thread
// states, wait queues) is protected by `rq_lock`, a spinlock taken with
// interrupts off; it does not need the big kernel lock, so timer ticks, idle
// loops and cheap system calls run on all CPUs at once.
//
// schedule_locked() is entered with rq_lock held and returns with it
// released. The lock stays held across switch_context and is released by
// the thread that was switched in (after_switch / the trampolines), so no
// other CPU can pick a thread before its registers are saved. The big kernel
// lock travels with threads: dropped when its holder is switched out, taken
// back when it runs again.
#include "sched.h"
#include "timer.h"
#include "../arch/x86_64/apic.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/fpu.h"
#include "../arch/x86_64/gdt.h"
#include "../arch/x86_64/idt.h"
#include "../arch/x86_64/percpu.h"
#include "../lib/bkl.h"
#include "../lib/print.h"
#include "../lib/spinlock.h"
#include "../lib/string.h"
#include "../lib/sync.h"
#include "../mm/heap.h"
#include "../mm/vmm.h"
#include "../panic.h"
#include "../proc/process.h"

extern "C" void switch_context(uint64_t* save_rsp, uint64_t load_rsp);
extern "C" void kthread_trampoline();
extern "C" void uthread_trampoline();

namespace {

SpinLock rq_lock;
Thread*  all_threads;
Thread*  rq_head;
Thread*  rq_tail;
uint64_t next_id = 1;
bool     started;
uint64_t switches;
uint64_t sample_total,sample_busy;
volatile uint32_t dead_threads;                   // exited, not yet reaped (hint for the idle loop)

inline Thread* me() { return this_thread(); }

bool is_idle(Thread* t) {
    for (int i = 0; i < cpu_count; i++) if (cpus[i].idle == t) return true;
    return false;
}
bool running_anywhere(Thread* t) {
    for (int i = 0; i < cpu_count; i++) if (cpus[i].cur == t) return true;
    return false;
}

void enqueue(Thread* t) {
    t->next = nullptr;
    if (rq_tail) rq_tail->next = t; else rq_head = t;
    rq_tail = t;
}

// The first ready thread that can run now. A thread that holds the big lock
// runs only if the lock can be taken at once (it is then taken on its
// behalf); otherwise it stays queued and the CPU runs someone else instead
// of spinning.
Thread* dequeue() {
    Thread* prev = nullptr;
    for (Thread* t = rq_head; t; prev = t, t = t->next) {
        if (t->holds_bkl && !bkl::try_acquire()) continue;
        if (prev) prev->next = t->next; else rq_head = t->next;
        if (rq_tail == t) rq_tail = prev;
        t->next = nullptr;
        return t;
    }
    return nullptr;
}

// A CPU sitting in its idle loop would only notice new work at its next
// tick (10 ms): kick one with an IPI instead.
void wake_idle_cpu() {
    if (cpu_count < 2) return;
    Cpu* self = this_cpu();
    for (int i = 0; i < cpu_count; i++) {
        Cpu* c = &cpus[i];
        if (c == self || !c->online || c->cur != c->idle) continue;
        if (c->wake_sent) return;                     // one is already on its way
        c->wake_sent = true;
        lapic::send_ipi(c->apic_id, vector::RESCHEDULE);
        return;
    }
}

void make_ready(Thread* t) {                       // rq_lock held
    t->state = ThreadState::Ready;
    if (!is_idle(t)) { enqueue(t); wake_idle_cpu(); }
}

void on_reschedule(InterruptFrame*) {
    Cpu* c = this_cpu();
    c->wake_sent = false;
    c->wakeups++;
    c->need_resched = true;                       // preempt_point() picks the new work
}

// Runs in the thread that was just switched in (its big lock, if any, was
// taken by dequeue()).
void after_switch() { rq_lock.unlock(); }

// rq_lock held, interrupts off. Returns with rq_lock released.
void schedule_locked() {
    Cpu* c = this_cpu();
    Thread* prev = c->cur;
    if (prev->holds_bkl) bkl::release();          // taken again by dequeue() if prev runs on
    if (prev->state == ThreadState::Running) make_ready(prev);
    Thread* next = dequeue();
    if (!next) next = c->idle;
    c->need_resched = false;
    c->slice_left = sched::TIME_SLICE;
    if (next == prev) { prev->state = ThreadState::Running; rq_lock.unlock(); return; }

    next->state = ThreadState::Running;
    c->cur = next;
    switches++;
    gdt::set_kernel_stack(next->kstack_top);
    c->kstack = next->kstack_top;
    vmm::activate(next->proc ? next->proc->as : vmm::kernel_space());
    fpu::save(prev->fpu);
    fpu::restore(next->fpu);
    switch_context(&prev->rsp, next->rsp);
    after_switch();                               // prev again, maybe on another CPU
}

void schedule() {
    uint64_t f = rq_lock.lock_irqsave();
    schedule_locked();
    if (f & 0x200) asm volatile("sti" ::: "memory");
}

Thread* alloc_thread(const char* name) {
    auto* t = new Thread{};
    size_t n = strlen(name); if (n > sizeof(t->name) - 1) n = sizeof(t->name) - 1;
    memcpy(t->name, name, n);
    t->kstack = (uint8_t*)kmalloc(sched::KSTACK_SIZE);
    if (!t->kstack) panic("sched: nelze alokovat zasobnik");
    t->kstack_top = ((uint64_t)t->kstack + sched::KSTACK_SIZE) & ~0xFULL;
    fpu::init_state(t->fpu);
    return t;
}

void publish(Thread* t, bool ready) {              // give it an id, list it, maybe queue it
    SpinGuard g(rq_lock);
    t->id = next_id++;
    t->all_next = all_threads; all_threads = t;
    if (ready) make_ready(t);
}

// Frees dead threads. Unlinking needs rq_lock, freeing needs the big lock.
void reap_dead() {
    if (!__atomic_load_n(&dead_threads, __ATOMIC_RELAXED)) return;
    Thread* dead = nullptr;
    {
        SpinGuard g(rq_lock);
        Thread** link = &all_threads;
        while (Thread* t = *link) {
            if (t->state != ThreadState::Dead || running_anywhere(t)) { link = &t->all_next; continue; }
            *link = t->all_next;
            t->next = dead; dead = t;
            __atomic_sub_fetch(&dead_threads, 1, __ATOMIC_RELAXED);
        }
    }
    if (!dead) return;
    bkl::enter();
    while (Thread* t = dead) {
        dead = t->next;
        if (t->proc) process::on_reap(t->proc);
        kfree(t->kstack);
        delete t;
    }
    bkl::leave();
}

// Each CPU's idle loop. Idle threads never hold the big lock.
[[noreturn]] void idle_loop() {
    Cpu* c = this_cpu();
    for (;;) {
        if (c->index == 0) reap_dead();
        rq_lock.lock_irqsave();
        if (rq_head) { schedule_locked(); asm volatile("sti"); continue; }
        rq_lock.unlock();
        // A thread made ready by another CPU right now waits for our next tick (10 ms).
        asm volatile("sti; hlt" ::: "memory");
        c->idle_ticks++;
    }
}

void idle_main(void*) { idle_loop(); }

} // namespace

extern "C" [[noreturn]] void sched_thread_exit() { sched::exit(); }

// First code of a new thread, from switch.asm (rq_lock held, interrupts off).
extern "C" void sched_thread_start() { after_switch(); }

// ------------------------------------------------------------------ WaitQueue
void WaitQueue::wait() {
    uint64_t f = rq_lock.lock_irqsave();
    Thread* t = me();
    t->state = ThreadState::Blocked;
    t->next = head;
    head = t;
    schedule_locked();
    if (f & 0x200) asm volatile("sti" ::: "memory");
}

void WaitQueue::wait_unlocking(SpinLock& held) {
    rq_lock.lock();                               // wakers need rq_lock: no wake-up is lost
    held.unlock();
    Thread* t = me();
    t->state = ThreadState::Blocked;
    t->next = head;
    head = t;
    schedule_locked();
}

void WaitQueue::wake_all() {
    SpinGuard g(rq_lock);
    while (Thread* t = head) {
        head = t->next;
        if (t->state == ThreadState::Blocked) make_ready(t);
    }
    if (me() == this_cpu()->idle && rq_head) this_cpu()->need_resched = true;
}

// ------------------------------------------------------------------ API
namespace sched {

Thread* build_kthread(const char* name, void (*fn)(void*), void* arg);

Thread* current() { return started ? me() : nullptr; }
bool running() { return started; }
uint64_t context_switches() { return switches; }
CpuSample cpu_sample(){SpinGuard g(rq_lock);return {sample_total,sample_busy};}

void init() {
    Cpu* c = &cpus[0];
    c->index = 0; c->online = true; c->slice_left = TIME_SLICE;
    auto* boot = new Thread{};
    memcpy(boot->name, "kmain", 6);
    boot->state = ThreadState::Running;
    boot->holds_bkl = true;                       // kmain is kernel code: it runs under the big lock
    fpu::init_state(boot->fpu);
    uint64_t rsp; asm volatile("mov %%rsp, %0" : "=r"(rsp));
    boot->kstack_top = rsp;   // boot stack from the bootloader; kmain never enters ring 3
    c->cur = boot;
    gdt::set_kernel_stack(boot->kstack_top);
    c->kstack = boot->kstack_top;
    bkl::acquire();
    publish(boot, false);

    c->idle = build_kthread("idle", idle_main, nullptr);   // never sits in the run queue
    c->idle->holds_bkl = false;
    c->idle->state = ThreadState::Ready;
    publish(c->idle, false);
    idt::set_handler(vector::RESCHEDULE, on_reschedule);
    started = true;
}

// An application processor: its boot stack becomes its idle thread. Called
// with the big lock held (start-up used the heap); the idle loop runs without.
[[noreturn]] void run_ap(Cpu* c) {
    auto* t = new Thread{};
    ksnprintf(t->name, sizeof(t->name), "idle%u", c->index);
    t->state = ThreadState::Running;
    fpu::init_state(t->fpu);
    uint64_t rsp; asm volatile("mov %%rsp, %0" : "=r"(rsp));
    t->kstack_top = rsp;
    c->slice_left = TIME_SLICE;
    c->kstack = rsp;
    gdt::set_kernel_stack(rsp);
    c->cur = c->idle = t;                          // before publish: is_idle must know it
    publish(t, false);
    bkl::release();
    asm volatile("sti");
    idle_loop();
}

Thread* spawn_kernel(const char* name, void (*fn)(void*), void* arg) {
    Thread* t = build_kthread(name, fn, arg);
    publish(t, true);
    return t;
}

Thread* build_kthread(const char* name, void (*fn)(void*), void* arg) {
    Thread* t = alloc_thread(name);
    t->holds_bkl = true;                          // kernel threads run under the big lock
    auto* sp = (uint64_t*)(t->kstack_top - 56);
    sp[0] = 0;                        // r15
    sp[1] = 0;                        // r14
    sp[2] = (uint64_t)arg;            // r13
    sp[3] = (uint64_t)fn;             // r12
    sp[4] = 0;                        // rbp
    sp[5] = 0;                        // rbx
    sp[6] = (uint64_t)kthread_trampoline;
    t->rsp = (uint64_t)sp;
    return t;
}

Thread* create_user_thread(Process* p, const char* name, uint64_t entry, uint64_t user_stack, uint64_t arg) {
    Thread* t = alloc_thread(name);
    t->proc = p;
    t->holds_bkl = false;                         // user code never holds it
    auto* sp = (uint64_t*)(t->kstack_top - 96);
    for (int i = 0; i < 6; i++) sp[i] = 0;       // r15..rbx
    sp[3] = arg;                                 // r12 -> rdi in uthread_trampoline
    sp[6]  = (uint64_t)uthread_trampoline;
    sp[7]  = entry;                              // rip
    sp[8]  = p->abi==ProcessAbi::Native32?gdt::USER_CODE32:gdt::USER_CODE;                     // cs
    sp[9]  = 0x202;                              // rflags (IF)
    sp[10] = user_stack;                         // rsp
    sp[11] = gdt::USER_DATA;                     // ss
    t->rsp = (uint64_t)sp;
    publish(t, true);
    return t;
}

void yield() { schedule(); }

void sleep_ms(uint64_t ms) {
    if (!started) { while (ms--) cpu::pause(); return; }
    uint64_t f = rq_lock.lock_irqsave();
    Thread* t = me();
    t->wake_tick = timer::ticks() + (ms * timer::HZ + 999) / 1000;
    if (t->wake_tick == timer::ticks()) t->wake_tick++;
    t->state = ThreadState::Sleeping;
    schedule_locked();
    if (f & 0x200) asm volatile("sti" ::: "memory");
}

void exit() {
    cpu::cli();
    Thread* t = me();
    if (t->proc) process::on_thread_exit(t->proc);    // under the big lock (exit paths take it)
    rq_lock.lock();
    t->state = ThreadState::Dead;
    __atomic_add_fetch(&dead_threads, 1, __ATOMIC_RELAXED);
    schedule_locked();
    panic("sched: mrtvy thread se vratil");
}

// Timer interrupt on every CPU (interrupts off, no big lock).
void on_tick(uint64_t tick) {
    Cpu* c = this_cpu();
    SpinGuard g(rq_lock);
    c->cur->cpu_ticks++;
    ++sample_total;
    if(c->cur!=c->idle)++sample_busy;
    if (c->index == 0)                            // global time and sleepers: bootstrap CPU only
        for (Thread* t = all_threads; t; t = t->all_next)
            if (t->state == ThreadState::Sleeping && t->wake_tick <= tick) make_ready(t);
    if (c->slice_left) c->slice_left--;
    if (!c->slice_left || (c->cur == c->idle && rq_head)) c->need_resched = true;
}

void preempt_point() {                            // end of an interrupt, interrupts off
    if (started && this_cpu()->need_resched) {
        rq_lock.lock();
        schedule_locked();
    }
}

void kill_current_on_fault(InterruptFrame* f) {
    static const char* names[] = {"#DE deleni nulou", "#DB", "NMI", "#BP", "#OF", "#BR", "#UD neplatna instrukce",
        "#NM", "#DF", "?", "#TS", "#NP", "#SS", "#GP general protection", "#PF page fault"};
    Process* p = me()->proc;
    kset_color(color::RED);
    kprintf("\n[%s:%d] %s na RIP=0x%lx", p ? p->name : "?", p ? p->pid : 0,
            f->vector < 15 ? names[f->vector] : "vyjimka", f->rip);
    if (f->vector == 14) kprintf(", adresa 0x%lx", cpu::read_cr2());
    kprintf(" -> proces ukoncen\n");
    kreset_color();
    if (p) p->exit_code = -(int)f->vector - 128;
    exit();
}

const char* state_name(ThreadState s) {
    switch (s) {
    case ThreadState::Ready:    return "ready";
    case ThreadState::Running:  return "running";
    case ThreadState::Sleeping: return "sleeping";
    case ThreadState::Blocked:  return "blocked";
    case ThreadState::Dead:     return "dead";
    }
    return "?";
}

// Snapshot under rq_lock, callbacks without it (they may print or allocate).
void for_each(void (*fn)(Thread*, void*), void* ctx) {
    constexpr int MAX = 128;
    static Thread snap[MAX];
    int n = 0;
    {
        SpinGuard g(rq_lock);
        for (Thread* t = all_threads; t && n < MAX; t = t->all_next) {
            memcpy(&snap[n], t, __builtin_offsetof(Thread, fpu));
            n++;
        }
    }
    for (int i = 0; i < n; i++) fn(&snap[i], ctx);
}

}
