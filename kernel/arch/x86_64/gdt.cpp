// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "gdt.h"

namespace {

struct [[gnu::packed]] Tss {
    uint32_t reserved0;
    uint64_t rsp[3];
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
};

struct [[gnu::packed]] Gdtr { uint16_t limit; uint64_t base; };

alignas(16) uint64_t gdt_table[7];
alignas(16) Tss      tss;
alignas(16) uint8_t  df_stack[16384];   // IST1: double fault

} // namespace

extern "C" void gdt_load(const Gdtr* gdtr, uint16_t code_sel, uint16_t data_sel);

namespace gdt {

void init() {
    gdt_table[0] = 0;
    gdt_table[1] = 0x00AF9A000000FFFFULL; // kernel code, 64-bit
    gdt_table[2] = 0x00CF92000000FFFFULL; // kernel data
    gdt_table[3] = 0x00CFF2000000FFFFULL; // user data
    gdt_table[4] = 0x00AFFA000000FFFFULL; // user code, 64-bit

    tss.ist[IST_DOUBLE_FAULT - 1] = (uint64_t)(df_stack + sizeof(df_stack));
    tss.iomap_base = sizeof(Tss);

    uint64_t base = (uint64_t)&tss, limit = sizeof(Tss) - 1;
    gdt_table[5] = (limit & 0xFFFF) | ((base & 0xFFFFFF) << 16) | (0x89ULL << 40) |
                   (((limit >> 16) & 0xF) << 48) | (((base >> 24) & 0xFF) << 56);
    gdt_table[6] = base >> 32;

    Gdtr gdtr{sizeof(gdt_table) - 1, (uint64_t)gdt_table};
    gdt_load(&gdtr, KERNEL_CODE, KERNEL_DATA);
    asm volatile("ltr %0" :: "r"(TSS));
}

void set_kernel_stack(uint64_t rsp0) { tss.rsp[0] = rsp0; }

}
