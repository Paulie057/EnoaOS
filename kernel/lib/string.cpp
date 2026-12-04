// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "string.h"

extern "C" {

void* memset(void* d, int c, size_t n) {
    void* p = d;
    asm volatile("rep stosb" : "+D"(p), "+c"(n) : "a"(c) : "memory");
    return d;
}

void* memcpy(void* d, const void* s, size_t n) {
    asm volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) :: "memory");
    return d;
}

void* memmove(void* d, const void* s, size_t n) {
    auto a = (uint8_t*)d; auto b = (const uint8_t*)s;
    if (a < b) { while (n--) *a++ = *b++; }
    else       { a += n; b += n; while (n--) *--a = *--b; }
    return d;
}

int memcmp(const void* x, const void* y, size_t n) {
    auto a = (const uint8_t*)x, b = (const uint8_t*)y;
    for (; n; n--, a++, b++) if (*a != *b) return *a - *b;
    return 0;
}

size_t strlen(const char* s) { size_t n = 0; while (s[n]) n++; return n; }

int strcmp(const char* a, const char* b) {
    while (*a && *a == *b) { a++; b++; }
    return (uint8_t)*a - (uint8_t)*b;
}

int strncmp(const char* a, const char* b, size_t n) {
    for (; n; n--, a++, b++) { if (*a != *b || !*a) return (uint8_t)*a - (uint8_t)*b; }
    return 0;
}

}
