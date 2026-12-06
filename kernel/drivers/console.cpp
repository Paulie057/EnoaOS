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
constexpr uint32_t MAX_COLS = 240, MAX_ROWS = 100;   // up to 1920x1600

struct Cell { char c; uint32_t fg; };
Cell grid[MAX_ROWS][MAX_COLS];

uint8_t*  fb;
uint32_t  fb_w, fb_h, fb_pitch;
bool      rgbx;
uint32_t  ncols, nrows;      // whole screen in cells
uint32_t  cx, cy = 1;        // cursor (row 0 = status bar)
uint32_t  fg = color::WHITE;
uint32_t  wall_top = color::BG, wall_bottom = color::BG;
bool      ready = false;

const char* wm[2];           // watermark lines
uint32_t  wm_x[2], wm_y[2];  // pixel positions
uint32_t  wm_row0;           // first text row touched by the watermark

inline uint32_t px(uint32_t rgb) {
    if (!rgbx) return rgb;
    return ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | ((rgb >> 16) & 0xFF);
}
inline uint32_t unpx(uint32_t v) { return px(v); }   // the swap is its own inverse

inline uint32_t mix(uint32_t a, uint32_t b, uint32_t t, uint32_t max) {   // a + (b-a)*t/max per channel
    uint32_t r = 0;
    for (int s = 0; s < 24; s += 8) {
        int ca = (a >> s) & 0xFF, cb = (b >> s) & 0xFF;
        r |= (uint32_t)(ca + (cb - ca) * (int)t / (int)max) << s;
    }
    return r;
}

inline uint32_t bg_at(uint32_t y) {
    if (wall_top == wall_bottom || fb_h < 2) return wall_top;
    return mix(wall_top, wall_bottom, y, fb_h - 1);
}

inline volatile uint32_t* line_ptr(uint32_t y) { return (volatile uint32_t*)(fb + y * fb_pitch); }

void render_cell(uint32_t col, uint32_t row) {
    const Cell& cell = grid[row][col];
    uint8_t ch = (uint8_t)cell.c < 128 ? (uint8_t)cell.c : '?';
    const uint8_t* g = FONT[ch];
    uint32_t pf = px(cell.fg);
    for (uint32_t y = 0; y < CH; y++) {
        uint32_t py = row * CH + y;
        uint32_t pb = px(bg_at(py));
        auto* line = line_ptr(py) + col * CW;
        uint8_t bits = g[y];
        for (uint32_t x = 0; x < CW; x++) line[x] = (bits & (0x80 >> x)) ? pf : pb;
    }
}

// Blends watermark pixels that fall inside the given pixel rectangle.
void blend_watermark(uint32_t rx, uint32_t ry, uint32_t rw, uint32_t rh) {
    static const uint32_t colors[2] = {0xC8CCD4, 0x8A8F98};
    static const uint32_t alpha[2]  = {150, 110};          // of 255
    for (int l = 0; l < 2; l++) {
        if (!wm[l]) continue;
        size_t len = strlen(wm[l]);
        for (size_t i = 0; i < len; i++) {
            uint32_t gx = wm_x[l] + (uint32_t)i * CW, gy = wm_y[l];
            if (gx + CW <= rx || gx >= rx + rw || gy + CH <= ry || gy >= ry + rh) continue;
            const uint8_t* g = FONT[(uint8_t)wm[l][i] & 127];
            for (uint32_t y = 0; y < CH; y++) {
                uint32_t py = gy + y;
                if (py < ry || py >= ry + rh || py >= fb_h) continue;
                auto* line = line_ptr(py);
                for (uint32_t x = 0; x < CW; x++) {
                    uint32_t pxx = gx + x;
                    if (!(g[y] & (0x80 >> x)) || pxx < rx || pxx >= rx + rw || pxx >= fb_w) continue;
                    uint32_t under = unpx(line[pxx]);
                    line[pxx] = px(mix(under, colors[l], alpha[l], 255));
                }
            }
        }
    }
}

void draw_cell(uint32_t col, uint32_t row) {
    render_cell(col, row);
    if (row >= wm_row0) blend_watermark(col * CW, row * CH, CW, CH);
}

void redraw_rows(uint32_t from, uint32_t to) {   // [from, to)
    for (uint32_t r = from; r < to; r++)
        for (uint32_t c = 0; c < ncols; c++) render_cell(c, r);
    blend_watermark(0, from * CH, fb_w, (to - from) * CH);
}

void scroll() {
    // pixels: move rows 2..n-1 up to 1..n-2 (status bar stays)
    uint8_t* dst = fb + 1 * CH * fb_pitch;
    uint8_t* src = fb + 2 * CH * fb_pitch;
    size_t qwords = (size_t)(nrows - 2) * CH * fb_pitch / 8;
    asm volatile("rep movsq" : "+D"(dst), "+S"(src), "+c"(qwords) :: "memory");
    memmove(&grid[1][0], &grid[2][0], sizeof(Cell) * MAX_COLS * (nrows - 2));
    for (uint32_t c = 0; c < ncols; c++) grid[nrows - 1][c] = Cell{' ', fg};
    // with a gradient every row changed its background; otherwise only the
    // watermark area (moved up by one row) and the new last row need work
    if (wall_top != wall_bottom) redraw_rows(1, nrows);
    else redraw_rows(wm[0] || wm[1] ? (wm_row0 > 1 ? wm_row0 - 1 : 1) : nrows - 1, nrows);
}

