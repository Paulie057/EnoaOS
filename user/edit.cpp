// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// edit - full-screen text editor for the EnoaOS terminal.
//   usage: edit FILE
//
// Keys: arrows, Home/End, PgUp/PgDn, Ctrl+Home/End via Ctrl+T/Ctrl+B
//   Ctrl+S save      Ctrl+Q quit       Ctrl+F find (again: next)
//   Ctrl+G go to line   Ctrl+K cut line   Ctrl+U paste   Ctrl+D duplicate line
//   Ctrl+Z undo      Tab indent (4 spaces; a real tab in Makefiles)
//
// Drives the terminal with ANSI escape sequences and redraws only the rows
// that changed. Text is UTF-8; the cursor moves by characters.
#include "lib/enoa.h"
using namespace enoa;

namespace {

// ------------------------------------------------------------------ small helpers
struct Str {
    char* s = nullptr; int len = 0, cap = 0;
    void reserve(int n) { if (n + 1 > cap) { cap = (n + 1) * 3 / 2 + 16; s = (char*)realloc(s, cap); } }
    void insert(int at, const char* t, int n) {
        reserve(len + n);
        for (int i = len - 1; i >= at; i--) s[i + n] = s[i];
        memcpy(s + at, t, n); len += n; s[len] = 0;
    }
    void erase(int at, int n) {
        for (int i = at; i + n < len; i++) s[i] = s[i + n];
        len -= n; s[len] = 0;
    }
    void append(const char* t, int n) { insert(len, t, n); }
    void append(const char* t) { append(t, (int)strlen(t)); }
    void clear() { len = 0; if (s) s[0] = 0; }
    void set(const char* t, int n) { clear(); append(t, n); }
};

bool is_cont(char c) { return ((uint8_t)c & 0xC0) == 0x80; }
int next_char(const Str& l, int i) { if (i >= l.len) return l.len; i++; while (i < l.len && is_cont(l.s[i])) i++; return i; }
int prev_char(const Str& l, int i) { if (i <= 0) return 0; i--; while (i > 0 && is_cont(l.s[i])) i--; return i; }
bool word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || ((uint8_t)c & 0x80); }

void out(Str& o, int v) { char b[16]; int n = 0; if (!v) b[n++] = '0'; while (v) { b[n++] = (char)('0' + v % 10); v /= 10; } while (n) o.append(&b[--n], 1); }

// ------------------------------------------------------------------ document
Str* lines; int nlines, line_cap;
char path[200];
bool dirty, crlf, makefile;
int cy, cx;                 // cursor: line, byte
int want_col = -1;          // column kept while moving up/down
int top, left;              // scroll
int cols = 80, rows = 25, text_rows;
char message[160];
Str clipboard; bool have_clip;

void ensure_lines(int n) {
    if (n <= line_cap) return;
    int cap = n * 3 / 2 + 16;
    lines = (Str*)realloc(lines, sizeof(Str) * cap);
    for (int i = line_cap; i < cap; i++) lines[i] = Str{};
    line_cap = cap;
}
void insert_line(int at, const char* t, int n) {
    ensure_lines(nlines + 1);
    Str l = lines[nlines];
    for (int i = nlines; i > at; i--) lines[i] = lines[i - 1];
    lines[at] = l; lines[at].clear(); lines[at].append(t, n);
    nlines++;
}
void delete_line(int at) {
    Str l = lines[at];
    for (int i = at; i + 1 < nlines; i++) lines[i] = lines[i + 1];
    lines[nlines - 1] = l; lines[nlines - 1].clear();
    nlines--;
    if (!nlines) insert_line(0, "", 0);
}

