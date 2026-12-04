// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "pic.h"
#include "cpu.h"

namespace pic {

void disable() {
    using namespace cpu;
    // remap to 0xF0-0xFF first so a stray IRQ can never look like a CPU exception
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();
    outb(0x21, 0xF0); io_wait();
    outb(0xA1, 0xF8); io_wait();
    outb(0x21, 4);    io_wait();
    outb(0xA1, 2);    io_wait();
    outb(0x21, 1);    io_wait();
    outb(0xA1, 1);    io_wait();
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);
}

}

namespace pit {

static void wait_chunk(uint32_t ms) {
    uint16_t count = (uint16_t)(1193182u * ms / 1000u);
    uint8_t gate = cpu::inb(0x61);
    cpu::outb(0x61, (gate & ~0x02) & ~0x01);        // speaker off, gate low
    cpu::outb(0x43, 0xB0);                            // ch2, lo/hi, mode 0
    cpu::outb(0x42, count & 0xFF);
    cpu::outb(0x42, count >> 8);
    gate = cpu::inb(0x61);
    cpu::outb(0x61, gate | 0x01);                     // gate high -> start counting
    while (!(cpu::inb(0x61) & 0x20)) cpu::pause();    // OUT2 goes high at terminal count
}

void wait_ms(uint32_t ms) {
    while (ms) {
        uint32_t c = ms > 50 ? 50 : ms;
        wait_chunk(c);
        ms -= c;
    }
}

}