void newline() {
    cx = 0;
    if (++cy >= nrows) { scroll(); cy = nrows - 1; }
}

void layout_watermark() {
    wm_row0 = nrows;
    uint32_t y = fb_h - 24 - 2 * CH - 4;
    for (int l = 0; l < 2; l++) {
        if (!wm[l]) continue;
        uint32_t w = (uint32_t)strlen(wm[l]) * CW;
        wm_x[l] = fb_w > w + 24 ? fb_w - w - 24 : 0;
        wm_y[l] = y + l * (CH + 4);
        uint32_t row = wm_y[l] / CH;
        if (row < wm_row0) wm_row0 = row;
    }
}

} // namespace

namespace console {

void init(const enoa::Framebuffer& f) {
    fb = (uint8_t*)f.virt; fb_w = f.width; fb_h = f.height; fb_pitch = f.pitch;
    rgbx = f.format == enoa::FB_RGBX;
    ncols = fb_w / CW; nrows = fb_h / CH;
    if (ncols > MAX_COLS) ncols = MAX_COLS;
    if (nrows > MAX_ROWS) nrows = MAX_ROWS;
    wm_row0 = nrows;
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
        auto* line = line_ptr(yy);
        for (uint32_t xx = x; xx < x + w && xx < fb_w; xx++) line[xx] = p;
    }
}

void clear() {
    if (!ready) return;
    for (uint32_t r = 1; r < nrows; r++)
        for (uint32_t c = 0; c < ncols; c++) grid[r][c] = Cell{' ', fg};
    for (uint32_t y = CH; y < fb_h; y++) {
        uint32_t p = px(bg_at(y));
        auto* line = line_ptr(y);
        for (uint32_t x = 0; x < fb_w; x++) line[x] = p;
    }
    blend_watermark(0, 0, fb_w, fb_h);
    cx = 0; cy = 1;
}

void repaint() {
    if (!ready) return;
    for (uint32_t y = nrows * CH; y < fb_h; y++) {          // bottom strip below the last row
        uint32_t p = px(bg_at(y));
        auto* line = line_ptr(y);
        for (uint32_t x = 0; x < fb_w; x++) line[x] = p;
    }
    for (uint32_t r = 1; r < nrows; r++) {
        for (uint32_t c = 0; c < ncols; c++) render_cell(c, r);
        for (uint32_t y = r * CH; y < (r + 1) * CH; y++) {    // right strip beyond the last column
            uint32_t p = px(bg_at(y));
            auto* line = line_ptr(y);
            for (uint32_t x = ncols * CW; x < fb_w; x++) line[x] = p;
        }
    }
    blend_watermark(0, 0, fb_w, fb_h);
}

void set_wallpaper(uint32_t top, uint32_t bottom) {
    wall_top = top; wall_bottom = bottom;
    repaint();
}

void set_watermark(const char* l1, const char* l2) {
    wm[0] = l1; wm[1] = l2;
    uint32_t old = wm_row0;
    layout_watermark();
    if (!ready) return;
    uint32_t from = old < wm_row0 ? old : wm_row0;
    if (from < 1) from = 1;
    redraw_rows(from, nrows);
}

void set_fg(uint32_t rgb) { fg = rgb; }

void set_status(const char* left, const char* right) {
    if (!ready) return;
    constexpr uint32_t SB_BG = 0x2A2F3A, SB_FG = 0xFFD866;
    fill_rect(0, 0, fb_w, CH, SB_BG);
    auto glyph = [](uint32_t col, char c, uint32_t f, uint32_t b) {
        const uint8_t* g = FONT[(uint8_t)c & 127];
        for (uint32_t y = 0; y < CH; y++) {
            auto* line = line_ptr(y) + col * CW;
            for (uint32_t x = 0; x < CW; x++) line[x] = px((g[y] & (0x80 >> x)) ? f : b);
        }
    };
    uint32_t c = 1;
    for (const char* s = left; *s && c < ncols; s++) glyph(c++, *s, SB_FG, SB_BG);
    uint32_t rl = (uint32_t)strlen(right);
    c = ncols > rl + 1 ? ncols - rl - 1 : 0;
    for (const char* s = right; *s && c < ncols; s++) glyph(c++, *s, 0xC8CCD4, SB_BG);
}

void draw_cursor(bool on) {
    if (!ready) return;
    if (on) fill_rect(cx * CW, cy * CH + CH - 3, CW, 2, fg);
    else draw_cell(cx, cy);
}

void putc(char c) {
    if (!ready) return;
    switch (c) {
    case '\n': newline(); return;
    case '\r': cx = 0; return;
    case '\t': do putc(' '); while (cx % 4); return;
    case '\b':
        if (cx > 0) { cx--; grid[cy][cx] = Cell{' ', fg}; draw_cell(cx, cy); }
        return;
    }
    grid[cy][cx] = Cell{c, fg};
    draw_cell(cx, cy);
    if (++cx >= ncols) newline();
}

void write(const char* s) { while (*s) putc(*s++); }

}