// ------------------------------------------------------------------ undo
enum OpKind : uint8_t { OP_INSERT, OP_DELETE, OP_SPLIT, OP_JOIN, OP_LINE_IN, OP_LINE_OUT };
struct Op { OpKind kind; int group, line, col; Str text; };
Op* ops; int nops, ops_cap, group = 1;
bool undoing;
void record(OpKind k, int line, int col, const char* t, int n) {
    if (undoing) return;
    if (nops == ops_cap) { ops_cap = ops_cap * 2 + 64; ops = (Op*)realloc(ops, sizeof(Op) * ops_cap); for (int i = nops; i < ops_cap; i++) ops[i] = Op{}; }
    Op& o = ops[nops++];
    o.kind = k; o.group = group; o.line = line; o.col = col; o.text.set(t ? t : "", n);
    if (nops > 20000) {                                        // keep memory bounded
        for (int i = 0; i < 1000; i++) free(ops[i].text.s);
        for (int i = 1000; i < nops; i++) ops[i - 1000] = ops[i];
        nops -= 1000;
        for (int i = nops; i < nops + 1000; i++) ops[i] = Op{};
    }
}
void new_group() { group++; }

// primitive edits (all changes go through these)
void ins(int line, int col, const char* t, int n) { record(OP_INSERT, line, col, t, n); lines[line].insert(col, t, n); dirty = true; }
void del(int line, int col, int n) { record(OP_DELETE, line, col, lines[line].s + col, n); lines[line].erase(col, n); dirty = true; }
void split(int line, int col) {
    record(OP_SPLIT, line, col, nullptr, 0);
    Str& l = lines[line];
    insert_line(line + 1, lines[line].s + col, lines[line].len - col);
    lines[line].len = col; lines[line].s[col] = 0;
    (void)l; dirty = true;
}
void join(int line) {                                           // line + next
    record(OP_JOIN, line, lines[line].len, nullptr, 0);
    lines[line].append(lines[line + 1].s ? lines[line + 1].s : "", lines[line + 1].len);
    delete_line(line + 1); dirty = true;
}
void line_in(int at, const char* t, int n) { record(OP_LINE_IN, at, 0, t, n); insert_line(at, t, n); dirty = true; }
void line_out(int at) {
    record(OP_LINE_OUT, at, 0, lines[at].s ? lines[at].s : "", lines[at].len);
    if (nlines == 1) { lines[0].clear(); } else delete_line(at);
    dirty = true;
}

void undo() {
    if (!nops) { memcpy(message, "Neni co vratit", 15); return; }
    int g = ops[nops - 1].group;
    undoing = true;
    while (nops && ops[nops - 1].group == g) {
        Op& o = ops[--nops];
        switch (o.kind) {
        case OP_INSERT: lines[o.line].erase(o.col, o.text.len); cy = o.line; cx = o.col; break;
        case OP_DELETE: lines[o.line].insert(o.col, o.text.s, o.text.len); cy = o.line; cx = o.col + o.text.len; break;
        case OP_SPLIT:  lines[o.line].append(lines[o.line + 1].s ? lines[o.line + 1].s : "", lines[o.line + 1].len); delete_line(o.line + 1); cy = o.line; cx = o.col; break;
        case OP_JOIN:   insert_line(o.line + 1, lines[o.line].s + o.col, lines[o.line].len - o.col); lines[o.line].len = o.col; lines[o.line].s[o.col] = 0; cy = o.line + 1; cx = 0; break;
        case OP_LINE_IN: delete_line(o.line); cy = o.line < nlines ? o.line : nlines - 1; cx = 0; break;
        case OP_LINE_OUT: if (nlines == 1 && !lines[0].len && o.line == 0) lines[0].set(o.text.s, o.text.len); else insert_line(o.line, o.text.s, o.text.len); cy = o.line; cx = 0; break;
        }
        free(o.text.s); o.text = Str{};
    }
    undoing = false;
    dirty = true;
    new_group();
}

