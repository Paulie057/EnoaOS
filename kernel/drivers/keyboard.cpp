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
// Window-manager shortcuts wait here; readers hand them to the desktop.
constexpr unsigned WM_BUF = 16;
volatile uint32_t wm_keys[WM_BUF];
volatile unsigned wm_head, wm_tail;

const char* vt_sequence(uint32_t c) {
    switch (c) {
    case keyboard::KEY_UP: return "\x1b[A";
    case keyboard::KEY_DOWN: return "\x1b[B";
    case keyboard::KEY_RIGHT: return "\x1b[C";
    case keyboard::KEY_LEFT: return "\x1b[D";
    case keyboard::KEY_HOME: return "\x1b[H";
    case keyboard::KEY_END: return "\x1b[F";
    case keyboard::KEY_INSERT: return "\x1b[2~";
    case keyboard::KEY_DELETE: return "\x1b[3~";
    case keyboard::KEY_PAGE_UP: return "\x1b[5~";
    case keyboard::KEY_PAGE_DOWN: return "\x1b[6~";
    default: return nullptr;
    }
}

void deliver(uint8_t byte) {
    uint32_t codepoints[2];
    unsigned n = keymap.feed(byte, codepoints);
    console::set_input_layout(keymap.layout()==keyboard::Layout::CZ);
    char text[16]; unsigned len = 0;
    for (unsigned i = 0; i < n; i++) {
        if (codepoints[i] == 3 && process::foreground()) {
            process::request_kill(process::foreground()); return;
        }
        if (keyboard::is_wm_key(codepoints[i])) {
            if ((wm_head + 1) % WM_BUF != wm_tail) { wm_keys[wm_head] = codepoints[i]; wm_head = (wm_head + 1) % WM_BUF; }
            readers.wake_all();
            continue;
        }
        if (const char* seq = vt_sequence(codepoints[i])) {   // navigation key: VT100 escape sequence
            for (const char* s = seq; *s; s++) text[len++] = *s;
            continue;
        }
        len += utf8::encode(codepoints[i], text + len);
    }
    // Queue an entire key atomically: a full buffer cannot split a UTF-8 character.
    unsigned free = (tail - head - 1 + BUF) % BUF;
    if (len > free) return;
    for (unsigned i = 0; i < len; i++) { buffer[head] = text[i]; head = (head + 1) % BUF; }
    if (len) readers.wake_all();
}

void on_irq(InterruptFrame*) {
    uint8_t status=cpu::inb(0x64);if(status==0xff||!(status&1))return;
    uint8_t byte=cpu::inb(0x60);
    if(status&0xc0)return; // discard controller parity/timeout errors
    if(status&0x20){mouse::receive(byte);return;}
    deliver(byte);
}

} // namespace

namespace keyboard {

void init() {
    // flush the controller buffer; bounded because machines without an i8042 read 0xFF here
    for(int i=0;i<64;i++){
        uint8_t status=cpu::inb(0x64);
        if(status==0xff||!(status&1))break;
        cpu::inb(0x60);
    }
    idt::set_handler(vector::KEYBOARD, on_irq);
    ioapic::route_isa_irq(1, vector::KEYBOARD);
}

void set_layout(Layout value) { IrqGuard g; keymap.set_layout(value); console::set_input_layout(value==Layout::CZ); }
Layout layout() { return keymap.layout(); }

bool has_key() { return head != tail; }

void inject_scancode(uint8_t byte) { IrqGuard g; deliver(byte); }

int getchar_interruptible(volatile bool* abort,bool desktop_events) {
    for(;;){
        mouse::Event e;
        while(mouse::poll(e)){IrqGuard g;int c=console::pointer_event(e.dx,e.dy,e.buttons);if(c && (c<256 || desktop_events))return c;}
        IrqGuard g;
        while(wm_tail!=wm_head){
            uint32_t k=wm_keys[wm_tail];wm_tail=(wm_tail+1)%WM_BUF;
            int c=console::wm_command(k);
            // Launch requests (Win+E) need the desktop shell; other shortcuts act directly.
            if(c && desktop_events)return c;
        }
        if(head!=tail){char c=buffer[tail];tail=(tail+1)%BUF;return (uint8_t)c;}
        if(abort&&*abort)return -1;
        if(mouse::pending())continue;
        if(sched::running())readers.wait();else asm volatile("sti;hlt;cli":::"memory");
    }
}

// Kernel screens (shell, menus, file manager) keep their old key codes: an
// arrow sequence becomes 16 (up) or 14 (down), other sequences are dropped.
// The sequence was queued in one piece, so its bytes are already buffered.
int get_event() {
    for (;;) {
        int c = getchar_interruptible(nullptr,true);
        if (c != 27) return c;
        IrqGuard g;
        if (head == tail || buffer[tail] != '[') return 27;         // a plain Esc
        tail = (tail + 1) % BUF;
        char final = 0;
        while (head != tail) {
            char b = buffer[tail]; tail = (tail + 1) % BUF;
            if ((b >= 'A' && b <= 'Z') || b == '~') { final = b; break; }
        }
        if (final == 'A') return 16;
        if (final == 'B') return 14;
    }
}

char getchar() {
    for(;;){int c=get_event();if(c>=0&&c<256)return (char)c;}
}

void wake_readers() { readers.wake_all(); }

}
