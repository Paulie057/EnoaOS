// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// Text editing component shared by `edit` and Enoa Studio (`code`): a UTF-8
// document with undo, syntax highlighting, search and a renderer that draws
// any rectangle of the terminal with ANSI escape sequences.
#pragma once
#include "enoa.h"

namespace enoa {

// Growable byte string.
struct Str {
    char* s = nullptr; int len = 0, cap = 0;
    void reserve(int n) { if (n + 1 > cap) { cap = (n + 1) * 3 / 2 + 16; s = (char*)realloc(s, cap); } }
    void insert(int at, const char* t, int n);
    void erase(int at, int n);
    void append(const char* t, int n) { insert(len, t, n); }
    void append(const char* t) { append(t, (int)strlen(t)); }
    void append_int(int v);
    void clear() { len = 0; if (s) s[0] = 0; }
    void set(const char* t, int n) { clear(); append(t, n); }
    const char* c_str() const { return s ? s : ""; }
};

// Terminal keys as returned by read_key(); bytes below 256 are plain input.
enum Key { K_UP = 1000, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_END, K_PGUP, K_PGDN, K_DEL, K_INS, K_ESC };
int  read_key(bool report_cells = false);                 // -1 when the program is being killed
int  utf8_width(const char* s, int n);           // characters (= terminal columns)
void pad_to(Str& out, int shown, int width);     // append spaces up to width
uint32_t fnv(const char* s, int n, uint32_t h = 2166136261u);

struct Lang;

class TextEditor {
public:
    // Asks the user for one line of text; false when cancelled.
    using PromptFn = bool (*)(const char* label, char* buf, int max);

    char path[256] = "";
    bool dirty = false;
    char message[200] = "";          // last status message for the host to show
    PromptFn prompt = nullptr;

    bool open(const char* file);     // false: new file (empty document)
    bool save();
    void close();                    // frees the document
    bool handle(int key);            // false for keys the editor does not use
    void undo();

    // Draws row r (0-based) of a view `width` columns wide and `height` rows
    // tall; appends exactly `width` columns to out. Call layout() first.
    void layout(int width, int height);
    void render_row(int r, bool focused, Str& out);

    unsigned revision() const { return edits; }
    bool html_file() const;
    void document(Str& out) const;
    int line() const { return cy; }
    int column() const;
    int line_count() const { return nlines; }
    const char* language() const;

private:
    unsigned edits = 0;
    Str* lines = nullptr; int nlines = 0, line_cap = 0;
    bool crlf = false, makefile = false;
    int cy = 0, cx = 0, want_col = -1, top = 0, left = 0;
    int view_w = 80, view_h = 24;
    const Lang* lang = nullptr;
    char last_find[100] = "";
    // undo log
    struct Op { uint8_t kind; int group, line, col; Str text; };
    Op* ops = nullptr; int nops = 0, ops_cap = 0, group = 1; bool undoing = false;
    // highlighting cache for render_row
    uint8_t* hl = nullptr; int hl_cap = 0; bool block_at_top = false; int block_line = -1;

    void ensure_lines(int n);
    void insert_line(int at, const char* t, int n);
    void delete_line(int at);
    void record(uint8_t k, int line, int col, const char* t, int n);
    void new_group() { group++; }
    void ins(int line, int col, const char* t, int n);
    void del(int line, int col, int n);
    void split(int line, int col);
    void join(int line);
    void line_in(int at, const char* t, int n);
    void line_out(int at);
    bool expand_html();
    void pick_lang();
    void highlight(const Str& l, uint8_t* out, bool& in_block) const;
    bool starts(const Str& l, int i, const char* t) const;
    int  gutter() const;
    void scroll_into_view();
    void move_vertical(int delta);
    void find_next(bool from_next);
};

} // namespace enoa