// ------------------------------------------------------------------ syntax
enum Hl : uint8_t { H_TEXT, H_KEYWORD, H_TYPE, H_STRING, H_NUMBER, H_COMMENT, H_PREPROC, H_HEADING };
struct Lang {
    const char* name;
    const char* exts;                  // space separated, with dots
    const char* line_comment;          // e.g. "//", "#", "--"
    const char* block_open; const char* block_close;
    const char* keywords;              // space separated
    const char* types;
    bool preproc;                      // # directives (C)
};
const Lang LANGS[] = {
    {"C/C++", ".c .h .cc .cpp .cxx .hpp .hh .ino", "//", "/*", "*/",
     "if else for while do switch case default break continue return goto sizeof typedef struct union enum class namespace "
     "public private protected virtual override final static extern inline const constexpr volatile new delete this "
     "template typename using try catch throw nullptr true false operator friend explicit noexcept auto register mutable",
     "void int char short long float double bool unsigned signed size_t uint8_t uint16_t uint32_t uint64_t int8_t int16_t "
     "int32_t int64_t uintptr_t wchar_t", true},
    {"JavaScript/TypeScript", ".js .mjs .cjs .jsx .ts .tsx", "//", "/*", "*/",
     "if else for while do switch case default break continue return function var let const new delete typeof instanceof "
     "in of class extends super this import export from as async await yield try catch finally throw null undefined true "
     "false interface type enum implements readonly declare public private protected static get set",
     "string number boolean any unknown never void object Array Promise Map Set Record", false},
    {"Python", ".py .pyw", "#", nullptr, nullptr,
     "if elif else for while break continue return def class lambda import from as with try except finally raise pass "
     "yield global nonlocal assert del in is not and or None True False async await match case",
     "int float str bool list dict set tuple bytes object self", false},
    {"Lua", ".lua", "--", "--[[", "]]",
     "if then else elseif end for while do repeat until function local return break goto in and or not nil true false",
     "self", false},
    {"Rust", ".rs", "//", "/*", "*/",
     "fn let mut const static if else match for while loop break continue return struct enum impl trait pub use mod crate "
     "self Self super where as in ref move async await dyn unsafe extern type true false",
     "i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize f32 f64 bool char str String Vec Option Result Box", false},
    {"Go", ".go", "//", "/*", "*/",
     "func var const type struct interface map chan package import if else for range switch case default break continue "
     "return go defer select fallthrough goto nil true false iota",
     "int int8 int16 int32 int64 uint uint8 uint16 uint32 uint64 float32 float64 string bool byte rune error any", false},
    {"Shell", ".sh .bash", "#", nullptr, nullptr,
     "if then else elif fi for while until do done case esac function in return export local readonly set unset shift exit",
     "echo cd ls cat grep sed awk", false},
    {"JSON", ".json", nullptr, nullptr, nullptr, "true false null", "", false},
    {"Makefile", "Makefile makefile .mk", "#", nullptr, nullptr, "ifeq ifneq ifdef ifndef else endif include define endef export", "", false},
    {"Markdown", ".md .markdown", nullptr, nullptr, nullptr, "", "", false},
};
const Lang* lang;

bool has_word(const char* list, const char* w, int n) {
    if (!list) return false;
    for (const char* p = list; *p;) {
        const char* e = p; while (*e && *e != ' ') e++;
        if (e - p == n && !strncmp(p, w, n)) return true;
        p = *e ? e + 1 : e;
    }
    return false;
}

bool starts(const Str& l, int i, const char* t) { int n = (int)strlen(t); return i + n <= l.len && !strncmp(l.s + i, t, n); }

void pick_lang() {
    const char* base = path; for (const char* p = path; *p; p++) if (*p == '/') base = p + 1;
    const char* dot = nullptr; for (const char* p = base; *p; p++) if (*p == '.') dot = p;
    makefile = !strcmp(base, "Makefile") || !strcmp(base, "makefile");
    for (const auto& L : LANGS) {
        if ((makefile && !strcmp(L.name, "Makefile")) || (dot && has_word(L.exts, dot, (int)strlen(dot)))) { lang = &L; return; }
    }
    lang = nullptr;
}

