// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "console.h"
#include "../lib/string.h"
#include "../lib/print.h"

namespace {

const uint8_t FONT[128][16] = {
#include "font8x16.inc"
};

constexpr uint32_t CW = 8, CH = 16;

uint8_t*  fb;
uint32_t  fb_w, fb_h, fb_pitch;
bool      rgbx;
uint32_t  ncols, nrows;      // whole screen in cells
uint32_t  cx, cy = 1;        // cursor (row 0 = status bar)
uint32_t  fg = color::WHITE, bg = color::BG;
bool      ready = false;

inline uint32_t px(uint32_t rgb) {
    if (!rgbx) return rgb;
    return ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | ((rgb >> 16) & 0xFF);
}

void draw_glyph(uint32_t col, uint32_t row, char c, uint32_t f, uint32_t b) {
    uint8_t ch = (uint8_t)c < 128 ? (uint8_t)c : '?';
    const uint8_t* g = FONT[ch];
    uint32_t pf = px(f), pb = px(b);
    for (uint32_t y = 0; y < CH; y++) {
        auto* line = (volatile uint32_t*)(fb + (row * CH + y) * fb_pitch + col * CW * 4);
        uint8_t bits = g[y];
        for (uint32_t x = 0; x < CW; x++) line[x] = (bits & (0x80 >> x)) ? pf : pb;
    }
}

void scroll() {
    // move text rows 2..n-1 up to 1..n-2, keep status bar (row 0)
    uint8_t* dst = fb + 1 * CH * fb_pitch;
    uint8_t* src = fb + 2 * CH * fb_pitch;
    size_t qwords = (size_t)(nrows - 2) * CH * fb_pitch / 8;
    asm volatile("rep movsq" : "+D"(dst), "+S"(src), "+c"(qwords) :: "memory");
    console::fill_rect(0, (nrows - 1) * CH, fb_w, CH, bg);
}

void newline() {
    cx = 0;
    if (++cy >= nrows) { scroll(); cy = nrows - 1; }
}

} // namespace

namespace console {

void init(const enoa::Framebuffer& f) {
    fb = (uint8_t*)f.virt; fb_w = f.width; fb_h = f.height; fb_pitch = f.pitch;
    rgbx = f.format == enoa::FB_RGBX;
    ncols = fb_w / CW; nrows = fb_h / CH;
    ready = true;
    clear();
}

uint32_t cols()   { return ncols; }
uint32_t rows()   { return nrows; }
uint32_t width()  { return fb_w; }
uint32_t height() { return fb_h; }

void fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t rgb) {
    uint32_t p = px(rgb);
    for (uint32_t yy = y; yy < y + h && yy < fb_h; yy++) {
        auto* line = (volatile uint32_t*)(fb + yy * fb_pitch);
        for (uint32_t xx = x; xx < x + w && xx < fb_w; xx++) line[xx] = p;
    }
}

void clear() {
    if (!ready) return;
    fill_rect(0, CH, fb_w, fb_h - CH, bg);
    cx = 0; cy = 1;
}

void set_fg(uint32_t rgb) { fg = rgb; }

void set_status(const char* left, const char* right) {
    if (!ready) return;
    constexpr uint32_t SB_BG = 0x2A2F3A, SB_FG = 0xFFD866;
    fill_rect(0, 0, fb_w, CH, SB_BG);
    uint32_t c = 1;
    for (const char* s = left; *s && c < ncols; s++) draw_glyph(c++, 0, *s, SB_FG, SB_BG);
    uint32_t rl = strlen(right);
    c = ncols > rl + 1 ? ncols - rl - 1 : 0;
    for (const char* s = right; *s && c < ncols; s++) draw_glyph(c++, 0, *s, 0xC8CCD4, SB_BG);
}

void draw_cursor(bool on) {
    if (!ready) return;
    fill_rect(cx * CW, cy * CH + CH - 3, CW, 2, on ? fg : bg);
}

void putc(char c) {
    if (!ready) return;
    switch (c) {
    case '\n': newline(); return;
    case '\r': cx = 0; return;
    case '\t': do putc(' '); while (cx % 4); return;
    case '\b':
        if (cx > 0) { cx--; draw_glyph(cx, cy, ' ', fg, bg); }
        return;
    }
    draw_glyph(cx, cy, c, fg, bg);
    if (++cx >= ncols) newline();
}

void write(const char* s) { while (*s) putc(*s++); }

}
