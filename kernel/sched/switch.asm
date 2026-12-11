; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
; Context switching and thread entry trampolines.
bits 64
section .text

extern sched_thread_exit
extern sched_thread_start          ; releases the scheduler lock, takes the big lock if the thread holds it

; void switch_context(uint64_t* save_rsp, uint64_t load_rsp)
; Saves callee-saved registers on the current stack, swaps stacks, restores.
global switch_context
switch_context:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov [rdi], rsp
    mov rsp, rsi
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

; First run of a kernel thread: r12 = entry, r13 = argument.
global kthread_trampoline
kthread_trampoline:
    call sched_thread_start
    sti
    mov rdi, r13
    call r12
    call sched_thread_exit          ; never returns

; First run of a user thread: an iretq frame (rip, cs, rflags, rsp, ss) is on the stack.
global uthread_trampoline
uthread_trampoline:
    push r12
    call sched_thread_start         ; user threads hold no big lock
    pop rdi                         ; argument string for crt0
    cmp qword [rsp+8], 0x3b
    jne .native64
    mov ax, 0x1b
    mov ds, ax
    mov es, ax
.native64:
    swapgs                          ; user GS base in, per-CPU pointer parked
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor ebp, ebp
    xor r8d, r8d
    xor r9d, r9d
    xor r10d, r10d
    xor r11d, r11d
    xor r12d, r12d
    xor r13d, r13d
    xor r14d, r14d
    xor r15d, r15d
    iretq

section .note.GNU-stack noalloc noexec nowrite progbits
