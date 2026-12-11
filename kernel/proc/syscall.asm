; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
; SYSCALL entry. Per-CPU data through GS (see arch/x86_64/percpu.h):
;   gs:8  kernel stack of the running thread, gs:16 scratch for the user rsp.
; syscall_dispatch decides whether a call needs the big kernel lock.
bits 64

section .text
extern syscall_dispatch
extern compat_bad_syscall

global syscall_entry
syscall_entry:
    swapgs                              ; IF is clear (SFMASK)
    mov [gs:16], rsp
    mov rsp, [gs:8]
    push qword [gs:16]                  ; user rsp
    push r11                            ; user rflags
    push rcx                            ; user rip
    push rax
    push rdi
    push rsi
    push rdx
    push r10
    push r8
    push r9
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov rdi, rsp                        ; SyscallFrame*
    sti
    call syscall_dispatch
    cli
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    pop r9
    pop r8
    pop r10
    pop rdx
    pop rsi
    pop rdi
    pop rax
    pop rcx
    pop r11
    swapgs
    pop rsp
    o64 sysret

global compat_syscall_reject
compat_syscall_reject:
    ; AMD compatibility-mode SYSCALL must never return via native SYSRET.
    swapgs
    mov rsp, [gs:8]
    cld
    call compat_bad_syscall
    ud2

section .note.GNU-stack noalloc noexec nowrite progbits
