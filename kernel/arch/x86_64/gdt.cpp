// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "gdt.h"
#include "cpu.h"
#include "percpu.h"
#include "../../mm/heap.h"

Cpu cpus[MAX_CPUS];
int cpu_count = 1;

namespace {
struct [[gnu::packed]] Gdtr { uint16_t limit; uint64_t base; };
alignas(16) uint8_t bsp_df_stack[16384];   // IST1 of the bootstrap CPU (no heap yet)
}

extern "C" void gdt_load(const Gdtr* gdtr, uint16_t code_sel, uint16_t data_sel);

namespace gdt {

void init_cpu(Cpu* c) {
    c->self = c;
    c->gdt[0] = 0;
    c->gdt[1] = 0x00AF9A000000FFFFULL; // kernel code, 64-bit
    c->gdt[2] = 0x00CF92000000FFFFULL; // kernel data
    c->gdt[3] = 0x00CFF2000000FFFFULL; // user data
    c->gdt[4] = 0x00AFFA000000FFFFULL; // user code, 64-bit

    uint8_t* df = c->index ? (uint8_t*)kmalloc(16384) : bsp_df_stack;
    c->tss.ist[IST_DOUBLE_FAULT - 1] = (uint64_t)(df + 16384) & ~0xFULL;
    c->tss.iomap_base = sizeof(Cpu::Tss);

    uint64_t base = (uint64_t)&c->tss, limit = sizeof(Cpu::Tss) - 1;
    c->gdt[5] = (limit & 0xFFFF) | ((base & 0xFFFFFF) << 16) | (0x89ULL << 40) |
                (((limit >> 16) & 0xF) << 48) | (((base >> 24) & 0xFF) << 56);
    c->gdt[6] = base >> 32;
    c->gdt[7] = 0x00CFFA000000FFFFULL; // ring 3, 32-bit code (L=0, D=1)

    Gdtr gdtr{sizeof(c->gdt) - 1, (uint64_t)c->gdt};
    gdt_load(&gdtr, KERNEL_CODE, KERNEL_DATA);           // also zeroes the GS selector and base
    asm volatile("ltr %0" :: "r"(TSS));
    cpu::wrmsr(0xC0000101, (uint64_t)c);                 // GS_BASE: per-CPU data in the kernel
    cpu::wrmsr(0xC0000102, 0);                           // KERNEL_GS_BASE: user value after swapgs
}

void init() { init_cpu(&cpus[0]); }

void set_kernel_stack(uint64_t rsp0) { this_cpu()->tss.rsp[0] = rsp0; }

}
