// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// code - Enoa Studio, the development environment of EnoaOS.
//   usage: code [FOLDER] [FILE]
//
// Files on the left, the editor in the middle, a live preview of the page on
// the right. Opening a folder starts the project's local web server (preview)
// with its own domain from studio.conf; saving refreshes the preview, Ctrl+R
// runs the current file or the project's `run` command.
//
//   Ctrl+E files/editor   Ctrl+P preview on/off   Ctrl+W focus preview
//   Ctrl+S save           Ctrl+R run              Ctrl+N new file
//   Ctrl+L reload preview Ctrl+Q quit             (editor keys as in `edit`)
#include "lib/textedit.h"
using namespace enoa;

namespace {

// ================================================================== project
char root[200];                    // project folder, no trailing slash ("" for "/")
char conf_path[240];
char domain[100] = "localhost";
int  port = 8080;
char run_cmd[200];                 // studio.conf run=..., {file} is the open file
char server_note[80];

void trim(char* s) {
    int n = (int)strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\r' || s[n - 1] == '\t')) s[--n] = 0;
    int i = 0; while (s[i] == ' ' || s[i] == '\t') i++;
    if (i) memcpy(s, s + i, strlen(s + i) + 1);
}

long read_file(const char* path, char* buf, long max) {
    int fd = open(path);
    if (fd < 0) return fd;
    long n = 0;
    while (n < max - 1) { long r = read(fd, buf + n, max - 1 - n); if (r <= 0) break; n += r; }
    close(fd);
    buf[n] = 0;
    return n;
}
bool write_file(const char* path, const char* data, long n, bool append = false) {
    int fd = open(path, sys::O_WRITE | sys::O_CREATE | (append ? sys::O_APPEND : sys::O_TRUNC));
    if (fd < 0) return false;
    bool ok = write_all(fd, data, n) == n;
    close(fd);
    return ok;
}
bool is_dir(const char* path) { sys::DirEntry e; return stat(path, &e) >= 0 && e.is_dir; }

const char* base_name(const char* p) { const char* b = p; for (; *p; p++) if (*p == '/' && p[1]) b = p + 1; return b; }

// studio.conf: key=value lines (domain, port, run); created with defaults
void load_project() {
    snprintf(conf_path, sizeof conf_path, "%s/studio.conf", root);
    char buf[2048];
    if (read_file(conf_path, buf, sizeof buf) < 0) {
        char name[60]; int n = 0;
        for (const char* p = root[0] ? base_name(root) : "projekt"; *p && n < 50; p++) {
            char c = *p; if (c >= 'A' && c <= 'Z') c += 32;
            name[n++] = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ? c : '-';
        }
        name[n] = 0;
        snprintf(domain, sizeof domain, "%s.local", n ? name : "projekt");
        char text[600];
        int len = snprintf(text, sizeof text,
            "# Enoa Studio - nastaveni projektu\n"
            "# domena projektu, funguje jen v tomto pocitaci (i bez internetu)\n"
            "domain=%s\n"
            "# port lokalniho serveru\n"
            "port=8080\n"
            "# prikaz pro Ctrl+R; {file} = otevreny soubor (prazdne = podle pripony)\n"
            "run=\n", domain);
        write_file(conf_path, text, len);
        snprintf(buf, sizeof buf, "%s", text);
    }
    for (char* line = buf; *line;) {
        char* end = line; while (*end && *end != '\n') end++;
        char saved = *end; *end = 0;
        char* eq = line; while (*eq && *eq != '=') eq++;
        if (*line != '#' && *eq == '=') {
            *eq = 0; char* key = line; char* val = eq + 1; trim(key); trim(val);
            if (!strcmp(key, "domain") && *val) snprintf(domain, sizeof domain, "%s", val);
            else if (!strcmp(key, "port")) { int p = 0; for (char* c = val; *c >= '0' && *c <= '9'; c++) p = p * 10 + (*c - '0'); if (p > 0 && p < 65536) port = p; }
            else if (!strcmp(key, "run")) snprintf(run_cmd, sizeof run_cmd, "%s", val);
        }
        *end = saved; line = *end ? end + 1 : end;
    }
}

// the project domain must be listed in /etc/studio.domains to resolve locally
void register_domain() {
    char buf[4096];
    long n = read_file("/etc/studio.domains", buf, sizeof buf);
    if (n > 0) {
        for (char* line = buf; *line;) {
            char* end = line; while (*end && *end != '\n') end++;
            char saved = *end; *end = 0;
            char tmp[128]; snprintf(tmp, sizeof tmp, "%s", line); trim(tmp);
            *end = saved;
            if (!strcmp(tmp, domain)) return;
            line = *end ? end + 1 : end;
        }
    }
    char add[110];
    int len = snprintf(add, sizeof add, "%s%s\n", n > 0 && buf[n - 1] != '\n' ? "\n" : "", domain);
    write_file("/etc/studio.domains", add, len, true);
}

// ---- tiny HTTP client against our own server
struct Response { int status = 0; Str body; Str headers; };

bool http_get(const char* host, int p, const char* path, bool head, Response& r) {
    int fd = connect(host, (uint16_t)p, 0, 2000);
    if (fd < 0) return false;
    char req[400];
    int n = snprintf(req, sizeof req, "%s %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: EnoaStudio\r\n\r\n", head ? "HEAD" : "GET", path, host);
    if (write_all(fd, req, n) != n) { close(fd); return false; }
    Str all; char buf[4096];
    for (;;) { long k = read(fd, buf, sizeof buf); if (k <= 0) break; all.append(buf, (int)k); if (all.len > 2 * 1024 * 1024) break; }
    close(fd);
    int split = -1;
    for (int i = 3; i < all.len; i++) if (all.s[i] == '\n' && all.s[i - 1] == '\r' && all.s[i - 2] == '\n') { split = i + 1; break; }
    if (split < 0 || all.len < 12 || strncmp(all.s, "HTTP/1.", 7)) { free(all.s); return false; }
    r.status = (all.s[9] - '0') * 100 + (all.s[10] - '0') * 10 + (all.s[11] - '0');
    r.headers.set(all.s, split);
    r.body.set(all.s + split, all.len - split);
    free(all.s);
    return true;
}

bool header_has(const Str& h, const char* name, const char* value) {
    char want[300]; int n = snprintf(want, sizeof want, "%s: %s\r\n", name, value);
    for (int i = 0; i + n <= h.len; i++) if (!strncmp(h.s + i, want, n)) return true;
    return false;
}

// Starts `preview` for the project unless it already serves it; moves to the
// next port when another project owns this one.
void start_server() {
    const char* served = root[0] ? root : "/";
    for (int attempt = 0; attempt < 10; attempt++, port++) {
        Response r;
        if (http_get("127.0.0.1", port, "/", true, r)) {
            if (header_has(r.headers, "X-Enoa-Root", served)) { snprintf(server_note, sizeof server_note, "server bezi"); free(r.body.s); free(r.headers.s); return; }
            free(r.body.s); free(r.headers.s);
            continue;                                         // someone else's project
        }
        char argsbuf[260]; snprintf(argsbuf, sizeof argsbuf, "-q %s %d", served, port);
        int pid = spawn("preview", argsbuf);
        if (pid < 0) { snprintf(server_note, sizeof server_note, "server nelze spustit: %s", error_text(pid)); return; }
        for (int i = 0; i < 40; i++) {                        // wait until it listens
            sleep_ms(25);
            if (http_get("127.0.0.1", port, "/", true, r)) {
                bool ours = header_has(r.headers, "X-Enoa-Root", served);
                free(r.body.s); free(r.headers.s);
                if (ours) { snprintf(server_note, sizeof server_note, "server spusten"); return; }
                break;
            }
        }
    }
    snprintf(server_note, sizeof server_note, "server se nepodarilo spustit");
}

// ================================================================== file tree
struct Node { char path[240]; int depth; bool dir; };
Node* nodes; int nnodes, node_cap;
char expanded[32][240]; int nexpanded;
int tree_sel, tree_top;

bool is_expanded(const char* p) { for (int i = 0; i < nexpanded; i++) if (!strcmp(expanded[i], p)) return true; return false; }
void toggle(const char* p) {
    for (int i = 0; i < nexpanded; i++)
        if (!strcmp(expanded[i], p)) { expanded[i][0] = 0; memcpy(expanded[i], expanded[--nexpanded], sizeof expanded[0]); return; }
    if (nexpanded < 32) snprintf(expanded[nexpanded++], sizeof expanded[0], "%s", p);
}

void add_dir(const char* dir, int depth) {
    sys::DirEntry list[256]; int n = 0;
    sys::DirEntry e;
    for (uint64_t i = 0; n < 256 && readdir(dir[0] ? dir : "/", i, &e) > 0; i++) {
        if (!strcmp(e.name, ".") || !strcmp(e.name, "..")) continue;
        list[n++] = e;
    }
    for (int i = 1; i < n; i++)                              // folders first, then by name
        for (int j = i; j > 0; j--) {
            const sys::DirEntry &a = list[j - 1], &b = list[j];
            bool swap = a.is_dir != b.is_dir ? !a.is_dir : strcmp(a.name, b.name) > 0;
            if (!swap) break;
            sys::DirEntry t = list[j]; list[j] = list[j - 1]; list[j - 1] = t;
        }
    for (int i = 0; i < n; i++) {
        if (nnodes == node_cap) { node_cap = node_cap * 2 + 64; nodes = (Node*)realloc(nodes, sizeof(Node) * node_cap); }
        Node& nd = nodes[nnodes++];
        snprintf(nd.path, sizeof nd.path, "%s/%s", dir, list[i].name);
        nd.depth = depth; nd.dir = list[i].is_dir;
        if (nd.dir && is_expanded(nd.path) && depth < 8) add_dir(nd.path, depth + 1);
    }
}
void rebuild_tree() {
    char keep[240] = "";
    if (tree_sel < nnodes) snprintf(keep, sizeof keep, "%s", nodes[tree_sel].path);
    nnodes = 0;
    add_dir(root, 0);
    tree_sel = 0;
    for (int i = 0; i < nnodes; i++) if (!strcmp(nodes[i].path, keep)) tree_sel = i;
}

// ================================================================== preview (HTML -> styled text)
struct PLine { Str text; };
PLine* plines; int nplines, pline_cap;
char page_title[120];
char page_url[240] = "/";
int  preview_top;
int  page_status;

struct Render {
    int width;
    Str line; int shown = 0;              // current output line and its width
    const char* style = "";               // ANSI prefix of the current run
    bool pending_space = false;
    int  indent = 0;
    void push_line() {
        if (nplines == pline_cap) { pline_cap = pline_cap * 2 + 64; plines = (PLine*)realloc(plines, sizeof(PLine) * pline_cap); for (int i = nplines; i < pline_cap; i++) plines[i] = PLine{}; }
        plines[nplines].text.clear();
        plines[nplines].text.append(line.c_str(), line.len);
        plines[nplines].text.append("\x1b[0m");
        nplines++;
        line.clear(); shown = 0; pending_space = false;
    }
    void start_line() { for (int i = 0; i < indent && i < width / 2; i++) { line.append(" ", 1); shown++; } }
    void blank() { if (shown) push_line(); if (nplines && plines[nplines - 1].text.len > 4) push_line(); }
    void newline() { if (shown) push_line(); }
    void word(const char* w, int n) {
        int ww = utf8_width(w, n);
        if (shown && shown + (pending_space ? 1 : 0) + ww > width) push_line();
        if (!shown) start_line();
        else if (pending_space) { line.append(" ", 1); shown++; }
        line.append("\x1b[0m"); line.append(style);
        while (ww > width - shown && width - shown > 0) {             // a word longer than the pane
            int take = 0, cols = 0;
            while (take < n && cols < width - shown) { take++; while (take < n && ((uint8_t)w[take] & 0xC0) == 0x80) take++; cols++; }
            line.append(w, take); shown += cols; push_line(); start_line(); line.append(style);
            w += take; n -= take; ww -= cols;
        }
        line.append(w, n); shown += ww;
        pending_space = false;
    }
    void raw_line(const char* s, int n) {             // <pre> content, cut at the width
        if (shown) push_line();
        start_line();
        line.append(style);
        int cols = 0, i = 0;
        while (i < n && shown + cols < width) { int j = i + 1; while (j < n && ((uint8_t)s[j] & 0xC0) == 0x80) j++; line.append(s[i] == '\t' ? " " : s + i, s[i] == '\t' ? 1 : j - i); cols++; i = j; }
        shown += cols;
        push_line();
    }
};

void utf8_put(Str& o, uint32_t c) {
    char b[4]; int n;
    if (c < 0x80) { b[0] = (char)c; n = 1; }
    else if (c < 0x800) { b[0] = (char)(0xC0 | c >> 6); b[1] = (char)(0x80 | (c & 63)); n = 2; }
    else if (c < 0x10000) { b[0] = (char)(0xE0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 63)); b[2] = (char)(0x80 | (c & 63)); n = 3; }
    else { b[0] = (char)(0xF0 | c >> 18); b[1] = (char)(0x80 | (c >> 12 & 63)); b[2] = (char)(0x80 | (c >> 6 & 63)); b[3] = (char)(0x80 | (c & 63)); n = 4; }
    o.append(b, n);
}

