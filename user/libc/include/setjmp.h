/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: non-local jumps */
#ifndef _ENOA_SETJMP_H
#define _ENOA_SETJMP_H
typedef unsigned long jmp_buf[8];    /* rbx rbp r12 r13 r14 r15 rsp rip */
#ifdef __cplusplus
extern "C" {
#endif
int setjmp(jmp_buf env) __attribute__((returns_twice));
_Noreturn void longjmp(jmp_buf env, int value);
#ifdef __cplusplus
}
#endif
#define _setjmp setjmp
#define _longjmp longjmp
#endif
