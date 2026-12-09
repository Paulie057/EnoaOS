// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "enoa.h"
#include "../../common/utf8.h"

extern "C" {
void* memset(void* d, int c, size_t n) { void* r = d; asm volatile("rep stosb" : "+D"(d), "+c"(n) : "a"(c) : "memory"); return r; }
void* memcpy(void* d, const void* s, size_t n) { void* r = d; asm volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) :: "memory"); return r; }
}

extern "C" const char* __enoa_args;

namespace enoa {

const char* args() { return __enoa_args ? __enoa_args : ""; }

size_t strlen(const char* s) { size_t n = 0; while (s[n]) n++; return n; }
int strcmp(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
int strncmp(const char* a, const char* b, size_t n) {
    for (; n; n--, a++, b++) { if (*a != *b) return (unsigned char)*a - (unsigned char)*b; if (!*a) return 0; }
    return 0;
}

long write_all(int fd, const void* buf, size_t n) {
    size_t done = 0;
    while (done < n) {
        long r = write(fd, (const char*)buf + done, n - done);
        if (r <= 0) return r < 0 ? r : sys::E_IO;
        done += (size_t)r;
    }
    return (long)done;
}

const char* error_text(long e) {
    switch (e) {
    case sys::E_NOENT: return "soubor neexistuje";
    case sys::E_PERM: return "operace neni povolena";
    case sys::E_ACCES: return "chranena systemova data (nelze menit z programu)";
    case sys::E_INTR: return "preruseno";
    case sys::E_IO: return "chyba vstupu/vystupu";
    case sys::E_NOMEM: return "nedostatek pameti";
    case sys::E_FAULT: return "neplatna adresa v pameti";
    case sys::E_INVAL: return "neplatny argument";
    case sys::E_MFILE: return "prilis mnoho otevrenych spojeni nebo souboru";
    case sys::E_NOSPC: return "na disku neni misto";
    case sys::E_NETDOWN: return "sit neni pripojena";
    case sys::E_CONNRESET: return "spojeni bylo preruseno";
    case sys::E_TIMEDOUT: return "vyprsel casovy limit";
    case sys::E_CONNREFUSED: return "server odmitl spojeni";
    case sys::E_NOHOST: return "adresa serveru nebyla nalezena";
    case sys::E_TLS: return "zabezpecene spojeni selhalo (certifikat nebo TLS)";
    default: return "neznama chyba";
    }
}

void print(const char* s) { write(s, strlen(s)); }

}   // namespace enoa
extern "C" int __enoa_vdprintf(int fd, const char* fmt, va_list ap);   // format.cpp
namespace enoa {

int printf(const char* f, ...) {
    va_list ap; va_start(ap, f);
    int n = __enoa_vdprintf(1, f, ap);
    va_end(ap);
    return n;
}

int read_line(char* buf, int max) {
    int n = 0;
    utf8::Decoder decoder;
    for (;;) {
        int c = read_char();
        if (c < 0) return -1;
        if (c >= 0x80) {
            uint32_t codepoint;
            if (decoder.feed((uint8_t)c, codepoint)) {
                char encoded[4]; unsigned bytes = utf8::encode(codepoint, encoded);
                if (n + (int)bytes < max) {
                    for (unsigned i = 0; i < bytes; i++) buf[n++] = encoded[i];
                    write(encoded, bytes);
                }
            }
            continue;
        }
        decoder.reset();
        if (c == '\n') { write("\n", 1); buf[n] = 0; return n; }
        if (c == '\b') { if (n) { n = (int)utf8::previous_start(buf, n); write("\b", 1); } continue; }
        if (c >= 32 && c < 127 && n < max - 1) { buf[n++] = (char)c; char ch = (char)c; write(&ch, 1); }
    }
}

}