// decodes &entities; into out
void decode_text(const char* s, int n, Str& out) {
    for (int i = 0; i < n; i++) {
        if (s[i] != '&') { out.append(s + i, 1); continue; }
        int j = i + 1; while (j < n && j - i < 10 && s[j] != ';') j++;
        if (j >= n || s[j] != ';') { out.append("&", 1); continue; }
        const char* e = s + i + 1; int el = j - i - 1;
        uint32_t c = 0;
        if (el > 1 && e[0] == '#') {
            if (e[1] == 'x' || e[1] == 'X') for (int k = 2; k < el; k++) { char h = e[k]; c = c * 16 + (h <= '9' ? h - '0' : (h | 32) - 'a' + 10); }
            else for (int k = 1; k < el; k++) c = c * 10 + (e[k] - '0');
        } else {
            static const struct { const char* n; uint32_t c; } ENT[] = {
                {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xA0}, {"copy", 0xA9},
                {"reg", 0xAE}, {"hellip", 0x2026}, {"mdash", 0x2014}, {"ndash", 0x2013}, {"euro", 0x20AC}, {"middot", 0xB7},
                {"laquo", 0xAB}, {"raquo", 0xBB}, {"rarr", 0x2192}, {"larr", 0x2190}, {"times", 0xD7}, {"deg", 0xB0},
            };
            for (const auto& x : ENT) if ((int)strlen(x.n) == el && !strncmp(x.n, e, el)) c = x.c;
        }
        if (!c) { out.append("&", 1); continue; }
        utf8_put(out, c == 0xA0 ? ' ' : c);
        i = j;
    }
}

