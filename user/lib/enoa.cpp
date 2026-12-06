// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "enoa.h"

extern "C" {
void* memset(void* d, int c, size_t n) { auto p = (uint8_t*)d; while (n--) *p++ = (uint8_t)c; return d; }
void* memcpy(void* d, const void* s, size_t n) { auto a = (uint8_t*)d; auto b = (const uint8_t*)s; while (n--) *a++ = *b++; return d; }
}

extern "C" const char* __enoa_args;

namespace enoa {

const char* args() { return __enoa_args ? __enoa_args : ""; }

size_t strlen(const char* s) { size_t n = 0; while (s[n]) n++; return n; }

void print(const char* s) { write(s, strlen(s)); }

namespace {
struct Buf { char data[256]; int n; void put(char c) { if (n < 255) data[n++] = c; } };

void num(Buf& b, uint64_t v, int base, bool neg, int width, char pad) {
    char t[24]; int n = 0;
    do { t[n++] = "0123456789abcdef"[v % base]; v /= base; } while (v);
    if (neg) t[n++] = '-';
    while (n < width--) b.put(pad);
    while (n) b.put(t[--n]);
}
}

int printf(const char* f, ...) {
    Buf b{{}, 0};
    va_list ap; va_start(ap, f);
    for (; *f; f++) {
        if (*f != '%') { b.put(*f); continue; }
        f++;
        char pad = ' '; int width = 0; bool left = false;
        if (*f == '-') { left = true; f++; }
        if (*f == '0') { pad = '0'; f++; }
        while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        bool lng = false;
        while (*f == 'l') { lng = true; f++; }
        switch (*f) {
        case 'd': { long v = lng ? va_arg(ap, long) : va_arg(ap, int); num(b, v < 0 ? -v : v, 10, v < 0, width, pad); break; }
        case 'u': num(b, lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned), 10, false, width, pad); break;
        case 'x': num(b, lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned), 16, false, width, pad); break;
        case 's': {
            const char* s = va_arg(ap, const char*);
            if (!s) s = "(null)";
            int len = (int)strlen(s);
            if (!left) for (int k = len; k < width; k++) b.put(' ');
            while (*s) b.put(*s++);
            if (left) for (int k = len; k < width; k++) b.put(' ');
            break;
        }
        case 'c': b.put((char)va_arg(ap, int)); break;
        case 'f': {
            double v = va_arg(ap, double);
            if (v < 0) { b.put('-'); v = -v; }
            uint64_t ip = (uint64_t)v;
            num(b, ip, 10, false, 0, ' ');
            b.put('.');
            double frac = v - (double)ip;
            for (int k = 0; k < (width ? width : 4); k++) { frac *= 10; int dgt = (int)frac; b.put((char)('0' + dgt)); frac -= dgt; }
            break;
        }
        default:  b.put(*f);
        }
    }
    va_end(ap);
    write(b.data, b.n);
    return b.n;
}

int read_line(char* buf, int max) {
    int n = 0;
    for (;;) {
        int c = read_char();
        if (c < 0) return -1;
        if (c == '\n') { write("\n", 1); buf[n] = 0; return n; }
        if (c == '\b') { if (n) { n--; write("\b", 1); } continue; }
        if (c >= 32 && c < 127 && n < max - 1) { buf[n++] = (char)c; char ch = (char)c; write(&ch, 1); }
    }
}

}
