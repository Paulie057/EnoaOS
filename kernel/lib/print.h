// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdarg.h>
#include <stddef.h>

// Formatted output to the framebuffer console and COM1.
// Supports: %c %s %d %i %u %x %X %p %%, length l/ll/z, width, '0' pad, '-' left-align.
void kprintf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void kvprintf(const char* fmt, va_list ap);
int  kvsnprintf(char* buf, size_t size, const char* fmt, va_list ap);
int  ksnprintf(char* buf, size_t size, const char* fmt, ...) __attribute__((format(printf, 3, 4)));

// Console colours (0xRRGGBB)
namespace color {
constexpr unsigned WHITE  = 0xE6E6E6, GREY = 0x8A8F98, RED = 0xFF5C57, GREEN = 0x5AF78E,
                   YELLOW = 0xF3F99D, BLUE = 0x57C7FF, MAGENTA = 0xFF6AC1, CYAN = 0x9AEDFE,
                   ORANGE = 0xFFB86C, BG = 0x10131A;
}
void kset_color(unsigned fg);
void kreset_color();
