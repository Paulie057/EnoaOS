// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "console.h"
#include "../lib/string.h"
#include "../lib/print.h"
#include "../../common/utf8.h"

namespace {

const uint8_t FONT[utf8::FONT_GLYPHS][16] = {
#include "font8x16.inc"
};

constexpr uint32_t CW = 8, CH = 16;
constexpr uint32_t MAX_COLS = 240, MAX_ROWS = 100;   // up to 1920x1600

struct Cell { uint32_t c; uint32_t fg; };
Cell grid[MAX_ROWS][MAX_COLS];

uint8_t*  fb;
uint32_t  fb_w, fb_h, fb_pitch;
bool      rgbx;
uint32_t  ncols, nrows;      // whole screen in cells
uint32_t  cx, cy = 1;        // cursor (row 0 = status bar)
uint32_t  fg = color::WHITE;
uint32_t  wall_top = color::BG, wall_bottom = color::BG;
bool      ready = false;
utf8::Decoder text_decoder;
bool      desktop = false, visible = true;
console::Overlay active_overlay = console::Overlay::None;
unsigned selection;
char settings_layout[32], settings_wallpaper[32], settings_edition[32];
char login_name[32], auth_message[128];
unsigned password_chars;
bool password_field;
uint32_t  view_x, view_y;   // terminal text origin; row 0 is reserved
uint32_t  win_x, win_y, win_w, win_h;
char status_left[240], status_right[240];
constexpr uint32_t PANEL_H = 40, TITLE_H = 32, TERM_BG = 0x101722;

void paint_desktop();
void paint_status();
void paint_terminal();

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
    if (desktop && (!visible || active_overlay != console::Overlay::None)) return;
    const Cell& cell = grid[row][col];
    const uint8_t* g = FONT[utf8::glyph(cell.c)];
    uint32_t pf = px(cell.fg);
    for (uint32_t y = 0; y < CH; y++) {
        uint32_t py = view_y + row * CH + y;
        if (py >= fb_h || view_x + col * CW >= fb_w) break;
        uint32_t pb = px(desktop ? TERM_BG : bg_at(py));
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
    for (uint32_t c = 0; c < ncols; c++) grid[nrows - 1][c] = Cell{' ', fg};
    // Redraw only the terminal viewport: never move desktop or panel pixels.
    redraw_rows(1, nrows);
}

void newline() {
    cx = 0;
    if (++cy >= nrows) { scroll(); cy = nrows - 1; }
}

void layout_watermark() {
    wm_row0 = nrows;
    uint32_t reserve = desktop ? PANEL_H + 16 : 24;
    uint32_t y = fb_h > reserve + 2 * CH + 4 ? fb_h - reserve - 2 * CH - 4 : 0;
    for (int l = 0; l < 2; l++) {
        if (!wm[l]) continue;
        uint32_t w = (uint32_t)strlen(wm[l]) * CW;
        wm_x[l] = fb_w > w + 24 ? fb_w - w - 24 : 0;
        wm_y[l] = y + l * (CH + 4);
        uint32_t row = wm_y[l] / CH;
        if (row < wm_row0) wm_row0 = row;
    }
}

// All desktop labels use the same built-in bitmap font as the terminal.
void text(uint32_t x, uint32_t y, const char* s, uint32_t color, uint32_t bg) {
    utf8::Decoder decoder;
    for (; *s && x + CW <= fb_w; s++) {
        uint32_t codepoint;
        if (!decoder.feed((uint8_t)*s, codepoint)) continue;
        const uint8_t* glyph = FONT[utf8::glyph(codepoint)];
        for (uint32_t dy = 0; dy < CH && y + dy < fb_h; dy++) {
            auto* line = line_ptr(y + dy) + x;
            for (uint32_t dx = 0; dx < CW; dx++)
                line[dx] = px(glyph[dy] & (0x80 >> dx) ? color : bg);
        }
        x += CW;
    }
}

void layout() {
    view_x = view_y = 0;
    uint32_t w = fb_w, h = fb_h;
    if (desktop) {
        uint32_t margin = fb_w >= 800 ? 64 : 16;
        win_x = margin; win_y = 64;
        win_w = ((fb_w - margin * 2 - 16) / CW) * CW + 16;
        win_h = ((fb_h - win_y - PANEL_H - 72 - TITLE_H - 16) / CH) * CH + TITLE_H + 16;
        view_x = win_x + 8;
        view_y = win_y + TITLE_H + 8 - CH; // text begins at row 1
        w = win_w - 16;
        h = win_h - TITLE_H - 16 + CH;
    }
    ncols = w / CW; nrows = h / CH;
    if (ncols > MAX_COLS) ncols = MAX_COLS;
    if (nrows > MAX_ROWS) nrows = MAX_ROWS;
    // Supported GOP modes always fit, but tiny framebuffers still need a grid.
    if (!ncols) ncols = 1;
    if (nrows < 2) nrows = 2;
    layout_watermark();
}

void paint_status() {
    if (!ready) return;
    if (desktop) {
        console::fill_rect(0, 0, fb_w, 32, 0x0B1019);
        text(16, 8, status_left, 0xE6EDF7, 0x0B1019);
        uint32_t len = (uint32_t)strlen(status_right);
        uint32_t x = fb_w > len * CW + 16 ? fb_w - len * CW - 16 : 0;
        // On narrow displays prefer the system title to overlapping labels.
        if (x >= strlen(status_left) * CW + 32)
            text(x, 8, status_right, 0x8FA6C4, 0x0B1019);
        return;
    }
    console::fill_rect(0, 0, fb_w, CH, 0x2A2F3A);
    text(CW, 0, status_left, 0xFFD866, 0x2A2F3A);
    uint32_t len = (uint32_t)strlen(status_right);
    text(fb_w > len * CW + CW ? fb_w - len * CW - CW : 0, 0,
         status_right, 0xC8CCD4, 0x2A2F3A);
}

void paint_terminal() {
    if (!visible) return;
    console::fill_rect(win_x + 6, win_y + 6, win_w, win_h, 0x070A10);
    console::fill_rect(win_x, win_y, win_w, win_h, 0x35475F);
    console::fill_rect(win_x + 1, win_y + 1, win_w - 2, win_h - 2, TERM_BG);
    console::fill_rect(win_x + 1, win_y + 1, win_w - 2, TITLE_H - 1, 0x20324A);
    text(win_x + 12, win_y + 8, "Enoa Terminal", 0xE6EDF7, 0x20324A);
    if (win_w >= 560)
        text(win_x + win_w - 232, win_y + 8, "Ctrl+D: plocha", 0x9EB3CF, 0x20324A);
    redraw_rows(1, nrows);
}

void menu_item(uint32_t x, uint32_t y, uint32_t width, const char* label, unsigned index) {
    uint32_t bg = selection == index ? 0x294D70 : TERM_BG;
    console::fill_rect(x, y, width, 28, bg);
    text(x + 12, y + 6, label, selection == index ? 0xFFFFFF : 0xB8C9DE, bg);
}

void paint_start() {
    uint32_t x = 12, w = fb_w > 440 ? 384 : fb_w - 24;
    uint32_t y = fb_h - PANEL_H - 204;
    console::fill_rect(x + 4, y + 4, w, 196, 0x070A10);
    console::fill_rect(x, y, w, 196, 0x20324A);
    text(x + 16, y + 12, "EnoaOS | Start", 0xFFFFFF, 0x20324A);
    console::fill_rect(x + 1, y + 40, w - 2, 155, TERM_BG);
    const char* items[] = {"Enoa Terminal", "Nastaveni", "Odhlasit uzivatele", "Vypnout pocitac"};
    for (unsigned i = 0; i < 4; i++) menu_item(x + 8, y + 46 + i * 30, w - 16, items[i], i);
    text(x + 12, y + 174, "Sipky / Enter | Esc zavrit", 0x8FA6C4, TERM_BG);
}

void paint_settings() {
    uint32_t w = fb_w >= 800 ? 640 : fb_w - 32;
    uint32_t h = fb_h >= 320 ? 232 : 224;
    uint32_t x = (fb_w - w) / 2, y = fb_h >= 320 ? 44 : 36;
    console::fill_rect(x + 5, y + 5, w, h, 0x070A10);
    console::fill_rect(x, y, w, h, 0x20324A);
    text(x + 16, y + 8, "Nastaveni EnoaOS", 0xFFFFFF, 0x20324A);
    console::fill_rect(x + 1, y + TITLE_H, w - 2, h - TITLE_H - 1, TERM_BG);
    text(x + 16, y + 44, "System: EnoaOS | Edice:", 0x8FA6C4, TERM_BG);
    text(x + 200, y + 44, settings_edition, 0xE6EDF7, TERM_BG);
    menu_item(x + 12, y + 72, w - 24, "Klavesnice: prepnout CZ / US", 0);
    text(x + 28, y + 108, settings_layout, 0x7CCBFF, TERM_BG);
    menu_item(x + 12, y + 136, w - 24, "Vzhled: dalsi tapeta", 1);
    text(x + 28, y + 172, settings_wallpaper, 0x7CCBFF, TERM_BG);
    text(x + 16, y + 204, "Sipky / Enter | Esc zpet", 0x8FA6C4, TERM_BG);
}

void paint_auth() {
    uint32_t center = fb_w / 2;
    uint32_t y = fb_h >= 600 ? fb_h / 2 - 128 : 40;
    auto centered = [&](uint32_t yy, const char* label, uint32_t color) {
        uint32_t len = (uint32_t)strlen(label) * CW;
        text(center > len / 2 ? center - len / 2 : 0, yy, label, color, bg_at(yy));
    };
    if (active_overlay == console::Overlay::Update) {
        centered(y + 64, "EnoaOS", 0xFFFFFF);
        centered(y + 108, auth_message, 0xB8C9DE);
        console::fill_rect(center - 100, y + 150, 200, 3, 0x20324A);
        console::fill_rect(center - 100, y + 150, 64, 3, 0x7CCBFF);
        centered(y + 188, "Nevypinejte pocitac.", 0x8FA6C4);
        return;
    }
    // Circular user avatar, drawn without any external UI toolkit.
    for (int dy = -36; dy <= 36; dy++)
        for (int dx = -36; dx <= 36; dx++)
            if (dx * dx + dy * dy <= 36 * 36)
                console::fill_rect(center + dx, y + 36 + dy, 1, 1, 0x294D70);
    text(center - 8, y + 28, ">_", 0xFFFFFF, 0x294D70);
    centered(y + 92, login_name[0] ? login_name : "Prihlaseni do EnoaOS", 0xFFFFFF);
    uint32_t x = center - 144;
    console::fill_rect(x, y + 128, 288, 36, 0x20324A);
    console::fill_rect(x, y + 162, 288, 2, 0x7CCBFF);
    if (password_field) {
        char mask[30]; unsigned n = password_chars < 28 ? password_chars : 28;
        for (unsigned i = 0; i < n; i++) mask[i] = '*'; mask[n] = 0;
        text(x + 12, y + 138, n ? mask : "Heslo", n ? 0xFFFFFF : 0x8FA6C4, 0x20324A);
    } else text(x + 12, y + 138, login_name[0] ? login_name : "Uzivatelske jmeno", 0xFFFFFF, 0x20324A);
    centered(y + 184, auth_message, 0xB8C9DE);
    centered(y + 220, "Enter: pokracovat | Ctrl+Alt+C CZ / Ctrl+Alt+U US", 0x8FA6C4);
}

void paint_desktop() {
    for (uint32_t y = 0; y < fb_h; y++) {
        uint32_t p = px(bg_at(y));
        auto* line = line_ptr(y);
        for (uint32_t x = 0; x < fb_w; x++) line[x] = p;
    }
    if (active_overlay == console::Overlay::Login || active_overlay == console::Overlay::Update) {
        paint_auth();
        return;
    }
    // The launcher remains visible with the terminal minimized.
    console::fill_rect(32, 64, 48, 40, 0x20324A);
    text(40, 76, ">_", 0x7CCBFF, 0x20324A);
    text(24, 116, "Terminal", 0xD4DEEC, bg_at(116));
    if (!visible && active_overlay == console::Overlay::None) {
        text(32, 164, "Vitej v EnoaOS", 0xE6EDF7, bg_at(164));
        text(32, 188, "Enter / Ctrl+T: otevrit terminal", 0x9EB3CF, bg_at(188));
    }
    // Keep the license notice on the desktop, outside the terminal contents.
    blend_watermark(0, 0, fb_w, fb_h);
    if (active_overlay == console::Overlay::Start) paint_start();
    else if (active_overlay == console::Overlay::Settings) paint_settings();
    else paint_terminal();
    uint32_t py = fb_h - PANEL_H;
    console::fill_rect(0, py, fb_w, PANEL_H, 0x0B1019);
    console::fill_rect(12, py + 7, 88, 26, 0x294D70);
    text(24, py + 12, "Start", 0xFFFFFF, 0x294D70);
    text(120, py + 12, visible ? "[ Terminal ]" : "  Terminal  ", 0x7CCBFF, 0x0B1019);
    if (fb_w >= 800)
        text(288, py + 12, "Win / F1 Start  |  F2 Nastaveni  |  Ctrl+T terminal", 0x8FA6C4, 0x0B1019);
    paint_status();
}

} // namespace