// value of attribute `name` inside a tag's text
bool attr(const char* tag, int n, const char* name, char* out, int max) {
    int nl = (int)strlen(name);
    for (int i = 0; i + nl < n; i++) {
        if ((i == 0 || tag[i - 1] == ' ' || tag[i - 1] == '\t' || tag[i - 1] == '\n') && !strncmp(tag + i, name, nl)) {
            int j = i + nl; while (j < n && tag[j] == ' ') j++;
            if (j >= n || tag[j] != '=') continue;
            j++; while (j < n && tag[j] == ' ') j++;
            char q = (j < n && (tag[j] == '"' || tag[j] == '\'')) ? tag[j++] : 0;
            int k = 0;
            while (j < n && (q ? tag[j] != q : tag[j] != ' ' && tag[j] != '>') && k < max - 1) out[k++] = tag[j++];
            out[k] = 0;
            return true;
        }
    }
    return false;
}

// color: #rgb / #rrggbb from a style attribute -> SGR true colour
bool style_color(const char* tag, int n, char* sgr, int max) {
    char st[200];
    if (!attr(tag, n, "style", st, sizeof st)) return false;
    for (char* p = st; *p; p++) {
        if (!strncmp(p, "color", 5) && (p == st || p[-1] == ' ' || p[-1] == ';')) {
            char* v = p + 5; while (*v == ' ' || *v == ':') v++;
            if (*v != '#') continue;
            v++;
            int d[6], k = 0;
            while (k < 6 && ((v[k] >= '0' && v[k] <= '9') || ((v[k] | 32) >= 'a' && (v[k] | 32) <= 'f'))) { char h = v[k]; d[k] = h <= '9' ? h - '0' : (h | 32) - 'a' + 10; k++; }
            int r, g, b;
            if (k == 6) { r = d[0] * 16 + d[1]; g = d[2] * 16 + d[3]; b = d[4] * 16 + d[5]; }
            else if (k == 3) { r = d[0] * 17; g = d[1] * 17; b = d[2] * 17; }
            else return false;
            snprintf(sgr, max, "\x1b[38;2;%d;%d;%dm", r, g, b);
            return true;
        }
    }
    return false;
}

