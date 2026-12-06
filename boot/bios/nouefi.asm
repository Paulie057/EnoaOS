; SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
; Copyright (c) 2026 EnoaSoft. All rights reserved.
;
; Legacy BIOS El Torito boot image (no emulation). EnoaOS needs UEFI; on a
; BIOS-only boot this explains how to fix the virtual machine and halts.
bits 16
org 0x7C00

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    mov ax, 0x0003          ; 80x25 text mode, clears the screen
    int 0x10
    mov si, msg
.next:
    lodsb
    test al, al
    jz .halt
    mov ah, 0x0E
    mov bx, 0x000F
    int 0x10
    jmp .next
.halt:
    cli
    hlt
    jmp .halt

msg:
    db 13, 10, "  EnoaOS", 13, 10, 13, 10
    db "  This computer started in legacy BIOS mode, but EnoaOS needs UEFI.", 13, 10, 13, 10
    db "  VirtualBox: power off the VM, open Settings > System > Motherboard", 13, 10
    db "  and tick 'Enable EFI (special OSes only)', then start it again.", 13, 10, 13, 10
    db "  Real PC: switch the firmware to UEFI mode (disable CSM/Legacy).", 13, 10, 13, 10
    db "  ---", 13, 10
    db "  Pocitac nabehl v rezimu BIOS, EnoaOS potrebuje UEFI.", 13, 10
    db "  VirtualBox: vypni VM, Nastaveni > System > Zakladni deska", 13, 10
    db "  a zaskrtni 'Povolit EFI', pak VM znovu spust.", 13, 10, 0

times 2048 - ($ - $$) db 0
