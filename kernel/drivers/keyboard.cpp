#include "keyboard.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/idt.h"

namespace {

const char MAP[128] = {
    0, 27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0, 'a','s','d','f','g','h','j','k','l',';','\'','`',
    0, '\\','z','x','c','v','b','n','m',',','.','/', 0,
    '*', 0, ' ',
};
const char MAP_SHIFT[128] = {
    0, 27, '!','@','#','$','%','^','&','*','(',')','_','+','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0, 'A','S','D','F','G','H','J','K','L',':','"','~',
    0, '|','Z','X','C','V','B','N','M','<','>','?', 0,
    '*', 0, ' ',
};

constexpr int BUF = 256;
volatile char buffer[BUF];
volatile int head, tail;
bool shift, ctrl, caps, extended;

void push(char c) {
    int next = (head + 1) % BUF;
    if (next != tail) { buffer[head] = c; head = next; }
}

void on_irq(InterruptFrame*) {
    uint8_t sc = cpu::inb(0x60);
    if (sc == 0xE0) { extended = true; return; }
    bool release = sc & 0x80;
    uint8_t code = sc & 0x7F;
    bool ext = extended; extended = false;

    switch (code) {
    case 0x2A: case 0x36: shift = !release; return;
    case 0x1D:            ctrl  = !release; return;
    case 0x3A:            if (!release) caps = !caps; return;
    }
    if (release || ext) return;

    char c = shift ? MAP_SHIFT[code] : MAP[code];
    if (!c) return;
    if (caps && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) c ^= 0x20;
    if (ctrl && ((c | 0x20) >= 'a' && (c | 0x20) <= 'z')) c = (c | 0x20) - 'a' + 1;
    push(c);
}

} // namespace

namespace keyboard {

void init() {
    while (cpu::inb(0x64) & 1) cpu::inb(0x60);   // flush controller buffer
    idt::set_irq_handler(1, on_irq);
}

bool has_key() { return head != tail; }

char getchar() {
    for (;;) {
        cpu::cli();
        if (head != tail) {
            char c = buffer[tail]; tail = (tail + 1) % BUF;
            cpu::sti();
            return c;
        }
        asm volatile("sti; hlt" ::: "memory");   // atomic: wake on next IRQ
    }
}

}