void render_html(const char* html, int len, int width) {
    for (int i = 0; i < nplines; i++) plines[i].text.clear();
    nplines = 0; page_title[0] = 0;
    Render R; R.width = width < 10 ? 10 : width;
    int skip = 0, pre = 0, bold = 0, italic = 0, code = 0, heading = 0, link = 0, list_depth = 0;
    int ol_counter[8] = {0}; bool ordered[8] = {false};
    char color[40] = "";
    bool in_title = false;
    Str title;
    char style_buf[80];
    auto update_style = [&]() {
        style_buf[0] = 0;
        int n = 0;
        if (heading == 1) n += snprintf(style_buf + n, sizeof style_buf - n, "\x1b[1;93m");
        else if (heading == 2) n += snprintf(style_buf + n, sizeof style_buf - n, "\x1b[1;96m");
        else if (heading) n += snprintf(style_buf + n, sizeof style_buf - n, "\x1b[1;97m");
        if (bold) n += snprintf(style_buf + n, sizeof style_buf - n, "\x1b[1m");
        if (color[0]) n += snprintf(style_buf + n, sizeof style_buf - n, "%s", color);
        if (italic) n += snprintf(style_buf + n, sizeof style_buf - n, "\x1b[37m");
        if (code) n += snprintf(style_buf + n, sizeof style_buf - n, "\x1b[92m");
        if (link) n += snprintf(style_buf + n, sizeof style_buf - n, "\x1b[94m");
        R.style = style_buf;
    };
    update_style();
    Str text;
    int i = 0;
    while (i < len) {
        if (html[i] == '<') {
            if (!strncmp(html + i, "<!--", 4)) { const char* e = nullptr; for (int k = i + 4; k + 2 < len; k++) if (!strncmp(html + k, "-->", 3)) { e = html + k; break; } i = e ? (int)(e - html) + 3 : len; continue; }
            int j = i + 1; char q = 0;
            while (j < len && (q || html[j] != '>')) { if (q && html[j] == q) q = 0; else if (!q && (html[j] == '"' || html[j] == '\'')) q = html[j]; j++; }
            const char* t = html + i + 1; int tl = j - i - 1;
            bool closing = tl && t[0] == '/';
            const char* name = closing ? t + 1 : t;
            int nl = 0; while (nl < tl - (closing ? 1 : 0) && name[nl] != ' ' && name[nl] != '/' && name[nl] != '\n' && name[nl] != '\t') nl++;
            char nm[16]; int k = 0; for (; k < nl && k < 15; k++) nm[k] = (char)(name[k] | ((name[k] >= 'A' && name[k] <= 'Z') ? 32 : 0)); nm[k] = 0;
            i = j < len ? j + 1 : len;
            auto is = [&](const char* x) { return !strcmp(nm, x); };
            if (is("script") || is("style") || is("head") || is("svg") || is("noscript")) {
                if (is("head") && !closing) continue;                 // <head> content: only <title> matters, others skipped below
                if (is("head")) continue;
                skip += closing ? -1 : 1; if (skip < 0) skip = 0; continue;
            }
            if (is("title")) { in_title = !closing; continue; }
            if (skip) continue;
            bool block = is("p") || is("div") || is("section") || is("article") || is("header") || is("footer") || is("main") ||
                         is("nav") || is("ul") || is("ol") || is("table") || is("form") || is("blockquote") || is("aside") || is("figure");
            if (heading == 0 && (is("h1") || is("h2") || is("h3") || is("h4") || is("h5") || is("h6")) && !closing) {
                R.blank(); heading = nm[1] - '0'; update_style(); continue;
            }
            if (nm[0] == 'h' && nm[1] >= '1' && nm[1] <= '6' && !nm[2] && closing) {
                R.newline();
                if (heading == 1) { R.line.append("\x1b[93m"); for (int x = 0; x < R.width / 2; x++) R.line.append("\xe2\x94\x80"); R.shown = R.width / 2; R.push_line(); }
                heading = 0; update_style(); R.blank(); continue;
            }
            if (block) {
                if (is("ul") || is("ol")) {
                    if (!closing && list_depth < 7) { list_depth++; ordered[list_depth] = is("ol"); ol_counter[list_depth] = 0; R.indent = list_depth * 2; }
                    else if (closing && list_depth) { list_depth--; R.indent = list_depth * 2; }
                }
                if (is("blockquote")) R.indent = closing ? list_depth * 2 : list_depth * 2 + 2;
                if (is("p") || is("blockquote") || is("table") || ((is("ul") || is("ol")) && !list_depth)) R.blank(); else R.newline();
                char c2[40]; if (!closing && style_color(t, tl, c2, sizeof c2)) { memcpy(color, c2, sizeof color); update_style(); }
                else if (closing && color[0] && (is("div") || is("p") || is("section"))) { color[0] = 0; update_style(); }
                continue;
            }
            if (is("br")) { R.newline(); continue; }
            if (is("hr")) { R.newline(); R.line.append("\x1b[90m"); for (int x = 0; x < R.width; x++) R.line.append("\xe2\x94\x80"); R.shown = R.width; R.push_line(); continue; }
            if (is("li") && !closing) {
                R.newline();
                char b[16];
                if (ordered[list_depth]) snprintf(b, sizeof b, "%d.", ++ol_counter[list_depth]); else snprintf(b, sizeof b, "\xe2\x80\xa2");
                R.indent = list_depth ? list_depth * 2 - 2 : 0;
                const char* old = R.style; R.style = "\x1b[90m"; R.word(b, (int)strlen(b)); R.style = old;
                R.pending_space = true; R.indent = list_depth * 2;
                continue;
            }
            if (is("tr")) { R.newline(); continue; }
            if ((is("td") || is("th")) && closing) { const char* old = R.style; R.pending_space = true; R.style = "\x1b[90m"; R.word("|", 1); R.style = old; R.pending_space = true; continue; }
            if (is("th")) { bold += closing ? -1 : 1; update_style(); continue; }
            if (is("b") || is("strong")) { bold += closing ? -1 : 1; if (bold < 0) bold = 0; update_style(); continue; }
            if (is("i") || is("em")) { italic += closing ? -1 : 1; if (italic < 0) italic = 0; update_style(); continue; }
            if (is("code") || is("kbd") || is("tt")) { code += closing ? -1 : 1; if (code < 0) code = 0; update_style(); continue; }
            if (is("a")) { link += closing ? -1 : 1; if (link < 0) link = 0; update_style(); continue; }
            if (is("span") || is("font")) {
                char c2[40];
                if (!closing && style_color(t, tl, c2, sizeof c2)) { memcpy(color, c2, sizeof color); update_style(); }
                else if (closing && color[0]) { color[0] = 0; update_style(); }
                continue;
            }
            if (is("pre")) { pre += closing ? -1 : 1; if (pre < 0) pre = 0; R.blank(); code = pre; update_style(); continue; }
            if (is("img")) {
                char alt[80] = "";
                attr(t, tl, "alt", alt, sizeof alt);
                char b[100]; int n = snprintf(b, sizeof b, "[obrazek%s%s]", alt[0] ? ": " : "", alt);
                const char* old = R.style; R.style = "\x1b[90m"; R.pending_space = true; R.word(b, n); R.style = old; R.pending_space = true;
                continue;
            }
            if ((is("button") || is("input") || is("select") || is("textarea")) && !closing) {
                char v[60] = "";
                if (!attr(t, tl, "value", v, sizeof v)) attr(t, tl, "placeholder", v, sizeof v);
                if (is("button")) { const char* old = R.style; R.style = "\x1b[7m"; R.pending_space = true; R.word("[", 1); R.style = old; continue; }
                char b[80]; int n = snprintf(b, sizeof b, "[%s___]", v);
                const char* old = R.style; R.style = "\x1b[96m"; R.pending_space = true; R.word(b, n); R.style = old;
                continue;
            }
            if (is("button") && closing) { const char* old = R.style; R.style = "\x1b[7m"; R.word("]", 1); R.style = old; R.pending_space = true; continue; }
            continue;                                                 // unknown tag: ignore
        }
        int j = i; while (j < len && html[j] != '<') j++;
        if (in_title) { decode_text(html + i, j - i, title); i = j; continue; }
        if (skip) { i = j; continue; }
        text.clear(); decode_text(html + i, j - i, text);
        if (pre) {
            int s = 0;
            for (int k = 0; k <= text.len; k++)
                if (k == text.len || text.s[k] == '\n') {
                    if (k > s || k < text.len) { if (!(k == s && k == 0 && R.shown == 0 && k < text.len)) R.raw_line(text.s + s, k - s); }
                    s = k + 1;
                }
        } else {
            int k = 0;
            if (text.len && (text.s[0] == ' ' || text.s[0] == '\n' || text.s[0] == '\t' || text.s[0] == '\r')) R.pending_space = R.shown > 0;
            while (k < text.len) {
                while (k < text.len && (text.s[k] == ' ' || text.s[k] == '\n' || text.s[k] == '\t' || text.s[k] == '\r')) k++;
                int s = k;
                while (k < text.len && text.s[k] != ' ' && text.s[k] != '\n' && text.s[k] != '\t' && text.s[k] != '\r') k++;
                if (k > s) { R.word(text.s + s, k - s); R.pending_space = k < text.len; }
            }
        }
        i = j;
    }
    R.newline();
    while (nplines && plines[nplines - 1].text.len <= 4) nplines--;      // trailing blank lines
    int tl = title.len < (int)sizeof page_title - 1 ? title.len : (int)sizeof page_title - 1;
    memcpy(page_title, title.c_str(), tl); page_title[tl] = 0;
    trim(page_title);
    free(title.s); free(text.s); free(R.line.s);
}