namespace console {

void init(const enoa::Framebuffer& f) {
    fb = (uint8_t*)f.virt; fb_w = f.width; fb_h = f.height; fb_pitch = f.pitch;
    rgbx = f.format == enoa::FB_RGBX;
    desktop = false; visible = true;
    active_overlay = Overlay::None;
    layout();
    ready = true;
    clear();
}

uint32_t cols()   { return ncols; }
uint32_t rows()   { return nrows; }
uint32_t width()  { return fb_w; }
uint32_t height() { return fb_h; }

void fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t rgb) {
    if (x >= fb_w || y >= fb_h) return;
    if (w > fb_w - x) w = fb_w - x;
    if (h > fb_h - y) h = fb_h - y;
    uint32_t p = px(rgb);
    for (uint32_t yy = y; yy < y + h; yy++) {
        auto* line = line_ptr(yy);
        for (uint32_t xx = x; xx < x + w; xx++) line[xx] = p;
    }
}

void clear() {
    if (!ready) return;
    text_decoder.reset();
    for (uint32_t r = 0; r < MAX_ROWS; r++)
        for (uint32_t c = 0; c < MAX_COLS; c++) grid[r][c] = Cell{' ', fg};
    cx = 0; cy = 1;
    repaint();
}

void repaint() {
    if (!ready) return;
    if (desktop) { paint_desktop(); return; }
    for (uint32_t y = CH; y < fb_h; y++) {
        uint32_t p = px(bg_at(y));
        auto* line = line_ptr(y);
        for (uint32_t x = 0; x < fb_w; x++) line[x] = p;
    }
    redraw_rows(1, nrows);
    paint_status();
}

