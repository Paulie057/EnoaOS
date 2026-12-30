// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// ANSI/VT100 escape sequences for the terminal.
#include "../internal.h"

namespace desk {

// xterm-like palette tuned for the dark terminal background
const uint32_t PALETTE[16] = {
    0x1F2329, 0xE06C75, 0x98C379, 0xE5C07B, 0x61AFEF, 0xC678DD, 0x56B6C2, 0xDCDFE4,
    0x5C6370, 0xFF7B86, 0xB5E890, 0xFFD787, 0x82C8FF, 0xE09CFF, 0x7FDDEA, 0xFFFFFF,
};
uint32_t color256(unsigned n) {
    if (n < 16) return PALETTE[n];
    if (n < 232) {                                     // 6x6x6 cube
        n -= 16;
        static const uint8_t level[6] = {0, 95, 135, 175, 215, 255};
        return (uint32_t)level[n / 36] << 16 | (uint32_t)level[(n / 6) % 6] << 8 | level[n % 6];
    }
    uint32_t g = 8 + (n - 232) * 10;                   // gray ramp
    return g << 16 | g << 8 | g;
}
uint32_t cell_fg() {
    uint32_t c = ansi_fg_set ? ansi_fg : fg;
    if (ansi_bold && ansi_fg_set) for (int i = 0; i < 8; i++) if (c == PALETTE[i]) return PALETTE[i + 8];
    return c;
}
Cell blank() { return Cell{' ', cell_fg(), ansi_bg}; }
uint32_t top_row() { return 1; }
                       // row 0 is the status bar
void clamp_cursor() {
    if (cx >= ncols) cx = ncols ? ncols - 1 : 0;
    if (cy < top_row()) cy = top_row();
    if (cy >= nrows) cy = nrows - 1;
    wrap_pending = false;
}
void erase(uint32_t row, uint32_t from, uint32_t to) {     // columns [from, to)
    for (uint32_t c = from; c < to && c < ncols; c++) { grid[row][c] = blank(); draw_cell(c, row); }
}
void sgr(const int* p, unsigned n) {
    if (!n) { p = nullptr; }
    for (unsigned i = 0; i < (n ? n : 1); i++) {
        int v = n ? p[i] : 0;
        if (v == 0) { ansi_fg_set = false; ansi_bold = false; ansi_reverse = false; ansi_bg = DEFAULT_BG; }
        else if (v == 1) ansi_bold = true;
        else if (v == 22) ansi_bold = false;
        else if (v == 7) ansi_reverse = true;
        else if (v == 27) ansi_reverse = false;
        else if (v >= 30 && v <= 37) { ansi_fg_set = true; ansi_fg = PALETTE[v - 30]; }
        else if (v >= 90 && v <= 97) { ansi_fg_set = true; ansi_fg = PALETTE[v - 90 + 8]; }
        else if (v == 39) ansi_fg_set = false;
        else if (v >= 40 && v <= 47) ansi_bg = PALETTE[v - 40];
        else if (v >= 100 && v <= 107) ansi_bg = PALETTE[v - 100 + 8];
        else if (v == 49) ansi_bg = DEFAULT_BG;
        else if ((v == 38 || v == 48) && i + 1 < n) {
            uint32_t col;
            if (p[i + 1] == 5 && i + 2 < n) { col = color256((unsigned)p[i + 2] & 255); i += 2; }
            else if (p[i + 1] == 2 && i + 4 < n) { col = (uint32_t)(p[i + 2] & 255) << 16 | (uint32_t)(p[i + 3] & 255) << 8 | (uint32_t)(p[i + 4] & 255); i += 4; }
            else break;
            if (v == 38) { ansi_fg_set = true; ansi_fg = col; } else ansi_bg = col;
        }
    }
}
void run_csi(char final) {
    int p[16]; unsigned n = 0; bool priv = false; int cur = -1;
    for (unsigned i = 0; i < csi_len; i++) {
        char ch = csi[i];
        if (ch == '?') priv = true;
        else if (ch >= '0' && ch <= '9') cur = (cur < 0 ? 0 : cur) * 10 + (ch - '0');
        else if (ch == ';') { if (n < 16) p[n++] = cur < 0 ? 0 : cur; cur = -1; }
    }
    if (cur >= 0 || n) { if (n < 16) p[n++] = cur < 0 ? 0 : cur; }
    auto arg = [&](unsigned i, int def) { return i < n && p[i] > 0 ? p[i] : def; };
    switch (final) {
    case 'A': cy = cy > (uint32_t)arg(0, 1) ? cy - arg(0, 1) : 0; clamp_cursor(); break;
    case 'B': cy += arg(0, 1); clamp_cursor(); break;
    case 'C': cx += arg(0, 1); clamp_cursor(); break;
    case 'D': cx = cx > (uint32_t)arg(0, 1) ? cx - arg(0, 1) : 0; clamp_cursor(); break;
    case 'G': cx = arg(0, 1) - 1; clamp_cursor(); break;
    case 'd': cy = arg(0, 1); clamp_cursor(); break;
    case 'H': case 'f': cy = arg(0, 1); cx = arg(1, 1) - 1; clamp_cursor(); break;
    case 'J': {
        int mode = n ? p[0] : 0;
        if (mode == 0) { erase(cy, cx, ncols); for (uint32_t r = cy + 1; r < nrows; r++) erase(r, 0, ncols); }
        else if (mode == 1) { for (uint32_t r = top_row(); r < cy; r++) erase(r, 0, ncols); erase(cy, 0, cx + 1); }
        else for (uint32_t r = top_row(); r < nrows; r++) erase(r, 0, ncols);
        break;
    }
    case 'K': {
        int mode = n ? p[0] : 0;
        if (mode == 0) erase(cy, cx, ncols); else if (mode == 1) erase(cy, 0, cx + 1); else erase(cy, 0, ncols);
        break;
    }
    case 'm': sgr(p, n); break;
    case 's': saved_cx = cx; saved_cy = cy; break;
    case 'u': cx = saved_cx; cy = saved_cy; clamp_cursor(); break;
    case 'h': case 'l': if (priv && n && p[0] == 25) cursor_hidden = final == 'l'; break;
    default: break;
    }
}

} // namespace desk
