// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "print.h"
#include <stdint.h>
#include "../drivers/console.h"
#include "../drivers/serial.h"
#include "sync.h"

namespace {

struct Sink {
    void (*put)(void* ctx, char c);
    void* ctx;
};

void out_num(Sink& s, uint64_t v, int base, bool upper, bool neg, int width, bool zero, bool left) {
    char buf[24]; int n = 0;
    const char* digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    do { buf[n++] = digits[v % base]; v /= base; } while (v);
    int len = n + (neg ? 1 : 0);
    if (!left && !zero) for (int i = len; i < width; i++) s.put(s.ctx, ' ');
    if (neg) s.put(s.ctx, '-');
    if (!left && zero) for (int i = len; i < width; i++) s.put(s.ctx, '0');
    while (n) s.put(s.ctx, buf[--n]);
    if (left) for (int i = len; i < width; i++) s.put(s.ctx, ' ');
}

void format(Sink& s, const char* f, va_list ap) {
    for (; *f; f++) {
        if (*f != '%') { s.put(s.ctx, *f); continue; }
        f++;
        bool left = false, zero = false;
        for (;; f++) {
            if (*f == '-') left = true;
            else if (*f == '0') zero = true;
            else break;
        }
        int width = 0;
        while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        int lng = 0;
        while (*f == 'l' || *f == 'z') { lng++; f++; }

        switch (*f) {
        case 'c': s.put(s.ctx, (char)va_arg(ap, int)); break;
        case 's': {
            const char* str = va_arg(ap, const char*);
            if (!str) str = "(null)";
            int len = 0; while (str[len]) len++;
            if (!left) for (int i = len; i < width; i++) s.put(s.ctx, ' ');
            while (*str) s.put(s.ctx, *str++);
            if (left) for (int i = len; i < width; i++) s.put(s.ctx, ' ');
            break;
        }
        case 'd': case 'i': {
            int64_t v = lng ? va_arg(ap, int64_t) : va_arg(ap, int);
            out_num(s, v < 0 ? -(uint64_t)v : v, 10, false, v < 0, width, zero, left);
            break;
        }
        case 'u': out_num(s, lng ? va_arg(ap, uint64_t) : va_arg(ap, unsigned), 10, false, false, width, zero, left); break;
        case 'x': out_num(s, lng ? va_arg(ap, uint64_t) : va_arg(ap, unsigned), 16, false, false, width, zero, left); break;
        case 'X': out_num(s, lng ? va_arg(ap, uint64_t) : va_arg(ap, unsigned), 16, true,  false, width, zero, left); break;
        case 'p': s.put(s.ctx, '0'); s.put(s.ctx, 'x'); out_num(s, (uint64_t)va_arg(ap, void*), 16, false, false, 16, true, false); break;
        case '%': s.put(s.ctx, '%'); break;
        case 0: return;
        default: s.put(s.ctx, '%'); s.put(s.ctx, *f); break;
        }
    }
}

void put_kernel(void*, char c) {
    console::putc(c);
    if (c == '\n') serial::putc('\r');
    serial::putc(c);
}

struct BufCtx { char* buf; size_t size; size_t pos; };
void put_buf(void* ctx, char c) {
    auto* b = (BufCtx*)ctx;
    if (b->pos + 1 < b->size) b->buf[b->pos] = c;
    b->pos++;
}

} // namespace

void kvprintf(const char* fmt, va_list ap) {
    IrqGuard g;                       // whole line stays together across threads
    Sink s{put_kernel, nullptr};
    format(s, fmt, ap);
}

void kprintf(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt); kvprintf(fmt, ap); va_end(ap);
}

int kvsnprintf(char* buf, size_t size, const char* fmt, va_list ap) {
    BufCtx ctx{buf, size, 0};
    Sink s{put_buf, &ctx};
    format(s, fmt, ap);
    if (size) buf[ctx.pos < size ? ctx.pos : size - 1] = 0;
    return (int)ctx.pos;
}

int ksnprintf(char* buf, size_t size, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int n = kvsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

void kset_color(unsigned fg) { console::set_fg(fg); }
void kreset_color()          { console::set_fg(color::WHITE); }
