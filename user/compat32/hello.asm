; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
; Native EnoaOS i386 smoke fixture. This is not a Linux binary.
bits 32
global _start
section .text
_start:
    cmp byte [edi], 'f'
    je .fault
    cmp byte [edi], 's'
    je .legacy
    ; unknown call must fail without reaching the 64-bit dispatch
    mov eax, 0x7fffffff
    int 0x80
    cmp eax, -38
    jne .fail
    ; invalid user pointer must be rejected
    mov eax, 1
    mov ebx, 1
    mov ecx, 0xc0000000
    mov edx, 4
    int 0x80
    cmp eax, -14
    jne .fail
    ; stack access and heap query must stay below 4 GiB
    push dword 0x11223344
    pop eax
    cmp eax, 0x11223344
    jne .fail
    mov eax, 25
    xor ebx, ebx
    int 0x80
    test eax, eax
    jz .fail
    cmp eax, 0xbf000000
    jae .fail
    mov eax, 5
    int 0x80
    test eax, eax
    jle .fail
    mov eax, 3
    mov ebx, 50
    int 0x80
    test eax,eax
    jnz .fail
    mov eax, 4
    int 0x80
    mov eax, 1
    mov ebx, 1
    mov ecx, message
    mov edx, message_len
    int 0x80
    cmp eax, message_len
    jne .fail
    mov ebx, 32
    jmp .exit
.fault:
    ud2
.legacy:
    db 0x0f,0x05 ; legacy SYSCALL: rejected by CSTAR or raises #UD
.fail:
    mov ebx, 99
.exit:
    xor eax, eax
    int 0x80
    ud2
section .rodata
message: db "ELF32: Hello from native i386 ring 3!",10
message_len equ $-message
section .note.GNU-stack noalloc noexec nowrite progbits
