// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "keyboard.h"
#include "mouse.h"
#include "console.h"
#include "../../common/utf8.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/apic.h"
#include "../arch/x86_64/idt.h"
#include "../lib/sync.h"
#include "../proc/process.h"
#include "../sched/sched.h"

namespace {

constexpr int BUF = 256;
volatile char buffer[BUF];
volatile int head, tail;
keyboard::Keymap keymap;
WaitQueue readers;

void on_irq(InterruptFrame*) {
    uint32_t codepoints[2];
    uint8_t status=cpu::inb(0x64);if(!(status&1))return;uint8_t byte=cpu::inb(0x60);
    if(status&0x20){mouse::receive(byte);return;}
    unsigned n = keymap.feed(byte, codepoints);
    console::set_input_layout(keymap.layout()==keyboard::Layout::CZ);
    char text[8]; unsigned len = 0;
    for (unsigned i = 0; i < n; i++) {
        if (codepoints[i] == 3 && process::foreground()) {
            process::request_kill(process::foreground()); return;
        }
        len += utf8::encode(codepoints[i], text + len);
    }
    // Queue an entire key atomically: a full buffer cannot split a UTF-8 character.
    unsigned free = (tail - head - 1 + BUF) % BUF;
    if (len > free) return;
    for (unsigned i = 0; i < len; i++) { buffer[head] = text[i]; head = (head + 1) % BUF; }
    if (len) readers.wake_all();
}

} // namespace

namespace keyboard {

void init() {
    while (cpu::inb(0x64) & 1) cpu::inb(0x60);   // flush controller buffer
    idt::set_handler(vector::KEYBOARD, on_irq);
    ioapic::route_isa_irq(1, vector::KEYBOARD);
}

void set_layout(Layout value) { IrqGuard g; keymap.set_layout(value); console::set_input_layout(value==Layout::CZ); }
Layout layout() { return keymap.layout(); }

bool has_key() { return head != tail; }

int getchar_interruptible(volatile bool* abort) {
    for(;;){
        mouse::Event e;
        while(mouse::poll(e)){IrqGuard g;int c=console::pointer_event(e.dx,e.dy,e.buttons);if(c)return c;}
        IrqGuard g;
        if(head!=tail){char c=buffer[tail];tail=(tail+1)%BUF;return (uint8_t)c;}
        if(abort&&*abort)return -1;
        if(mouse::pending())continue;
        if(sched::running())readers.wait();else asm volatile("sti;hlt;cli":::"memory");
    }
}

char getchar() { return (char)getchar_interruptible(nullptr); }

void wake_readers() { readers.wake_all(); }

}
