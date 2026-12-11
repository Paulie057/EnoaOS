; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
; Interrupt stubs for all 256 vectors (0-31 CPU exceptions, 32+ APIC interrupts).
bits 64
section .text

extern isr_dispatch

%macro ISR_NOERR 1
isr_%1:
    push 0
    push %1
    jmp isr_common
%endmacro

%macro ISR_ERR 1
isr_%1:
    push %1
    jmp isr_common
%endmacro

; Frame on entry: vector, error, rip, cs, rflags, rsp, ss. Coming from ring 3
; the GS base still holds the user value: swap in the per-CPU pointer.
isr_common:
    test byte [rsp + 24], 3
    jz .from_kernel
    swapgs
.from_kernel:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    cld
    mov rdi, rsp            ; InterruptFrame*
    call isr_dispatch
    cmp qword [rsp + 144], 0x3b ; return to flat 32-bit user code
    jne .restore_regs
    mov ax, 0x1b
    mov ds, ax
    mov es, ax
.restore_regs:
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16             ; vector + error code
    test byte [rsp + 8], 3  ; returning to ring 3?
    jz .to_kernel
    swapgs
.to_kernel:
    iretq

; exceptions with an error code: 8, 10-14, 17, 21, 29, 30
%assign i 0
%rep 256
  %if i == 8 || (i >= 10 && i <= 14) || i == 17 || i == 21 || i == 29 || i == 30
    ISR_ERR i
  %else
    ISR_NOERR i
  %endif
  %assign i i+1
%endrep

section .rodata
global isr_stub_table
isr_stub_table:
%assign i 0
%rep 256
    dq isr_ %+ i
  %assign i i+1
%endrep

section .note.GNU-stack noalloc noexec nowrite progbits
