; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
; Application processor start-up code. smp.cpp copies it to physical 0x8000;
; a SIPI starts the CPU there in 16-bit real mode. It switches to long mode
; with temporary page tables (identity-mapped low 2 MiB + the kernel's upper
; half) and jumps to ap_entry on a stack prepared by the bootstrap CPU.
;
; Parameters at 0x8F00:  +0 CR3 (32-bit), +8 stack, +16 64-bit entry point
bits 16
section .rodata

%define BASE 0x8000
%define PARAM 0x8F00
%define REL(x) (BASE + (x) - ap_trampoline)

global ap_trampoline
global ap_trampoline_end
ap_trampoline:
    cli
    cld
    xor ax, ax
    mov ds, ax
    lgdt [REL(gdt_ptr)]
    mov eax, cr0
    or eax, 1                       ; PE
    mov cr0, eax
    jmp dword 0x08:REL(pm32)

bits 32
pm32:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov eax, cr4
    or eax, (1 << 5)                ; PAE
    mov cr4, eax
    mov eax, [PARAM]
    mov cr3, eax
    mov ecx, 0xC0000080             ; EFER: long mode + no-execute
    rdmsr
    or eax, (1 << 8) | (1 << 11)
    wrmsr
    mov eax, cr0
    or eax, (1 << 31) | (1 << 16) | 1   ; PG, WP, PE
    mov cr0, eax
    jmp 0x18:REL(lm64)

bits 64
lm64:
    mov ax, 0x20
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov rsp, [PARAM + 8]
    mov rax, [PARAM + 16]
    xor rbp, rbp
    jmp rax

align 8
gdt:
    dq 0
    dq 0x00CF9A000000FFFF           ; 0x08 code, 32-bit
    dq 0x00CF92000000FFFF           ; 0x10 data
    dq 0x00AF9A000000FFFF           ; 0x18 code, 64-bit
    dq 0x00CF92000000FFFF           ; 0x20 data
gdt_ptr:
    dw gdt_ptr - gdt - 1
    dd REL(gdt)
ap_trampoline_end:

section .note.GNU-stack noalloc noexec nowrite progbits