// Highlights one line into hl[]; `in_block` carries a block comment across lines.
void highlight(const Str& l, uint8_t* hl, bool& in_block) {
    for (int i = 0; i < l.len; i++) hl[i] = H_TEXT;
    if (!lang) return;
    if (!strcmp(lang->name, "Markdown")) {
        if (l.len && l.s[0] == '#') for (int i = 0; i < l.len; i++) hl[i] = H_HEADING;
        else for (int i = 0; i < l.len; i++) if (l.s[i] == '`') { int j = i + 1; while (j < l.len && l.s[j] != '`') j++; for (int k = i; k <= j && k < l.len; k++) hl[k] = H_STRING; i = j; }
        return;
    }
    int i = 0;
    int first = 0; while (first < l.len && (l.s[first] == ' ' || l.s[first] == '\t')) first++;
    if (lang->preproc && !in_block && first < l.len && l.s[first] == '#') {
        for (int k = first; k < l.len; k++) hl[k] = H_PREPROC;
        return;
    }
    while (i < l.len) {
        if (in_block) {
            int start = i;
            while (i < l.len && !starts(l, i, lang->block_close)) i++;
            if (i < l.len) { i += (int)strlen(lang->block_close); in_block = false; }
            for (int k = start; k < i; k++) hl[k] = H_COMMENT;
            continue;
        }
        if (lang->block_open && starts(l, i, lang->block_open)) { in_block = true; continue; }
        if (lang->line_comment && starts(l, i, lang->line_comment)) { for (int k = i; k < l.len; k++) hl[k] = H_COMMENT; return; }
        char c = l.s[i];
        if (c == '"' || c == '\'' || c == '`') {
            int start = i++;
            while (i < l.len && l.s[i] != c) { if (l.s[i] == '\\') i++; i++; }
            if (i < l.len) i++;
            for (int k = start; k < i && k < l.len; k++) hl[k] = H_STRING;
            continue;
        }
        if ((c >= '0' && c <= '9') && (i == 0 || !word(l.s[i - 1]))) {
            int start = i;
            while (i < l.len && (word(l.s[i]) || l.s[i] == '.')) i++;
            for (int k = start; k < i; k++) hl[k] = H_NUMBER;
            continue;
        }
        if (word(c) && !((uint8_t)c & 0x80)) {
            int start = i;
            while (i < l.len && word(l.s[i])) i++;
            if (has_word(lang->keywords, l.s + start, i - start)) for (int k = start; k < i; k++) hl[k] = H_KEYWORD;
            else if (has_word(lang->types, l.s + start, i - start)) for (int k = start; k < i; k++) hl[k] = H_TYPE;
            continue;
        }
        i++;
    }
}

const char* color_of(uint8_t h) {
    switch (h) {
    case H_KEYWORD: return "\x1b[95m";
    case H_TYPE:    return "\x1b[93m";
    case H_STRING:  return "\x1b[92m";
    case H_NUMBER:  return "\x1b[38;5;209m";
    case H_COMMENT: return "\x1b[90m";
    case H_PREPROC: return "\x1b[96m";
    case H_HEADING: return "\x1b[1;94m";
    default:        return "\x1b[39m";
    }
}

// ------------------------------------------------------------------ file
void load() {
    nlines = 0;
    int fd = open(path, sys::O_READ);
    if (fd < 0) { insert_line(0, "", 0); snprintf(message, sizeof(message), "Novy soubor %s", path); return; }
    Str data;
    char buf[4096];
    for (;;) { long n = read(fd, buf, sizeof(buf)); if (n <= 0) break; data.append(buf, (int)n); }
    close(fd);
    int start = 0;
    for (int i = 0; i <= data.len; i++) {
        if (i == data.len || data.s[i] == '\n') {
            int end = i;
            if (end > start && data.s[end - 1] == '\r') { end--; crlf = true; }
            if (i < data.len || end > start) insert_line(nlines, data.s + start, end - start);
            start = i + 1;
        }
    }
    if (!nlines) insert_line(0, "", 0);
    free(data.s);
    snprintf(message, sizeof(message), "%s: %d radku%s", path, nlines, crlf ? ", konce radku CRLF" : "");
}

