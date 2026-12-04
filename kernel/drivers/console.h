// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "../../common/bootinfo.h"

// Text console drawn on the linear framebuffer with an 8x16 bitmap font.
// Row 0 is a status bar; rows 1..N scroll.
namespace console {
void init(const enoa::Framebuffer& fb);
void putc(char c);
void write(const char* s);
void clear();
void set_fg(uint32_t rgb);
void set_status(const char* left, const char* right);
void draw_cursor(bool on);
uint32_t cols();
uint32_t rows();

// raw pixel access (for the boot logo / future GUI)
void fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t rgb);
uint32_t width();
uint32_t height();
}
