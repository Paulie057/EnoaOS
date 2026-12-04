// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "sched.h"
#include "timer.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/fpu.h"
#include "../arch/x86_64/gdt.h"
#include "../arch/x86_64/idt.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../lib/sync.h"
#include "../mm/heap.h"
#include "../mm/vmm.h"
#include "../panic.h"
#include "../proc/process.h"

extern "C" void switch_context(uint64_t* save_rsp, uint64_t load_rsp);
extern "C" void kthread_trampoline();
extern "C" void uthread_trampoline();
extern "C" uint64_t syscall_kstack;       // syscall.asm

namespace {

Thread*  cur;
Thread*  idle_thread;
Thread*  all_threads;
Thread*  rq_head;
Thread*  rq_tail;
uint64_t next_id = 1;
uint32_t slice_left = sched::TIME_SLICE;
bool     need_resched;
bool     started;
uint64_t switches;

void enqueue(Thread* t) {
    t->next = nullptr;
    if (rq_tail) rq_tail->next = t; else rq_head = t;
    rq_tail = t;
}

Thread* dequeue() {
    Thread* t = rq_head;
    if (t) { rq_head = t->next; if (!rq_head) rq_tail = nullptr; t->next = nullptr; }
    return t;
}

void make_ready(Thread* t) {
    t->state = ThreadState::Ready;
    if (t != idle_thread) enqueue(t);
}

// Interrupts must be disabled.
void schedule() {
    Thread* prev = cur;
    if (prev->state == ThreadState::Running) make_ready(prev);
    Thread* next = dequeue();
    if (!next) next = idle_thread;
    need_resched = false;
    slice_left = sched::TIME_SLICE;
    if (next == prev) { prev->state = ThreadState::Running; return; }

    next->state = ThreadState::Running;
    cur = next;
    switches++;
    gdt::set_kernel_stack(next->kstack_top);
    syscall_kstack = next->kstack_top;
    vmm::activate(next->proc ? next->proc->as : vmm::kernel_space());
    fpu::save(prev->fpu);
    fpu::restore(next->fpu);
    switch_context(&prev->rsp, next->rsp);
}

Thread* alloc_thread(const char* name) {
    auto* t = new Thread{};
    t->id = next_id++;
    size_t n = strlen(name); if (n > sizeof(t->name) - 1) n = sizeof(t->name) - 1;
    memcpy(t->name, name, n);
    t->kstack = (uint8_t*)kmalloc(sched::KSTACK_SIZE);
    if (!t->kstack) panic("sched: nelze alokovat zasobnik");
    t->kstack_top = ((uint64_t)t->kstack + sched::KSTACK_SIZE) & ~0xFULL;
    fpu::init_state(t->fpu);
    return t;
}

void reap_dead() {
    IrqGuard g;
    Thread** link = &all_threads;
    while (Thread* t = *link) {
        if (t->state != ThreadState::Dead || t == cur) { link = &t->all_next; continue; }
        *link = t->all_next;
        if (t->proc) process::on_reap(t->proc);
        kfree(t->kstack);
        delete t;
    }
}

void idle_main(void*) {
    for (;;) {
        reap_dead();
        asm volatile("sti; hlt" ::: "memory");
    }
}

} // namespace

extern "C" [[noreturn]] void sched_thread_exit() { sched::exit(); }

// ------------------------------------------------------------------ WaitQueue
void WaitQueue::wait() {
    Thread* t = cur;
    t->state = ThreadState::Blocked;
    t->next = head;
    head = t;
    schedule();
}

void WaitQueue::wake_all() {
    IrqGuard g;
    while (Thread* t = head) {
        head = t->next;
        if (t->state == ThreadState::Blocked) make_ready(t);
    }
    if (cur == idle_thread && rq_head) need_resched = true;
}

// ------------------------------------------------------------------ API
namespace sched {

Thread* build_kthread(const char* name, void (*fn)(void*), void* arg);

Thread* current() { return cur; }
bool running() { return started; }
uint64_t context_switches() { return switches; }

void init() {
    auto* boot = new Thread{};
    boot->id = next_id++;
    memcpy(boot->name, "kmain", 6);
    boot->state = ThreadState::Running;
    fpu::init_state(boot->fpu);
    uint64_t rsp; asm volatile("mov %%rsp, %0" : "=r"(rsp));
    boot->kstack_top = rsp;   // boot stack from the bootloader; kmain never enters ring 3
    boot->all_next = all_threads; all_threads = boot;
    cur = boot;
    gdt::set_kernel_stack(boot->kstack_top);
    syscall_kstack = boot->kstack_top;

    idle_thread = build_kthread("idle", idle_main, nullptr);   // never sits in the run queue
    idle_thread->state = ThreadState::Ready;
    idle_thread->all_next = all_threads; all_threads = idle_thread;
    started = true;
}

Thread* spawn_kernel(const char* name, void (*fn)(void*), void* arg) {
    Thread* t = build_kthread(name, fn, arg);
    IrqGuard g;
    t->all_next = all_threads; all_threads = t;
    make_ready(t);
    return t;
}

Thread* build_kthread(const char* name, void (*fn)(void*), void* arg) {
    Thread* t = alloc_thread(name);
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
    auto* sp = (uint64_t*)(t->kstack_top - 96);
    for (int i = 0; i < 6; i++) sp[i] = 0;       // r15..rbx
    sp[3] = arg;                                 // r12 -> rdi in uthread_trampoline
    sp[6]  = (uint64_t)uthread_trampoline;
    sp[7]  = entry;                              // rip
    sp[8]  = gdt::USER_CODE;                     // cs
    sp[9]  = 0x202;                              // rflags (IF)
    sp[10] = user_stack;                         // rsp
    sp[11] = gdt::USER_DATA;                     // ss
    t->rsp = (uint64_t)sp;
    IrqGuard g;
    t->all_next = all_threads; all_threads = t;
    make_ready(t);
    return t;
}

void yield() {
    IrqGuard g;
    schedule();
}

void sleep_ms(uint64_t ms) {
    if (!started) { while (ms--) cpu::pause(); return; }
    IrqGuard g;
    cur->wake_tick = timer::ticks() + (ms * timer::HZ + 999) / 1000;
    if (cur->wake_tick == timer::ticks()) cur->wake_tick++;
    cur->state = ThreadState::Sleeping;
    schedule();
}

void exit() {
    cpu::cli();
    Thread* t = cur;
    t->state = ThreadState::Dead;
    if (t->proc) process::on_thread_exit(t->proc);
    schedule();
    panic("sched: mrtvy thread se vratil");
}

void on_tick(uint64_t tick) {
    cur->cpu_ticks++;
    for (Thread* t = all_threads; t; t = t->all_next)
        if (t->state == ThreadState::Sleeping && t->wake_tick <= tick) make_ready(t);
    if (slice_left) slice_left--;
    if (!slice_left || (cur == idle_thread && rq_head)) need_resched = true;
}

void preempt_point() {
    if (started && need_resched) schedule();
}

void kill_current_on_fault(InterruptFrame* f) {
    static const char* names[] = {"#DE deleni nulou", "#DB", "NMI", "#BP", "#OF", "#BR", "#UD neplatna instrukce",
        "#NM", "#DF", "?", "#TS", "#NP", "#SS", "#GP general protection", "#PF page fault"};
    Process* p = cur->proc;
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

void for_each(void (*fn)(Thread*, void*), void* ctx) {
    IrqGuard g;
    for (Thread* t = all_threads; t; t = t->all_next) fn(t, ctx);
}

}