constexpr int MAX_TABS = 8, FILES_COLS = 12, TAB_COLS = 18;
TextEditor tabs[MAX_TABS];
int active_tab, first_tab;
TextEditor& editor() { return tabs[active_tab]; }
bool prompt(const char* label, char* buf, int max);
int preview_width = 40;
void refresh_preview() {
    if (editor().dirty && editor().html_file()) {
        Str draft;
        editor().document(draft);
        render_html(draft.c_str(), draft.len, preview_width);
        free(draft.s);
        if (preview_top >= nplines) preview_top = 0;
        return;
    }
    Response r;
    for (int i = 0; i < nplines; i++) plines[i].text.clear();
    nplines = 0; page_title[0] = 0;
    if (!http_get(domain, port, page_url, false, r)) {
        page_status = 0;
        Render R; R.width = preview_width; R.style = "\x1b[91m";
        const char* m = "Server neodpovida. Ctrl+L zkusit znovu.";
        for (const char* p = m; *p;) { const char* e = p; while (*e && *e != ' ') e++; R.word(p, (int)(e - p)); R.pending_space = true; p = *e ? e + 1 : e; }
        R.newline(); free(R.line.s);
        return;
    }
    page_status = r.status;
    bool html = false;
    for (int i = 0; i + 9 < r.headers.len; i++) if (!strncmp(r.headers.s + i, "text/html", 9)) html = true;
    if (html) render_html(r.body.c_str(), r.body.len, preview_width);
    else {                                                     // other text: shown as is
        Render R; R.width = preview_width; R.style = "";
        int s = 0;
        for (int k = 0; k <= r.body.len; k++) if (k == r.body.len || r.body.s[k] == '\n') { R.raw_line(r.body.s + s, k - s); s = k + 1; if (nplines > 2000) break; }
        free(R.line.s);
    }
    if (preview_top > nplines) preview_top = 0;
    free(r.body.s); free(r.headers.s);
}

// ================================================================== screen
enum Focus { F_TREE, F_EDITOR, F_PREVIEW } focus = F_EDITOR;
bool show_tree = false, show_preview = true;
int cols = 80, rows = 25;
uint32_t* row_hash; int hash_rows;
char message[200];
int tree_w, ed_w, pv_w, body_rows;

void invalidate() { for (int i = 0; i < hash_rows; i++) row_hash[i] = 0; }

void compute_layout() {
    tty_size(&cols, &rows);
    if (cols < 40) cols = 40;
    if (rows < 8) rows = 8;
    body_rows = rows - 4;
    tree_w = show_tree ? (cols >= 120 ? 26 : 20) : 0;
    pv_w = show_preview ? (cols - tree_w) / 2 : 0;
    if (pv_w && pv_w < 24) pv_w = 24;
    ed_w = cols - tree_w - pv_w - (show_tree ? 1 : 0) - (show_preview ? 1 : 0);
    if (ed_w < 20) { pv_w = 0; ed_w = cols - tree_w - (show_tree ? 1 : 0); }
    if (pv_w && pv_w != preview_width) { preview_width = pv_w; refresh_preview(); }
    if (hash_rows != rows) { row_hash = (uint32_t*)realloc(row_hash, sizeof(uint32_t) * rows); hash_rows = rows; invalidate(); }
}

void tree_row(int r, Str& out) {
    int idx = tree_top + r;
    if (idx >= nnodes) { pad_to(out, 0, tree_w); return; }
    const Node& nd = nodes[idx];
    bool sel = idx == tree_sel;
    bool open_file = !nd.dir && !strcmp(nd.path, editor().path);
    out.append(sel && focus == F_TREE ? "\x1b[7m" : sel ? "\x1b[100m" : "");
    int shown = 0;
    for (int i = 0; i < nd.depth && shown < tree_w; i++) { out.append(" ", 1); shown++; }
    const char* icon = nd.dir ? (is_expanded(nd.path) ? "\xe2\x96\xbe " : "\xe2\x96\xb8 ") : "  ";
    out.append(nd.dir ? "\x1b[94m" : open_file ? "\x1b[93m" : "\x1b[39m");
    out.append(icon); shown += 2;
    const char* nm = base_name(nd.path);
    int len = (int)strlen(nm), i = 0;
    while (i < len && shown < tree_w) { int j = i + 1; while (j < len && ((uint8_t)nm[j] & 0xC0) == 0x80) j++; out.append(nm + i, j - i); shown++; i = j; }
    pad_to(out, shown, tree_w);
    out.append("\x1b[0m");
}

void preview_row(int r, Str& out) {
    int idx = preview_top + r;
    if (idx < nplines) {
        out.append(plines[idx].text.c_str(), plines[idx].text.len);
        // visible width: count characters outside escape sequences
        const Str& t = plines[idx].text; int w = 0;
        for (int i = 0; i < t.len; i++) {
            if (t.s[i] == 27) { while (i < t.len && !((t.s[i] >= 'A' && t.s[i] <= 'Z') || (t.s[i] >= 'a' && t.s[i] <= 'z'))) i++; continue; }
            if (((uint8_t)t.s[i] & 0xC0) != 0x80) w++;
        }
        pad_to(out, w, pv_w);
    } else pad_to(out, 0, pv_w);
}

