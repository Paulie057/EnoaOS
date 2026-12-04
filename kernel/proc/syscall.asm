; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
; SYSCALL entry. Single CPU for now: the kernel stack comes from a global that the
; scheduler updates on every switch (SMP will move this to per-CPU data via swapgs).
bits 64

section .bss
global syscall_kstack
syscall_kstack:   resq 1
syscall_user_rsp: resq 1

section .text
extern syscall_dispatch

global syscall_entry
syscall_entry:
    mov [rel syscall_user_rsp], rsp
    mov rsp, [rel syscall_kstack]
    push qword [rel syscall_user_rsp]   ; user rsp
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
    pop rsp
    o64 sysret

section .note.GNU-stack noalloc noexec nowrite progbits
