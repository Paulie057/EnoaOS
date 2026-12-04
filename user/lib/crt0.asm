; EnoaOS user runtime entry
bits 64
section .text._start
extern main
global _start
_start:
    xor rbp, rbp
    and rsp, -16
    call main
    mov edi, eax
    xor eax, eax        ; sys::EXIT
    syscall
.hang:
    jmp .hang

section .note.GNU-stack noalloc noexec nowrite progbits