void bar(Str& out, const char* left_text, const char* right_text, const char* sgr) {
    out.append(sgr);
    int lw = utf8_width(left_text, (int)strlen(left_text)), rw = utf8_width(right_text, (int)strlen(right_text));
    if (lw + rw > cols) { rw = 0; right_text = ""; }
    int i = 0, shown = 0, len = (int)strlen(left_text);
    while (i < len && shown < cols) { int j = i + 1; while (j < len && ((uint8_t)left_text[j] & 0xC0) == 0x80) j++; out.append(left_text + i, j - i); shown++; i = j; }
    pad_to(out, shown, cols - rw);
    out.append(right_text);
    out.append("\x1b[0m");
}

void draw() {
    compute_layout();
    editor().layout(ed_w, body_rows);
    if (tree_sel < tree_top) tree_top = tree_sel;
    if (tree_sel >= tree_top + body_rows) tree_top = tree_sel - body_rows + 1;
    Str frame, row;
    frame.append("\x1b[?25l");
    auto emit = [&](int r) {
        uint32_t h = fnv(row.c_str(), row.len, 11 + r);
        if (h == row_hash[r]) return;
        row_hash[r] = h;
        frame.append("\x1b["); frame.append_int(r + 1); frame.append(";1H");
        frame.append(row.c_str(), row.len);
    };
    // title bar
    char l[260], rt[200];
    snprintf(l, sizeof l, " Enoa Studio  \xe2\x80\xa2  %s", root[0] ? root : "/");
    snprintf(rt, sizeof rt, "http://%s:%d%s  (%s) ", domain, port, page_url, server_note);
    row.clear(); bar(row, l, rt, "\x1b[1;97;44m"); emit(0);
    row.clear();
    row.append(show_tree ? "\x1b[30;106m" : "\x1b[97;100m");
    row.append(" Soubory ^E ");
    int slots = (cols - FILES_COLS) / TAB_COLS;
    if (active_tab < first_tab) first_tab = active_tab;
    if (active_tab >= first_tab + slots) first_tab = active_tab - slots + 1;
    int used = FILES_COLS;
    for (int i = first_tab; i < MAX_TABS && used + TAB_COLS <= cols; ++i) {
        if (!tabs[i].path[0]) {
            row.append("\x1b[0m");
            pad_to(row, 0, TAB_COLS);
            used += TAB_COLS;
            continue;
        }
        row.append(i == active_tab ? "\x1b[1;97;44m" : "\x1b[0;37;100m");
        const char* name = base_name(tabs[i].path);
        row.append(tabs[i].dirty ? "*" : " ");
        int width = 1;
        while (*name && width < TAB_COLS-1) {
            const char* start = name++;
            while (((uint8_t)*name & 0xC0) == 0x80) ++name;
            row.append(start, (int)(name-start));
            ++width;
        }
        pad_to(row, width, TAB_COLS);
        used += TAB_COLS;
    }
    row.append("\x1b[0m");
    pad_to(row, used, cols);
    emit(1);
    // body
    const char* sep = "\x1b[90m\xe2\x94\x82\x1b[0m";
    for (int r = 0; r < body_rows; r++) {
        row.clear();
        if (show_tree) { tree_row(r, row); row.append(sep); }
        editor().render_row(r, focus == F_EDITOR, row);
        if (pv_w) {
            row.append(sep);
            if (r == 0) {                                      // preview header line
                char h[200];
                snprintf(h, sizeof h, "%s %s", focus == F_PREVIEW ? "\xe2\x96\xb6" : "\xe2\x97\x8f", editor().dirty && editor().html_file() ? "Rozepsany nahled" : page_title[0] ? page_title : page_url);
                Str t; t.append(page_status == 200 ? "\x1b[1;30;102m" : "\x1b[1;30;103m");
                int n = (int)strlen(h), i = 0, shown = 0;
                while (i < n && shown < pv_w) { int j = i + 1; while (j < n && ((uint8_t)h[j] & 0xC0) == 0x80) j++; t.append(h + i, j - i); shown++; i = j; }
                pad_to(t, shown, pv_w); t.append("\x1b[0m");
                row.append(t.c_str(), t.len); free(t.s);
            } else preview_row(r - 1, row);
        }
        emit(2 + r);
    }
    // status bar
    const char* base = editor().path[0] ? base_name(editor().path) : "(zadny soubor)";
    snprintf(l, sizeof l, " %s%s  %d:%d  %s", base, editor().dirty ? " \xe2\x97\x8f" : "", editor().line() + 1, editor().column() + 1, editor().language());
    snprintf(rt, sizeof rt, "^Y karta ^X zavrit ^P nahled ^R spustit ^N novy ^S ulozit ^Q konec ");
    row.clear(); bar(row, l, rt, "\x1b[30;47m"); emit(rows - 2);
    row.clear(); row.append("\x1b[K"); row.append(message[0] ? message : editor().message); emit(rows - 1);
    write_all(1, frame.c_str(), frame.len);
    free(frame.s); free(row.s);
}

bool prompt(const char* label, char* buf, int max) {
    int len = (int)strlen(buf);
    for (;;) {
        snprintf(message, sizeof message, "\x1b[1m%s\x1b[0m%s", label, buf);
        draw();
        int k = read_key();
        if (k < 0 || k == K_ESC || k == 17) { message[0] = 0; return false; }
        if (k == '\n' || k == '\r') { message[0] = 0; return true; }
        if ((k == 8 || k == 127) && len) { len--; while (len && ((uint8_t)buf[len] & 0xC0) == 0x80) len--; buf[len] = 0; continue; }
        if (k >= 32 && k < 256 && len < max - 1) { buf[len++] = (char)k; buf[len] = 0; }
    }
}

// URL of a project file, or the last page for non-HTML files
void follow_file(const char* path) {
    int rl = (int)strlen(root);
    bool html = false;
    int n = (int)strlen(path);
    if ((n > 5 && !strcmp(path + n - 5, ".html")) || (n > 4 && !strcmp(path + n - 4, ".htm"))) html = true;
    bool php = n >= 4 && !strcmp(path + n - 4, ".php");
    if ((!html && !php) || strncmp(path, root, rl) || path[rl] != '/') return;
    const char* rel = path + rl;
    if (!strcmp(rel, "/index.html") || !strcmp(rel, "/index.htm")) rel = "/";
    snprintf(page_url, sizeof page_url, "%s", rel);
    preview_top = 0;
}

