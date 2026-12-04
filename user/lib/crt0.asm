; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
; EnoaOS user runtime entry
bits 64
section .text._start
extern main
global _start
global __enoa_args
_start:
    mov [rel __enoa_args], rdi      ; argument string from the kernel
    xor rbp, rbp
    and rsp, -16
    call main
    mov edi, eax
    xor eax, eax        ; sys::EXIT
    syscall
.hang:
    jmp .hang

section .bss
__enoa_args: resq 1

section .note.GNU-stack noalloc noexec nowrite progbits
