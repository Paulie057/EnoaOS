// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Terminal output API (console::write, clear, cursor).
#include "../internal.h"

namespace console {
using namespace desk;

void clear() {
    if (!ready) return;
    text_decoder.reset();
    for (uint32_t r = 0; r < MAX_ROWS; r++)
        for (uint32_t c = 0; c < MAX_COLS; c++) grid[r][c] = Cell{' ', fg};
    cx = 0; cy = 1; wrap_pending = false;
    repaint();
}
void set_fg(uint32_t rgb) { fg = rgb; }
void draw_cursor(bool on) {
    if (!ready) return;
    if (!terminal_visible()) return;
    hide_pointer();
    if (on && !cursor_hidden) fill_rect(view_x + cx * CW, view_y + cy * CH + CH - 3, CW, 2, fg);
    else draw_cell(cx, cy);
    draw_pointer();
}
void putc(char byte) {
    if (!ready) return;
    uint8_t b = (uint8_t)byte;
    // escape sequences first: ESC [ params final, ESC 7 / ESC 8
    if (esc == Esc::Esc) {
        if (b == '[') { esc = Esc::Csi; csi_len = 0; return; }
        if (b == '7') { saved_cx = cx; saved_cy = cy; }
        if (b == '8') { cx = saved_cx; cy = saved_cy; clamp_cursor(); }
        if (b == 'c') { ansi_fg_set = ansi_bold = ansi_reverse = false; ansi_bg = DEFAULT_BG; }
        esc = Esc::None; return;
    }
    if (esc == Esc::Csi) {
        if (b >= 0x40 && b <= 0x7E) { esc = Esc::None; hide_pointer(); run_csi((char)b); draw_pointer(); return; }
        if (csi_len < sizeof(csi)) csi[csi_len++] = (char)b; else esc = Esc::None;
        return;
    }
    if (b == 0x1B) { esc = Esc::Esc; return; }
    uint32_t c;
    if (!text_decoder.feed(b, c)) return;
    hide_pointer();
    switch (c) {
    case '\n': newline(); draw_pointer(); return;
    case '\r': cx = 0; wrap_pending = false; draw_pointer(); return;
    case '\t': do putc(' '); while (cx % 4); return;
    case 7: draw_pointer(); return;                            // bell: ignored
    case '\b':
        if (wrap_pending) {                                    // at the right margin: erase the last cell in place
            wrap_pending = false;
            grid[cy][cx] = Cell{' ', cell_fg(), ansi_bg}; draw_cell(cx, cy);
            draw_pointer(); return;
        }
        if (cx == 0 && cy > 1) { cy--; cx = ncols; }
        if (cx > 0) { cx--; grid[cy][cx] = Cell{' ', cell_fg(), ansi_bg}; draw_cell(cx, cy); }
        draw_pointer(); return;
    }
    if (wrap_pending) newline();                               // deferred wrap, like a VT100
    uint32_t f = cell_fg(), bgc = ansi_bg;
    if (ansi_reverse) { uint32_t old = f; f = bgc == DEFAULT_BG ? (desktop ? TERM_BG : wall_top) : bgc; bgc = old; }
    grid[cy][cx] = Cell{c, f, bgc};
    draw_cell(cx, cy);
    if (cx + 1 >= ncols) wrap_pending = true; else cx++;
    draw_pointer();
}
void write(const char* s) { while (*s) putc(*s++); }
bool program_hid_cursor() { return cursor_hidden; }
void reset_attributes() {
    esc = Esc::None;
    ansi_fg_set = ansi_bold = ansi_reverse = cursor_hidden = false;
    ansi_bg = DEFAULT_BG;
}

} // namespace console