bool open_file(const char* path) {
    int slot = -1;
    for (int i = 0; i < MAX_TABS; ++i) {
        if (!strcmp(path, tabs[i].path)) { slot = i; break; }
        if (slot < 0 && !tabs[i].path[0]) slot = i;
    }
    if (slot < 0) {
        snprintf(message, sizeof message, "Otevreno 8 souboru. Zavri kartu pomoci ^X.");
        return false;
    }
    active_tab = slot;
    if (!editor().path[0]) { editor().prompt = prompt; editor().open(path); }
    show_tree = false;
    follow_file(path);
    if (show_preview) refresh_preview();
    focus = F_EDITOR;
    return true;
}

void run_current() {
    if (editor().dirty) editor().save();
    char cmd[300] = "";
    if (run_cmd[0]) {                                          // {file} -> open file
        int o = 0;
        for (const char* p = run_cmd; *p && o < (int)sizeof cmd - 1; p++) {
            if (!strncmp(p, "{file}", 6)) { o += snprintf(cmd + o, sizeof cmd - o, "%s", editor().path); p += 5; }
            else cmd[o++] = *p;
        }
        cmd[o] = 0;
    } else {
        int n = (int)strlen(editor().path);
        if (n > 4 && !strcmp(editor().path + n - 4, ".lua")) snprintf(cmd, sizeof cmd, "lua %s", editor().path);
        else if (n > 5 && (!strcmp(editor().path + n - 5, ".html") || !strcmp(editor().path + n - 4, ".htm"))) {
            refresh_preview(); show_preview = true;
            snprintf(message, sizeof message, "Nahled obnoven: http://%s:%d%s", domain, port, page_url);
            return;
        } else {
            snprintf(message, sizeof message, "\x1b[93mNevim, jak spustit %s - nastav run= v studio.conf\x1b[0m", base_name(editor().path));
            return;
        }
    }
    char prog[100]; int i = 0;
    const char* c = cmd; while (*c == ' ') c++;
    while (*c && *c != ' ' && i < 99) prog[i++] = *c++;
    prog[i] = 0; while (*c == ' ') c++;
    print("\x1b[0m\x1b[2J\x1b[H\x1b[?25h");
    printf("\x1b[1;96m\xe2\x96\xb6 %s\x1b[0m\n\n", cmd);
    uint64_t t0 = uptime_ms();
    int pid = spawn(prog, c);
    int code = pid < 0 ? pid : wait(pid);
    if (pid < 0) printf("\n\x1b[91mNelze spustit %s: %s\x1b[0m\n", prog, error_text(pid));
    else printf("\n\x1b[%sm\xe2\x96\xa0 konec s kodem %d za %lu ms\x1b[0m  - stiskni klavesu\n", code ? "91" : "92", code, (unsigned long)(uptime_ms() - t0));
    read_key();
    print("\x1b[2J");
    invalidate();
    rebuild_tree();
    if (show_preview) refresh_preview();
}

void new_file() {
    char dir[240];
    snprintf(dir, sizeof dir, "%s", root);
    if (focus == F_TREE && tree_sel < nnodes) {
        snprintf(dir, sizeof dir, "%s", nodes[tree_sel].path);
        if (!nodes[tree_sel].dir) { char* s = dir; for (char* p = dir; *p; p++) if (*p == '/') s = p; *s = 0; }
    }
    char name[120] = "";
    if (!prompt("Novy soubor (konci / = slozka): ", name, sizeof name) || !name[0]) return;
    char path[400];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    int n = (int)strlen(path);
    if (path[n - 1] == '/') {
        path[n - 1] = 0;
        int r = mkdir(path);
        snprintf(message, sizeof message, r < 0 ? "Slozku nelze vytvorit: %s" : "Slozka vytvorena", error_text(r));
        if (r >= 0 && !is_expanded(dir) && strcmp(dir, root)) toggle(dir);
        rebuild_tree();
        return;
    }
    sys::DirEntry e;
    if (stat(path, &e) >= 0) { snprintf(message, sizeof message, "%s uz existuje", name); return; }
    if (!write_file(path, "", 0)) { snprintf(message, sizeof message, "Soubor nelze vytvorit"); return; }
    if (strcmp(dir, root) && !is_expanded(dir)) toggle(dir);
    rebuild_tree();
    for (int i = 0; i < nnodes; i++) if (!strcmp(nodes[i].path, path)) tree_sel = i;
    open_file(path);
}

bool handle_tree(int k) {
    switch (k) {
    case K_UP: if (tree_sel) tree_sel--; return true;
    case K_DOWN: if (tree_sel + 1 < nnodes) tree_sel++; return true;
    case K_PGUP: tree_sel = tree_sel > body_rows ? tree_sel - body_rows : 0; return true;
    case K_PGDN: tree_sel = tree_sel + body_rows < nnodes ? tree_sel + body_rows : (nnodes ? nnodes - 1 : 0); return true;
    case K_HOME: tree_sel = 0; return true;
    case K_END: tree_sel = nnodes ? nnodes - 1 : 0; return true;
    case K_RIGHT: case K_LEFT: case '\n': case '\r': {
        if (tree_sel >= nnodes) return true;
        Node& nd = nodes[tree_sel];
        if (nd.dir) {
            bool open_now = is_expanded(nd.path);
            if ((k == K_RIGHT && !open_now) || (k == K_LEFT && open_now) || k == '\n' || k == '\r') { toggle(nd.path); rebuild_tree(); }
            else if (k == K_LEFT) for (int i = tree_sel - 1; i >= 0; i--) if (nodes[i].depth < nd.depth) { tree_sel = i; break; }
        } else if (k != K_LEFT) open_file(nd.path);
        else for (int i = tree_sel - 1; i >= 0; i--) if (nodes[i].depth < nd.depth) { tree_sel = i; break; }
        return true;
    }
    case K_DEL: {
        if (tree_sel >= nnodes) return true;
        for (auto& tab : tabs) if (!strcmp(nodes[tree_sel].path, tab.path)) {
            snprintf(message, sizeof message, "Soubor je otevreny v karte.");
            return true;
        }
        char yes[8] = "";
        char label[300]; snprintf(label, sizeof label, "Smazat %s? napis ano: ", base_name(nodes[tree_sel].path));
        if (prompt(label, yes, sizeof yes) && !strcmp(yes, "ano")) {
            int r = unlink(nodes[tree_sel].path);
            snprintf(message, sizeof message, r < 0 ? "Nelze smazat: %s" : "Smazano", error_text(r));
            rebuild_tree();
        }
        return true;
    }
    }
    return false;
}

