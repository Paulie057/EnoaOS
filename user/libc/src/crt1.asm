; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
; crt1.o for programs compiled on EnoaOS (TinyCC): the kernel passes the
; argument string in rdi; libc splits it and calls main(argc, argv).
bits 64
section .text
extern main
extern __enoa_libc_start
global _start
global __enoa_args
_start:
    mov [rel __enoa_args], rdi
    xor rbp, rbp
    and rsp, -16
    lea rdi, [rel main]
    call __enoa_libc_start
    mov edi, eax
    xor eax, eax        ; EXIT
    syscall
.hang:
    jmp .hang
section .bss
align 8
__enoa_args: resq 1
section .note.GNU-stack noalloc noexec nowrite progbits
