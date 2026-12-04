// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "panic.h"
#include "arch/x86_64/cpu.h"
#include "arch/x86_64/idt.h"
#include "lib/print.h"

static const char* const EXC_NAMES[32] = {
    "Divide Error", "Debug", "NMI", "Breakpoint", "Overflow", "Bound Range Exceeded",
    "Invalid Opcode", "Device Not Available", "Double Fault", "Coprocessor Segment Overrun",
    "Invalid TSS", "Segment Not Present", "Stack-Segment Fault", "General Protection Fault",
    "Page Fault", "Reserved", "x87 FP Exception", "Alignment Check", "Machine Check",
    "SIMD FP Exception", "Virtualization", "Control Protection", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved", "Hypervisor Injection",
    "VMM Communication", "Security Exception", "Reserved",
};

static void banner() {
    kset_color(color::RED);
    kprintf("\n================ KERNEL PANIC ================\n");
}

void panic(const char* fmt, ...) {
    cpu::cli();
    banner();
    va_list ap; va_start(ap, fmt); kvprintf(fmt, ap); va_end(ap);
    kprintf("\nSystem zastaven.\n");
    cpu::halt_forever();
}

void panic_exception(InterruptFrame* f) {
    cpu::cli();
    banner();
    kprintf("Vyjimka #%lu: %s  (error 0x%lx)\n", f->vector, EXC_NAMES[f->vector & 31], f->error);
    if (f->vector == 14) {
        kprintf("CR2 = 0x%016lx  [%s, %s, %s]\n", cpu::read_cr2(),
                (f->error & 1) ? "protection" : "not-present",
                (f->error & 2) ? "write" : "read",
                (f->error & 4) ? "user" : "kernel");
    }
    kset_color(color::WHITE);
    kprintf("RIP=%016lx  CS=%04lx  RFLAGS=%016lx\n", f->rip, f->cs, f->rflags);
    kprintf("RSP=%016lx  SS=%04lx  CR3=%016lx\n", f->rsp, f->ss, cpu::read_cr3());
    kprintf("RAX=%016lx RBX=%016lx RCX=%016lx RDX=%016lx\n", f->rax, f->rbx, f->rcx, f->rdx);
    kprintf("RSI=%016lx RDI=%016lx RBP=%016lx R8 =%016lx\n", f->rsi, f->rdi, f->rbp, f->r8);
    kprintf("R9 =%016lx R10=%016lx R11=%016lx R12=%016lx\n", f->r9, f->r10, f->r11, f->r12);
    kprintf("R13=%016lx R14=%016lx R15=%016lx\n", f->r13, f->r14, f->r15);

    // walk the frame-pointer chain
    kset_color(color::GREY);
    kprintf("Backtrace:\n");
    auto* rbp = (uint64_t*)f->rbp;
    for (int i = 0; i < 10 && rbp && ((uint64_t)rbp >> 47) == 0x1FFFF; i++) {
        kprintf("  #%d  %016lx\n", i, rbp[1]);
        rbp = (uint64_t*)rbp[0];
    }
    kset_color(color::RED);
    kprintf("System zastaven.\n");
    cpu::halt_forever();
}