void set_desktop(bool enabled) {
    // The desktop requires enough room for the title, panel and two text rows.
    enabled = enabled && fb_w >= 400 && fb_h >= 300;
    if (desktop == enabled) { show_terminal(true); return; }
    desktop = enabled; visible = true; active_overlay = Overlay::None;
    layout();
    clear();
}

bool desktop_enabled() { return desktop; }
bool terminal_visible() { return !desktop || (visible && active_overlay == Overlay::None); }

void show_terminal(bool show) {
    if (!desktop || (visible == show && active_overlay == Overlay::None)) return;
    visible = show; active_overlay = Overlay::None;
    repaint(); // retained grid: hiding never destroys terminal output
}

Overlay overlay() { return active_overlay; }
unsigned selected_item() { return selection; }

void show_login(const char* username, unsigned chars, bool secret, const char* message) {
    unsigned i = 0; for (; username[i] && i < sizeof(login_name) - 1; i++) login_name[i] = username[i]; login_name[i] = 0;
    i = 0; for (; message[i] && i < sizeof(auth_message) - 1; i++) auth_message[i] = message[i]; auth_message[i] = 0;
    password_chars = chars; password_field = secret;
    active_overlay = Overlay::Login;
    repaint();
}

void show_update(const char* message) {
    unsigned i = 0; for (; message[i] && i < sizeof(auth_message) - 1; i++) auth_message[i] = message[i]; auth_message[i] = 0;
    active_overlay = Overlay::Update;
    repaint();
}

