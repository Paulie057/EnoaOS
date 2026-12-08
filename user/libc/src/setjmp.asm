; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
; EnoaOS libc: setjmp / longjmp (System V x86-64 callee-saved registers)
bits 64
section .text
global setjmp
global longjmp
setjmp:
    mov [rdi], rbx
    mov [rdi + 8], rbp
    mov [rdi + 16], r12
    mov [rdi + 24], r13
    mov [rdi + 32], r14
    mov [rdi + 40], r15
    lea rdx, [rsp + 8]          ; stack pointer after our return
    mov [rdi + 48], rdx
    mov rdx, [rsp]              ; return address
    mov [rdi + 56], rdx
    xor eax, eax
    ret
longjmp:
    mov eax, esi
    test eax, eax
    jnz .go
    inc eax                     ; longjmp(env, 0) returns 1
.go:
    mov rbx, [rdi]
    mov rbp, [rdi + 8]
    mov r12, [rdi + 16]
    mov r13, [rdi + 24]
    mov r14, [rdi + 32]
    mov r15, [rdi + 40]
    mov rsp, [rdi + 48]
    jmp [rdi + 56]
section .note.GNU-stack noalloc noexec nowrite progbits
