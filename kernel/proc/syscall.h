// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

struct SyscallFrame {
    uint64_t r15, r14, r13, r12, rbp, rbx, r9, r8, r10, rdx, rsi, rdi, rax;
    uint64_t rip, rflags, rsp;    // user state (rcx, r11, rsp)
};

namespace syscall {
void init();                      // EFER.SCE, STAR, LSTAR, SFMASK
uint64_t count();
}
