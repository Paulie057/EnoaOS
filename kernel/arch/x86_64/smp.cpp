// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "smp.h"
#include "acpi.h"
#include "apic.h"
#include "cpu.h"
#include "fpu.h"
#include "gdt.h"
#include "idt.h"
#include "percpu.h"
#include "pic.h"
#include "../../lib/bkl.h"
#include "../../lib/string.h"
#include "../../mm/heap.h"
#include "../../mm/pmm.h"
#include "../../mm/vmm.h"
#include "../../proc/syscall.h"
#include "../../sched/sched.h"
#include "../../sched/timer.h"

extern "C" uint8_t ap_trampoline[], ap_trampoline_end[];

namespace {

constexpr uint64_t CODE = 0x8000, PARAM = 0x8F00, PML4 = 0x9000, PDPT = 0xA000, PD = 0xB000;
constexpr uint64_t AP_STACK = 64 * 1024;

uint64_t bsp_cr0, bsp_cr4;
Cpu* volatile starting;
volatile bool arrived;

template <typename T> T* low(uint64_t phys) { return (T*)pmm::phys_to_virt(phys); }

} // namespace

// First C++ code of an application processor (on its own stack, temporary CR3).
extern "C" [[noreturn]] void ap_entry() {
    asm volatile("mov %0, %%cr3" :: "r"(vmm::kernel_space()->pml4_phys) : "memory");
    asm volatile("mov %0, %%cr4" :: "r"(bsp_cr4));
    asm volatile("mov %0, %%cr0" :: "r"(bsp_cr0));
    Cpu* c = starting;
    c->self = c;
    cpu::wrmsr(0xC0000101, (uint64_t)c);   // this_cpu() works from here
    bkl::acquire();                   // kernel code (heap included) from here on; IF is still clear
    gdt::init_cpu(c);                 // own GDT/TSS, GS base -> c
    idt::load();
    fpu::init();
    syscall::init();                  // EFER.SCE, STAR, LSTAR, SFMASK are per CPU
    lapic::init_ap();
    c->apic_id = lapic::id();
    lapic::start_timer_ap(timer::HZ, vector::TIMER);
    c->online = true;
    arrived = true;
    sched::run_ap(c);                 // idle loop; releases the lock while halted
}

namespace smp {

int start() {
    const auto& info = acpi::info();
    uint32_t me = lapic::id();
    cpus[0].apic_id = me;
    if (info.cpu_count < 2) return 1;

    asm volatile("mov %%cr0, %0" : "=r"(bsp_cr0));
    asm volatile("mov %%cr4, %0" : "=r"(bsp_cr4));

    // trampoline + temporary tables in the reserved first MiB
    memcpy(low<uint8_t>(CODE), ap_trampoline, (size_t)(ap_trampoline_end - ap_trampoline));
    auto* pml4 = low<uint64_t>(PML4); auto* pdpt = low<uint64_t>(PDPT); auto* pd = low<uint64_t>(PD);
    memset(pml4, 0, 4096); memset(pdpt, 0, 4096); memset(pd, 0, 4096);
    auto* kernel = (uint64_t*)pmm::phys_to_virt(vmm::kernel_space()->pml4_phys);
    for (int i = 256; i < 512; i++) pml4[i] = kernel[i];
    pml4[0] = PDPT | 3;
    pdpt[0] = PD | 3;
    pd[0] = 0x83;                                     // 2 MiB identity page for the trampoline

    for (uint32_t i = 0; i < info.cpu_count && cpu_count < MAX_CPUS; i++) {
        uint32_t id = info.cpu_apic_ids[i];
        if (id == me) continue;
        Cpu* c = &cpus[cpu_count];
        memset((void*)c, 0, sizeof(*c));
        c->index = (uint32_t)cpu_count;
        auto* stack = (uint8_t*)kmalloc(AP_STACK);
        auto* param = low<uint64_t>(PARAM);
        param[0] = PML4;
        param[1] = (((uint64_t)stack + AP_STACK) & ~0xFULL) - 8;   // as if called: rsp+8 aligned
        param[2] = (uint64_t)ap_entry;
        starting = c;
        arrived = false;
        cpu_count++;                                  // counted before it runs: its idle thread is never queued
        asm volatile("" ::: "memory");

        // INIT, wait 10 ms, SIPI twice (Intel SDM 8.4.4.1). The other CPU needs
        // the kernel lock to finish starting: drop it, with interrupts off so
        // this thread cannot be moved meanwhile, and wait on the PIT.
        asm volatile("cli");
        bkl::release();                               // kmain holds it; give it to the starting CPU
        lapic::send_init(id);
        pit::wait_ms(10);
        lapic::send_startup(id, (uint8_t)(CODE >> 12));
        pit::wait_ms(1);
        if (!arrived) lapic::send_startup(id, (uint8_t)(CODE >> 12));
        for (int ms = 0; ms < 500 && !arrived; ms++) pit::wait_ms(1);
        bkl::acquire();
        asm volatile("sti");
        if (!arrived) { cpu_count--; kfree(stack); continue; }
    }
    return cpu_count;
}

}