void toggle_start() {
    if (!desktop) return;
    active_overlay = active_overlay == Overlay::Start ? Overlay::None : Overlay::Start;
    selection = 0;
    repaint();
}

void show_settings(const char* layout, const char* wallpaper, const char* edition) {
    if (!desktop) return;
    auto copy = [](char* dst, const char* src) {
        unsigned i = 0; for (; src[i] && i < 31; i++) dst[i] = src[i]; dst[i] = 0;
    };
    copy(settings_layout, layout); copy(settings_wallpaper, wallpaper); copy(settings_edition, edition);
    bool entering = active_overlay != Overlay::Settings;
    active_overlay = Overlay::Settings;
    if (entering) selection = 0;
    repaint();
}

void select_item(unsigned index) {
    if (active_overlay == Overlay::None) return;
    selection = index % (active_overlay == Overlay::Start ? 4 : 2);
    repaint();
}

void set_wallpaper(uint32_t top, uint32_t bottom) {
    wall_top = top; wall_bottom = bottom;
    repaint();
}

void set_watermark(const char* l1, const char* l2) {
    wm[0] = l1; wm[1] = l2;
    uint32_t old = wm_row0;
    layout_watermark();
    if (desktop) { repaint(); return; }
    if (!ready) return;
    uint32_t from = old < wm_row0 ? old : wm_row0;
    if (from < 1) from = 1;
    redraw_rows(from, nrows);
}

