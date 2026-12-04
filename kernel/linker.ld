/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS kernel - higher half at -2 GiB */
OUTPUT_FORMAT(elf64-x86-64)
ENTRY(kernel_start)

PHDRS {
    text   PT_LOAD FLAGS(5);  /* r-x */
    rodata PT_LOAD FLAGS(4);  /* r-- */
    data   PT_LOAD FLAGS(6);  /* rw- */
}

SECTIONS {
    . = 0xFFFFFFFF80000000;
    __kernel_start = .;

    .text : ALIGN(4096) { *(.text .text.*) } :text

    . = ALIGN(4096);
    __text_end = .;

    .rodata : ALIGN(4096) {
        *(.rodata .rodata.*)
        . = ALIGN(8);
        __init_array_start = .;
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array .ctors))
        __init_array_end = .;
    } :rodata

    . = ALIGN(4096);
    __rodata_end = .;

    .data : ALIGN(4096) { *(.data .data.*) } :data
    .bss  : ALIGN(4096) { *(COMMON) *(.bss .bss.*) } :data

    . = ALIGN(4096);
    __kernel_end = .;

    /DISCARD/ : { *(.eh_frame*) *(.note .note.*) *(.comment) }
}
