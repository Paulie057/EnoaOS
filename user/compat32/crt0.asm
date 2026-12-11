; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
bits 32
section .text
global _start
global enoa32_syscall
extern main
_start:
    ; EDI points to the native raw argument string. cdecl stack alignment.
    xor ebp,ebp
    and esp,-16
    sub esp,12
    push edi
    call main
    add esp,16
    mov ebx,eax
    xor eax,eax
    int 0x80
    ud2
enoa32_syscall:
    push ebx
    mov eax,[esp+8]
    mov ebx,[esp+12]
    mov ecx,[esp+16]
    mov edx,[esp+20]
    int 0x80
    pop ebx
    ret
section .note.GNU-stack noalloc noexec nowrite progbits