void set_fg(uint32_t rgb) { fg = rgb; }

void set_status(const char* left, const char* right) {
    if (!ready) return;
    size_t i = 0;
    for (; left[i] && i + 1 < sizeof(status_left); i++) status_left[i] = left[i];
    status_left[i] = 0;
    i = 0;
    for (; right[i] && i + 1 < sizeof(status_right); i++) status_right[i] = right[i];
    status_right[i] = 0;
    if (active_overlay == Overlay::Login || active_overlay == Overlay::Update) return;
    paint_status();
}

void draw_cursor(bool on) {
    if (!ready) return;
    if (!terminal_visible()) return;
    if (on) fill_rect(view_x + cx * CW, view_y + cy * CH + CH - 3, CW, 2, fg);
    else draw_cell(cx, cy);
}

void putc(char byte) {
    if (!ready) return;
    uint32_t c;
    if (!text_decoder.feed((uint8_t)byte, c)) return;
    switch (c) {
    case '\n': newline(); return;
    case '\r': cx = 0; return;
    case '\t': do putc(' '); while (cx % 4); return;
    case '\b':
        if (cx == 0 && cy > 1) { cy--; cx = ncols; }
        if (cx > 0) { cx--; grid[cy][cx] = Cell{' ', fg}; draw_cell(cx, cy); }
        return;
    }
    grid[cy][cx] = Cell{c, fg};
    draw_cell(cx, cy);
    if (++cx >= ncols) newline();
}

void write(const char* s) { while (*s) putc(*s++); }

}