bool save() {
    int fd = open(path, sys::O_WRITE | sys::O_CREATE | sys::O_TRUNC);
    if (fd < 0) { snprintf(message, sizeof(message), "Nelze ulozit %s: %s", path, error_text(fd)); return false; }
    Str data; long total = 0;
    for (int i = 0; i < nlines; i++) {
        data.append(lines[i].s ? lines[i].s : "", lines[i].len);
        if (crlf) data.append("\r", 1);
        data.append("\n", 1);
        if (data.len > 32768 || i + 1 == nlines) {
            long w = write_all(fd, data.s, data.len);
            if (w < 0) { close(fd); free(data.s); snprintf(message, sizeof(message), "Zapis selhal: %s", error_text(w)); return false; }
            total += data.len; data.clear();
        }
    }
    close(fd); free(data.s);
    dirty = false;
    new_group();
    snprintf(message, sizeof(message), "Ulozeno: %s (%ld B)", path, total);
    return true;
}

// ------------------------------------------------------------------ screen
Str frame;                         // what we send
uint32_t* row_hash;                // what each screen row showed last time
int hash_rows;

int display_col(const Str& l, int byte) {              // tabs to 4 columns, UTF-8 = 1 column
    int col = 0;
    for (int i = 0; i < byte && i < l.len; i = next_char(l, i)) col = l.s[i] == '\t' ? (col / 4 + 1) * 4 : col + 1;
    return col;
}
int byte_at_col(const Str& l, int want) {
    int col = 0, i = 0;
    while (i < l.len) {
        int w = l.s[i] == '\t' ? (col / 4 + 1) * 4 - col : 1;
        if (col + w > want) break;
        col += w; i = next_char(l, i);
    }
    return i;
}

uint32_t hash(const char* s, int n, uint32_t h = 2166136261u) { for (int i = 0; i < n; i++) h = (h ^ (uint8_t)s[i]) * 16777619u; return h; }

int gutter() { int d = 1; for (int n = nlines; n >= 10; n /= 10) d++; return d + 2; }

void scroll_into_view() {
    if (cy < top) top = cy;
    if (cy >= top + text_rows) top = cy - text_rows + 1;
    int g = gutter(), width = cols - g - 1, col = display_col(lines[cy], cx);
    if (col < left) left = col;
    if (col >= left + width) left = col - width + 1;
}

void draw() {
    tty_size(&cols, &rows);
    if (cols < 20) cols = 20;
    if (rows < 5) rows = 5;
    text_rows = rows - 2;
    scroll_into_view();
    if (hash_rows != rows) { row_hash = (uint32_t*)realloc(row_hash, sizeof(uint32_t) * rows); for (int i = 0; i < rows; i++) row_hash[i] = 0; hash_rows = rows; }

    // block-comment state of the first visible line
    bool in_block = false;
    static uint8_t* hl; static int hl_cap;
    for (int i = 0; i < top && i < nlines; i++) {
        if (lines[i].len > hl_cap) { hl_cap = lines[i].len + 256; hl = (uint8_t*)realloc(hl, hl_cap); }
        highlight(lines[i], hl, in_block);
    }
    frame.clear();
    frame.append("\x1b[?25l");
    int g = gutter();
    Str row;
    for (int r = 0; r < text_rows; r++) {
        int li = top + r;
        row.clear();
        if (li < nlines) {
            const Str& l = lines[li];
            if (l.len > hl_cap) { hl_cap = l.len + 256; hl = (uint8_t*)realloc(hl, hl_cap); }
            highlight(l, hl, in_block);
            row.append("\x1b[90m");
            char num[16]; int n = snprintf(num, sizeof(num), "%*d ", g - 1, li + 1); row.append(num, n);
            int col = 0, shown = 0, width = cols - g - 1;
            uint8_t last = 255;
            bool cursor_drawn = false;
            for (int i = 0; i <= l.len && shown < width; ) {
                bool at_cursor = li == cy && i == cx;
                if (i == l.len) {
                    if (at_cursor && col >= left) { row.append("\x1b[7m \x1b[27m"); cursor_drawn = true; }
                    break;
                }
                int nx = next_char(l, i);
                int w = l.s[i] == '\t' ? (col / 4 + 1) * 4 - col : 1;
                for (int k = 0; k < w && shown < width; k++, col++) {
                    if (col < left) continue;
                    if (hl[i] != last) { row.append(color_of(hl[i])); last = hl[i]; }
                    bool cur = at_cursor && k == 0;
                    if (cur) { row.append("\x1b[7m"); cursor_drawn = true; }
                    if (l.s[i] == '\t') row.append(" ", 1); else row.append(l.s + i, nx - i);
                    if (cur) row.append("\x1b[27m");
                    shown++;
                }
                i = nx;
            }
            (void)cursor_drawn;
            row.append("\x1b[39m");
        } else row.append("\x1b[90m~\x1b[39m");
        uint32_t h = hash(row.s, row.len);
        if (h != row_hash[r]) {
            row_hash[r] = h;
            frame.append("\x1b["); out(frame, r + 1); frame.append(";1H");
            frame.append(row.s, row.len);
            frame.append("\x1b[K");
        }
    }
    // status line
    row.clear();
    row.append("\x1b[7m ");
    const char* base = path; for (const char* p = path; *p; p++) if (*p == '/') base = p + 1;
    char st[200];
    int n = snprintf(st, sizeof(st), "%s%s  |  %d:%d / %d  |  %s", base, dirty ? " [upraveno]" : "", cy + 1,
                      display_col(lines[cy], cx) + 1, nlines, lang ? lang->name : "text");
    row.append(st, n);
    const char* help = "  ^S ulozit ^Q konec ^F hledat ^G radek ^K/^U vyjmout/vlozit ^Z zpet ";
    int pad = cols - n - 1 - (int)strlen(help);
    if (pad < 1) { help = " "; pad = cols - n - 2; }
    for (int i = 0; i < pad; i++) row.append(" ", 1);
    row.append(help);
    row.append("\x1b[27m");
    uint32_t h = hash(row.s, row.len);
    if (h != row_hash[text_rows]) { row_hash[text_rows] = h; frame.append("\x1b["); out(frame, text_rows + 1); frame.append(";1H"); frame.append(row.s, row.len); }
    // message line
    row.clear();
    row.append(message);
    h = hash(row.s, row.len, 7);
    if (h != row_hash[text_rows + 1]) {
        row_hash[text_rows + 1] = h;
        frame.append("\x1b["); out(frame, text_rows + 2); frame.append(";1H\x1b[K"); frame.append(row.s, row.len);
    }
    write_all(1, frame.s, frame.len);
    free(row.s);
}

