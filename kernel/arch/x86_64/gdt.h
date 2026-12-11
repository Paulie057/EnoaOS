// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace gdt {
constexpr uint16_t KERNEL_CODE = 0x08;
constexpr uint16_t KERNEL_DATA = 0x10;
constexpr uint16_t USER_DATA   = 0x18 | 3;
constexpr uint16_t USER_CODE   = 0x20 | 3;
constexpr uint16_t TSS         = 0x28;
constexpr uint16_t USER_CODE32 = 0x38 | 3; // i386 compatibility mode; not enabled for execution yet

constexpr int IST_DOUBLE_FAULT = 1;

}
struct Cpu;
namespace gdt {
void init();                            // bootstrap CPU
void init_cpu(Cpu* c);                  // GDT, TSS and GS base of one CPU
void set_kernel_stack(uint64_t rsp0);   // TSS.RSP0: stack used on ring 3 -> ring 0
}
