; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
; EnoaOS kernel entry + low-level CPU helpers
bits 64
section .text

extern kmain

; Bootloader jumps here with: RDI = BootInfo* (HHDM), RSP = 16-byte aligned boot stack.
global kernel_start
kernel_start:
    cli
    xor rbp, rbp
    call kmain          ; never returns
.hang:
    cli
    hlt
    jmp .hang

; void gdt_load(const Gdtr* gdtr, uint16_t code_sel, uint16_t data_sel)
global gdt_load
gdt_load:
    lgdt [rdi]
    mov ax, dx
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor ax, ax
    mov fs, ax
    mov gs, ax
    push rsi                ; new CS
    lea rax, [rel .reload]
    push rax
    retfq
.reload:
    ret

section .note.GNU-stack noalloc noexec nowrite progbits
