// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "serial.h"
#include "../arch/x86_64/cpu.h"

namespace serial {

constexpr uint16_t COM1 = 0x3F8;
static bool present = false;

void init() {
    cpu::outb(COM1 + 1, 0x00);  // no interrupts
    cpu::outb(COM1 + 3, 0x80);  // DLAB
    cpu::outb(COM1 + 0, 0x01);  // divisor 1 -> 115200
    cpu::outb(COM1 + 1, 0x00);
    cpu::outb(COM1 + 3, 0x03);  // 8N1
    cpu::outb(COM1 + 2, 0xC7);  // FIFO
    cpu::outb(COM1 + 4, 0x1E);  // loopback test
    cpu::outb(COM1 + 0, 0xAE);
    if (cpu::inb(COM1 + 0) != 0xAE) return;
    cpu::outb(COM1 + 4, 0x0F);  // normal mode
    present = true;
}

void putc(char c) {
    if (!present) return;
    for (int i = 0; i < 100000 && !(cpu::inb(COM1 + 5) & 0x20); i++) cpu::pause();
    cpu::outb(COM1, (uint8_t)c);
}

void write(const char* s) { while (*s) putc(*s++); }

}