// ------------------------------------------------------------------ input
enum Key { K_UP = 1000, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_END, K_PGUP, K_PGDN, K_DEL, K_INS, K_ESC };

int read_key() {
    int c = read_char();
    if (c < 0) return -1;
    if (c != 27) return c;
    int n = read_char_nowait();
    if (n != '[') return K_ESC;
    char seq[8]; int len = 0;
    for (;;) {
        int b = read_char_nowait();
        if (b < 0) break;
        if (len < 7) seq[len++] = (char)b;
        if ((b >= 'A' && b <= 'Z') || b == '~') break;
    }
    seq[len] = 0;
    if (!len) return K_ESC;
    switch (seq[len - 1]) {
    case 'A': return K_UP; case 'B': return K_DOWN; case 'C': return K_RIGHT; case 'D': return K_LEFT;
    case 'H': return K_HOME; case 'F': return K_END;
    case '~':
        if (seq[0] == '3') return K_DEL; if (seq[0] == '5') return K_PGUP; if (seq[0] == '6') return K_PGDN;
        if (seq[0] == '2') return K_INS; if (seq[0] == '1' || seq[0] == '7') return K_HOME; if (seq[0] == '4' || seq[0] == '8') return K_END;
        return 0;
    default: return 0;
    }
}

// one-line prompt on the message row; returns false on Esc
bool prompt(const char* label, char* out_buf, int max) {
    int len = (int)strlen(out_buf);
    for (;;) {
        snprintf(message, sizeof(message), "%s%s", label, out_buf);
        draw();
        int k = read_key();
        if (k < 0 || k == K_ESC || k == 17) { message[0] = 0; return false; }
        if (k == '\n' || k == '\r') { message[0] = 0; return true; }
        if ((k == 8 || k == 127) && len) { len--; while (len && is_cont(out_buf[len])) len--; out_buf[len] = 0; continue; }
        if (k >= 32 && k < 256 && len < max - 1) { out_buf[len++] = (char)k; out_buf[len] = 0; }
    }
}