bool handle_preview(int k) {
    switch (k) {
    case K_UP: if (preview_top) preview_top--; return true;
    case K_DOWN: if (preview_top + 1 < nplines) preview_top++; return true;
    case K_PGUP: preview_top = preview_top > body_rows - 2 ? preview_top - (body_rows - 2) : 0; return true;
    case K_PGDN: if (preview_top + body_rows - 2 < nplines) preview_top += body_rows - 2; return true;
    case K_HOME: preview_top = 0; return true;
    case K_END: preview_top = nplines > body_rows - 1 ? nplines - (body_rows - 1) : 0; return true;
    }
    return false;
}

} // namespace

int main() {
    const char* a = args();
    while (*a == ' ') a++;
    char arg1[200] = "", arg2[200] = "";
    int n = 0; while (a[n] && a[n] != ' ' && n < 199) { arg1[n] = a[n]; n++; } arg1[n] = 0;
    a += n; while (*a == ' ') a++;
    n = 0; while (a[n] && a[n] != ' ' && n < 199) { arg2[n] = a[n]; n++; } arg2[n] = 0;
    if (arg1[0] != '/') {
        print("pouziti: code /SLOZKA-PROJEKTU [/SOUBOR]\n"
              "  napr. code /home/paulie/web - slozku zalozi, nastavi domenu a spusti server\n");
        return 2;
    }
    if (!is_dir(arg1)) {
        if (mkdir(arg1) < 0) { printf("code: slozka %s neexistuje a nejde vytvorit\n", arg1); return 1; }
    }
    snprintf(root, sizeof root, "%s", arg1);
    n = (int)strlen(root); while (n && root[n - 1] == '/') root[--n] = 0;

    load_project();
    register_domain();
    start_server();
    rebuild_tree();
    editor().prompt = prompt;

    char first[400] = "";
    if (arg2[0]) snprintf(first, sizeof first, "%s", arg2);
    else {
        static const char* CANDIDATES[] = {"index.html", "index.htm", "index.php", "main.lua", "README.md", "studio.conf"};
        for (const char* c : CANDIDATES) { snprintf(first, sizeof first, "%s/%s", root, c); sys::DirEntry e; if (stat(first, &e) >= 0) break; }
    }
    print("\x1b[2J");
    compute_layout();
    open_file(first);
    for (int i = 0; i < nnodes; i++) if (!strcmp(nodes[i].path, first)) tree_sel = i;
    snprintf(message, sizeof message, "Projekt %s, nahled na http://%s:%d/ (%s)", root[0] ? root : "/", domain, port, server_note);

    bool quit_armed = false;
    for (;;) {
        draw();
        int k = read_key(true);
        if (k < 0) break;
        if (k != 17) quit_armed = false;
        message[0] = 0; editor().message[0] = 0;
        if (k & sys::POINTER_CELL) {
            int col = k & 255, row = (k >> 8) & 255;
            if (row == 1 && col < FILES_COLS) k = 5;
            else if (row == 1) {
                int slot = first_tab + (col - FILES_COLS) / TAB_COLS;
                if (slot < MAX_TABS && col < FILES_COLS + ((cols-FILES_COLS)/TAB_COLS)*TAB_COLS &&
                    tabs[slot].path[0]) open_file(tabs[slot].path);
                continue;
            } else if (show_tree && col < tree_w && row >= 2 && row < 2+body_rows) {
                int index = tree_top + row-2;
                if (index < nnodes) { tree_sel = index; handle_tree('\n'); }
                continue;
            } else continue;
        }
        switch (k) {
        case 25: case 24: {                                     // Ctrl+Y next tab, Ctrl+X close
            int next = active_tab;
            for (int i = 1; i < MAX_TABS; ++i) {
                int index = (active_tab+i) % MAX_TABS;
                if (tabs[index].path[0]) { next = index; break; }
            }
            if (k == 24 && editor().dirty) {
                snprintf(message, sizeof message, "Pred zavrenim karty uloz zmeny (^S).");
                continue;
            }
            if (next != active_tab) {
                if (k == 24) { editor().close(); editor().path[0] = 0; }
                open_file(tabs[next].path);
            } else if (k == 24) snprintf(message, sizeof message, "Posledni karta: ^Q ukonci Studio.");
            continue;
        }
        case 17: {                                               // Ctrl+Q
            bool dirty = false;
            for (auto& tab : tabs) dirty |= tab.dirty;
            if (dirty && !quit_armed) { quit_armed = true; snprintf(message, sizeof message, "\x1b[93mNeulozene zmeny! ^Q znovu = konec bez ulozeni, ^S = ulozit\x1b[0m"); continue; }
            print("\x1b[0m\x1b[2J\x1b[H\x1b[?25h");
            printf("Server projektu bezi dal na http://%s:%d/\n", domain, port);
            return 0;
        }
        case 5:                                                  // Ctrl+E
            show_tree = !show_tree;
            focus = show_tree ? F_TREE : F_EDITOR;
            continue;
        case 16:                                                 // Ctrl+P
            show_preview = !show_preview;
            if (!show_preview && focus == F_PREVIEW) focus = F_EDITOR;
            if (show_preview) refresh_preview();
            invalidate();
            continue;
        case 23:                                                 // Ctrl+W
            if (!show_preview) { show_preview = true; refresh_preview(); }
            focus = focus == F_PREVIEW ? F_EDITOR : F_PREVIEW;
            continue;
        case 12: refresh_preview(); invalidate(); snprintf(message, sizeof message, "Nahled obnoven"); continue;   // Ctrl+L
        case 18: run_current(); continue;                        // Ctrl+R
        case 14: new_file(); continue;                           // Ctrl+N
        case 19:                                                 // Ctrl+S
            if (editor().save()) {
                rebuild_tree();
                if (!strcmp(editor().path, conf_path)) { int old = port; load_project(); register_domain(); if (port != old) start_server(); }
                if (show_preview) refresh_preview();
            }
            continue;
        case K_ESC: show_tree = false; focus = F_EDITOR; continue;
        }
        if (focus == F_TREE) handle_tree(k);
        else if (focus == F_PREVIEW) handle_preview(k);
        else {
            unsigned before = editor().revision();
            editor().handle(k);
            if (show_preview && editor().html_file() && editor().revision() != before) refresh_preview();
        }
    }
    return 0;
}
