// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// edit - full-screen text editor for the EnoaOS terminal.
//   usage: edit FILE
//
// Keys: arrows, Home/End, PgUp/PgDn, Ctrl+T/Ctrl+B start/end of the file
//   Ctrl+S save      Ctrl+Q quit       Ctrl+F find (again: next)
//   Ctrl+G go to line   Ctrl+K cut line   Ctrl+U paste   Ctrl+D duplicate line
//   Ctrl+Z undo      Tab indent (4 spaces; a real tab in Makefiles)
//
// The editing itself lives in lib/textedit (shared with Enoa Studio).
#include "lib/textedit.h"
using namespace enoa;

namespace {

TextEditor ed;
int cols = 80, rows = 25;
uint32_t* row_hash; int hash_rows;

void draw() {
    tty_size(&cols, &rows);
    if (cols < 20) cols = 20;
    if (rows < 5) rows = 5;
    int text_rows = rows - 2;
    if (hash_rows != rows) { row_hash = (uint32_t*)realloc(row_hash, sizeof(uint32_t) * rows); for (int i = 0; i < rows; i++) row_hash[i] = 0; hash_rows = rows; }
    ed.layout(cols, text_rows);
    Str frame, row;
    frame.append("\x1b[?25l");
    auto emit = [&](int r) {
        uint32_t h = fnv(row.c_str(), row.len, 7 + r);
        if (h == row_hash[r]) return;
        row_hash[r] = h;
        frame.append("\x1b["); frame.append_int(r + 1); frame.append(";1H");
        frame.append(row.c_str(), row.len);
    };
    for (int r = 0; r < text_rows; r++) { row.clear(); ed.render_row(r, true, row); emit(r); }

    row.clear();
    const char* base = ed.path; for (const char* p = ed.path; *p; p++) if (*p == '/') base = p + 1;
    char st[200];
    int n = snprintf(st, sizeof st, " %s%s  |  %d:%d / %d  |  %s", base, ed.dirty ? " [upraveno]" : "", ed.line() + 1,
                     ed.column() + 1, ed.line_count(), ed.language());
    const char* help = "  ^S ulozit ^Q konec ^F hledat ^G radek ^K/^U vyjmout/vlozit ^Z zpet ";
    int pad = cols - utf8_width(st, n) - (int)strlen(help);
    if (pad < 1) { help = ""; pad = cols - utf8_width(st, n); }
    row.append("\x1b[7m"); row.append(st, n);
    pad_to(row, 0, pad); row.append(help); row.append("\x1b[27m");
    emit(text_rows);

    row.clear(); row.append("\x1b[K"); row.append(ed.message);
    emit(text_rows + 1);
    write_all(1, frame.c_str(), frame.len);
    free(frame.s); free(row.s);
}

// one-line prompt on the message row; false on Esc or Ctrl+Q
bool prompt(const char* label, char* buf, int max) {
    int len = (int)strlen(buf);
    for (;;) {
        snprintf(ed.message, sizeof ed.message, "%s%s", label, buf);
        draw();
        int k = read_key();
        if (k < 0 || k == K_ESC || k == 17) { ed.message[0] = 0; return false; }
        if (k == '\n' || k == '\r') { ed.message[0] = 0; return true; }
        if ((k == 8 || k == 127) && len) { len--; while (len && ((uint8_t)buf[len] & 0xC0) == 0x80) len--; buf[len] = 0; continue; }
        if (k >= 32 && k < 256 && len < max - 1) { buf[len++] = (char)k; buf[len] = 0; }
    }
}

} // namespace

int main() {
    const char* a = args();
    while (*a == ' ') a++;
    if (!*a) { print("pouziti: edit SOUBOR\n"); return 2; }
    char path[256]; int n = 0;
    while (a[n] && a[n] != ' ' && n < (int)sizeof(path) - 1) { path[n] = a[n]; n++; }
    path[n] = 0;
    ed.prompt = prompt;
    ed.open(path);
    print("\x1b[2J");
    bool quit_armed = false;
    for (;;) {
        draw();
        int k = read_key();
        if (k < 0) break;                                          // killed
        if (k == 17) {                                             // Ctrl+Q
            if (ed.dirty && !quit_armed) { quit_armed = true; snprintf(ed.message, sizeof ed.message, "Neulozene zmeny! ^Q znovu = konec bez ulozeni, ^S = ulozit"); continue; }
            break;
        }
        quit_armed = false;
        ed.message[0] = 0;
        ed.handle(k);
    }
    print("\x1b[0m\x1b[2J\x1b[H\x1b[?25h");
    return 0;
}