char last_find[100];
void find_next(bool from_next) {
    int n = (int)strlen(last_find);
    if (!n) return;
    for (int pass = 0; pass <= nlines; pass++) {
        int li = (cy + pass) % nlines;
        const Str& l = lines[li];
        int from = pass == 0 ? (from_next ? next_char(l, cx) : cx) : 0;
        for (int i = from; i + n <= l.len; i++)
            if (!strncmp(l.s + i, last_find, n)) {
                cy = li; cx = i; want_col = -1;
                snprintf(message, sizeof(message), "Nalezeno na radku %d (^F dalsi)", li + 1);
                if (li < top || li >= top + text_rows) top = li > text_rows / 2 ? li - text_rows / 2 : 0;
                return;
            }
    }
    snprintf(message, sizeof(message), "\"%s\" nenalezeno", last_find);
}

int indent_of(const Str& l) { int i = 0; while (i < l.len && (l.s[i] == ' ' || l.s[i] == '\t')) i++; return i; }

void move_vertical(int delta) {
    if (want_col < 0) want_col = display_col(lines[cy], cx);
    cy += delta;
    if (cy < 0) cy = 0;
    if (cy >= nlines) cy = nlines - 1;
    cx = byte_at_col(lines[cy], want_col);
}

bool handle(int k, bool& quit_armed) {
    bool typing = false;
    message[0] = 0;
    if (k != 17) quit_armed = false;
    switch (k) {
    case K_UP: move_vertical(-1); break;
    case K_DOWN: move_vertical(1); break;
    case K_PGUP: move_vertical(-(text_rows - 1)); break;
    case K_PGDN: move_vertical(text_rows - 1); break;
    case K_LEFT: want_col = -1; if (cx) cx = prev_char(lines[cy], cx); else if (cy) { cy--; cx = lines[cy].len; } break;
    case K_RIGHT: want_col = -1; if (cx < lines[cy].len) cx = next_char(lines[cy], cx); else if (cy + 1 < nlines) { cy++; cx = 0; } break;
    case K_HOME: { want_col = -1; int ind = indent_of(lines[cy]); cx = cx == ind ? 0 : ind; break; }
    case K_END: want_col = -1; cx = lines[cy].len; break;
    case 20: cy = 0; cx = 0; want_col = -1; break;                               // Ctrl+T: top
    case 2: cy = nlines - 1; cx = lines[cy].len; want_col = -1; break;           // Ctrl+B: bottom
    case 19: save(); break;                                                      // Ctrl+S
    case 17:                                                                     // Ctrl+Q
        if (dirty && !quit_armed) { quit_armed = true; memcpy(message, "Neulozene zmeny! ^Q znovu = konec bez ulozeni, ^S = ulozit", 60); break; }
        return false;
    case 26: undo(); want_col = -1; break;                                       // Ctrl+Z
    case 6: {                                                                    // Ctrl+F
        char q[100]; memcpy(q, last_find, sizeof(q));
        if (q[0] && message[0] == 0 && false) {}
        if (prompt("Hledat: ", q, sizeof(q))) { memcpy(last_find, q, sizeof(q)); find_next(true); }
        break;
    }
    case 7: {                                                                    // Ctrl+G
        char q[16] = "";
        if (prompt("Na radek: ", q, sizeof(q))) {
            int n = 0; for (char* p = q; *p >= '0' && *p <= '9'; p++) n = n * 10 + (*p - '0');
            if (n >= 1) { cy = n > nlines ? nlines - 1 : n - 1; cx = indent_of(lines[cy]); want_col = -1; top = cy > text_rows / 2 ? cy - text_rows / 2 : 0; }
        }
        break;
    }
    case 11:                                                                     // Ctrl+K: cut line
        new_group();
        clipboard.set(lines[cy].s ? lines[cy].s : "", lines[cy].len); have_clip = true;
        line_out(cy);
        if (cy >= nlines) cy = nlines - 1;
        cx = 0; want_col = -1; new_group();
        memcpy(message, "Radek vyjmut (^U vlozit)", 25);
        break;
    case 21:                                                                     // Ctrl+U: paste line above
        if (have_clip) { new_group(); line_in(cy, clipboard.s ? clipboard.s : "", clipboard.len); cx = 0; cy++; want_col = -1; new_group(); }
        break;
    case 4:                                                                      // Ctrl+D: duplicate line
        new_group(); line_in(cy + 1, lines[cy].s ? lines[cy].s : "", lines[cy].len); cy++; want_col = -1; new_group();
        break;
    case '\n': case '\r': {
        new_group();
        int ind = indent_of(lines[cy]);
        if (ind > cx) ind = cx;
        char pad[128]; if (ind > 127) ind = 127; memcpy(pad, lines[cy].s, ind);
        bool opens = cx > 0 && (lines[cy].s[cx - 1] == '{' || lines[cy].s[cx - 1] == ':' || lines[cy].s[cx - 1] == '(' || lines[cy].s[cx - 1] == '[');
        split(cy, cx);
        cy++; cx = 0;
        ins(cy, 0, pad, ind); cx = ind;
        if (opens && !makefile) { ins(cy, cx, "    ", 4); cx += 4; }
        want_col = -1; new_group();
        break;
    }
    case 8: case 127:                                                            // Backspace
        typing = true;
        if (cx) {
            int p = prev_char(lines[cy], cx);
            // remove a whole indentation step when the cursor sits in leading spaces
            int ind = indent_of(lines[cy]);
            if (cx <= ind && cx >= 4 && !strncmp(lines[cy].s + cx - 4, "    ", 4)) p = cx - 4;
            del(cy, p, cx - p); cx = p;
        } else if (cy) { new_group(); cx = lines[cy - 1].len; cy--; join(cy); new_group(); }
        want_col = -1;
        break;
    case K_DEL:
        typing = true;
        if (cx < lines[cy].len) del(cy, cx, next_char(lines[cy], cx) - cx);
        else if (cy + 1 < nlines) { new_group(); join(cy); new_group(); }
        break;
    case '\t':
        typing = true;
        if (makefile) { ins(cy, cx, "\t", 1); cx++; }
        else { int col = display_col(lines[cy], cx), n = 4 - col % 4; ins(cy, cx, "    ", n); cx += n; }
        want_col = -1;
        break;
    default:
        if (k >= 32 && k < 256) {                                                 // printable byte (UTF-8 arrives byte by byte)
            typing = true;
            char ch = (char)k;
            ins(cy, cx, &ch, 1); cx++;
            // complete a UTF-8 character before drawing
            int need = (k & 0xE0) == 0xC0 ? 1 : (k & 0xF0) == 0xE0 ? 2 : (k & 0xF8) == 0xF0 ? 3 : 0;
            for (int i = 0; i < need; i++) { int b = read_char(); if (b < 0) break; ch = (char)b; ins(cy, cx, &ch, 1); cx++; }
            // closing brace: outdent once if the line is only spaces before it
            if ((ch == '}' || ch == ']' || ch == ')') && cx - 1 == indent_of(lines[cy]) && cx - 1 >= 4 && !strncmp(lines[cy].s + cx - 5, "    ", 4)) {
                del(cy, cx - 5, 4); cx -= 4;
            }
            want_col = -1;
        }
        break;
    }
    if (!typing) new_group();
    else if (ops && nops && (nops % 24) == 0) new_group();                     // undo typing in chunks
    return true;
}

} // namespace

int main() {
    const char* a = args();
    while (*a == ' ') a++;
    if (!*a) { print("pouziti: edit SOUBOR\n"); return 2; }
    int n = 0; while (a[n] && a[n] != ' ' && n < (int)sizeof(path) - 1) { path[n] = a[n]; n++; }
    path[n] = 0;
    pick_lang();
    load();
    print("\x1b[2J");
    bool quit_armed = false;
    for (;;) {
        draw();
        int k = read_key();
        if (k < 0) break;                                          // killed
        if (!handle(k, quit_armed)) break;
    }
    print("\x1b[0m\x1b[2J\x1b[H\x1b[?25h");
    return 0;
}
