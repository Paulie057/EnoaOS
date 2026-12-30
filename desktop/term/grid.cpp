// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Terminal text grid: cells, scrolling, watermark, terminal window, console status bar.
#include "../internal.h"

namespace desk {

void render_cell(uint32_t col, uint32_t row) {
    if (desktop && !composing_terminal && (!visible || active_overlay != console::Overlay::None)) return;
    const Cell& cell = grid[row][col];
    const uint8_t* g = FONT[utf8::glyph(cell.c)];
    uint32_t pf = px(cell.fg);
    for (uint32_t y = 0; y < CH; y++) {
        uint32_t py = view_y + row * CH + y;
        if (py >= fb_h || view_x + col * CW >= fb_w) break;
        uint32_t pb = px(cell.bg != DEFAULT_BG ? cell.bg : desktop ? TERM_BG : bg_at(py));
        auto* line = line_ptr(py) + view_x + col * CW;
        uint8_t bits = g[y];
        for (uint32_t x = 0; x < CW && view_x + col * CW + x < fb_w; x++) line[x] = (bits & (0x80 >> x)) ? pf : pb;
    }
}
// Blends watermark pixels that fall inside the given pixel rectangle.
void blend_watermark(uint32_t rx, uint32_t ry, uint32_t rw, uint32_t rh) {
    static const uint32_t colors[2] = {0xC8CCD4, 0x8A8F98};
    static const uint32_t alpha[2]  = {150, 110};          // of 255
    for (int l = 0; l < 2; l++) {
        if (!watermark_lines[l]) continue;
        utf8::Decoder decoder;
        unsigned i = 0;
        for (const char* c = watermark_lines[l]; *c; ++c) {
            uint32_t cp;
            if (!decoder.feed((uint8_t)*c, cp)) continue;
            uint32_t gx = wm_x[l] + i++ * CW, gy = wm_y[l];
            if (gx + CW <= rx || gx >= rx + rw || gy + CH <= ry || gy >= ry + rh) continue;
            const uint8_t* g = FONT[utf8::glyph(cp)];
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
    if (!desktop && row >= wm_row0) blend_watermark(col * CW, row * CH, CW, CH);
}
void redraw_rows(uint32_t from, uint32_t to) {   // [from, to)
    for (uint32_t r = from; r < to; r++)
        for (uint32_t c = 0; c < ncols; c++) render_cell(c, r);
    if (!desktop) blend_watermark(0, from * CH, fb_w, (to - from) * CH);
}
void scroll() {
    if (nrows < 2) return;
    memmove(&grid[1][0], &grid[2][0], sizeof(Cell) * MAX_COLS * (nrows - 2));
    for (uint32_t c = 0; c < ncols; c++) grid[nrows - 1][c] = Cell{' ', fg, ansi_bg};
    // Redraw only the terminal viewport: never move desktop or panel pixels.
    redraw_rows(1, nrows);
}
void newline() {
    cx = 0;
    wrap_pending = false;
    if (++cy >= nrows) { scroll(); cy = nrows - 1; }
}
void paint_status() {
    if (!ready) return;
    if (desktop) return;   // Windows-style shell: everything lives in the taskbar
    console::fill_rect(0, 0, fb_w, CH, 0x2A2F3A);
    text(CW, 0, status_left, 0xFFD866, 0x2A2F3A);
    uint32_t len = (uint32_t)strlen(status_right);
    text(fb_w > len * CW + CW ? fb_w - len * CW - CW : 0, 0,
         status_right, 0xC8CCD4, 0x2A2F3A);
}
void paint_terminal() {
    if (!visible) return;
    shadow(win_x, win_y, win_w, win_h);
    round_rect(win_x, win_y, win_w, win_h, 10, 0x35475F);
    round_rect(win_x + 1, win_y + 1, win_w - 2, win_h - 2, 9, TERM_BG);
    unsigned title=windows.focused()==Window::Terminal?0x20324A:0x1B2939;
    console::fill_rect(win_x+1,win_y+1,win_w-2,TITLE_H-1,title);
    text(win_x+12,win_y+8,terminal_title,0xE6EDF7,title);
    title_controls(win_x,win_y,win_w,Window::Terminal);
    composing_terminal=true;
    redraw_rows(1, nrows);
    composing_terminal=false;
}

} // namespace desk
