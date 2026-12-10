// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// preview - local web server for project previews.
//   preview DIR [PORT]     serves the folder DIR (index.html for "/")
//   preview FILE [PORT]    serves FILE at "/" and its folder for the rest
// Listens on 127.0.0.1 only (default port 8080). Names listed in
// /etc/studio.domains resolve to this machine, so http://muj-projekt.cz:8080/
// works offline. Files are read on every request: save and reload.
#include "lib/enoa.h"

using namespace enoa;

namespace {

char root[200];            // folder being served, no trailing slash
char index_file[200];      // file served for "/" (empty = index.html / index.htm)
bool quiet;                // -q: no request log (Enoa Studio runs it in the background)
char root_header[260];     // X-Enoa-Root, so Studio can tell which project owns a port

struct Mime { const char* ext; const char* type; };
const Mime MIMES[] = {
    {".html", "text/html; charset=utf-8"}, {".htm", "text/html; charset=utf-8"},
    {".css", "text/css; charset=utf-8"}, {".js", "text/javascript; charset=utf-8"},
    {".mjs", "text/javascript; charset=utf-8"}, {".json", "application/json"},
    {".svg", "image/svg+xml"}, {".png", "image/png"}, {".jpg", "image/jpeg"}, {".jpeg", "image/jpeg"},
    {".gif", "image/gif"}, {".webp", "image/webp"}, {".ico", "image/x-icon"}, {".bmp", "image/bmp"},
    {".txt", "text/plain; charset=utf-8"}, {".md", "text/markdown; charset=utf-8"}, {".xml", "application/xml"},
    {".wasm", "application/wasm"}, {".woff", "font/woff"}, {".woff2", "font/woff2"}, {".ttf", "font/ttf"},
    {".mp3", "audio/mpeg"}, {".wav", "audio/wav"}, {".mp4", "video/mp4"}, {".pdf", "application/pdf"},
    {".lua", "text/plain; charset=utf-8"},
};

bool ends_with_ci(const char* s, const char* ext) {
    size_t n = strlen(s), m = strlen(ext);
    if (m > n) return false;
    for (size_t i = 0; i < m; i++) {
        char c = s[n - m + i]; if (c >= 'A' && c <= 'Z') c += 32;
        if (c != ext[i]) return false;
    }
    return true;
}
const char* mime_of(const char* path) {
    for (const auto& m : MIMES) if (ends_with_ci(path, m.ext)) return m.type;
    return "application/octet-stream";
}

int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

// URL path -> decoded, without query; false if it escapes the root
bool decode_path(const char* in, char* out, size_t max) {
    size_t n = 0;
    for (; *in && *in != '?' && *in != '#' && *in != ' '; in++) {
        char c = *in;
        if (c == '%' && hex(in[1]) >= 0 && hex(in[2]) >= 0) { c = (char)(hex(in[1]) * 16 + hex(in[2])); in += 2; }
        if (c == 0 || c == '\\' || n + 1 >= max) return false;
        out[n++] = c;
    }
    out[n] = 0;
    if (out[0] != '/') return false;
    for (size_t i = 0; i < n; i++)                         // no ".." path segment
        if (out[i] == '.' && out[i + 1] == '.' && (i == 0 || out[i - 1] == '/') && (out[i + 2] == '/' || !out[i + 2])) return false;
    return true;
}

bool headers_done(const char* r, int n) {
    for (int i = 1; i < n; i++)
        if (r[i] == '\n' && (r[i - 1] == '\n' || (i >= 3 && r[i - 1] == '\r' && r[i - 2] == '\n'))) return true;
    return false;
}

void respond_status(int fd, int code, const char* text, bool head, const char* extra = "") {
    char body[256], hdr[700];
    int bl = snprintf(body, sizeof body, "<!doctype html><meta charset=utf-8><title>%d</title>"
                      "<h1>%d %s</h1><p>EnoaOS preview</p>\n", code, code, text);
    int hl = snprintf(hdr, sizeof hdr, "HTTP/1.0 %d %s\r\nContent-Type: text/html; charset=utf-8\r\n"
                      "Content-Length: %d\r\nCache-Control: no-store\r\nConnection: close\r\n%s%s\r\n", code, text, bl, root_header, extra);
    write_all(fd, hdr, hl);
    if (!head) write_all(fd, body, bl);
}

bool is_dir(const char* path, uint64_t* size = nullptr) {
    sys::DirEntry e;
    if (stat(path, &e) < 0) return false;
    if (size) *size = e.size;
    return e.is_dir;
}
bool exists(const char* path, uint64_t* size) {
    sys::DirEntry e;
    if (stat(path, &e) < 0 || e.is_dir) return false;
    *size = e.size;
    return true;
}

void listing(int fd, const char* fs_path, const char* url, bool head) {
    char* page = (char*)malloc(65536);
    if (!page) { respond_status(fd, 500, "Internal Server Error", head); return; }
    int n = snprintf(page, 65536, "<!doctype html><meta charset=utf-8><title>%s</title>"
                     "<style>body{font:15px sans-serif;margin:2em}a{display:block;padding:2px 0}</style>"
                     "<h2>%s</h2>\n", url, url);
    if (strcmp(url, "/")) n += snprintf(page + n, 65536 - n, "<a href=\"../\">..</a>\n");
    sys::DirEntry e;
    for (uint64_t i = 0; readdir(fs_path, i, &e) >= 0 && n < 65000; i++)
        n += snprintf(page + n, 65536 - n, "<a href=\"%s%s\">%s%s</a>\n", e.name, e.is_dir ? "/" : "", e.name, e.is_dir ? "/" : "");
    char hdr[480];
    int hl = snprintf(hdr, sizeof hdr, "HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                      "Content-Length: %d\r\nCache-Control: no-store\r\nConnection: close\r\n%s\r\n", n, root_header);
    write_all(fd, hdr, hl);
    if (!head) write_all(fd, page, n);
    free(page);
}

int serve(int fd, char* req, int* bytes_out) {
    bool head = !strncmp(req, "HEAD ", 5);
    if (!head && strncmp(req, "GET ", 4)) { respond_status(fd, 405, "Method Not Allowed", false, "Allow: GET, HEAD\r\n"); return 405; }
    char url[200];
    if (!decode_path(req + (head ? 5 : 4), url, sizeof url)) { respond_status(fd, 400, "Bad Request", head); return 400; }

    char path[420];
    if (!strcmp(url, "/") && index_file[0]) snprintf(path, sizeof path, "%s", index_file);
    else snprintf(path, sizeof path, "%s%s", root, url);
    size_t pl = strlen(path);
    if (pl > 1 && path[pl - 1] == '/') path[--pl] = 0;

    uint64_t size = 0;
    if (is_dir(path)) {
        if (url[strlen(url) - 1] != '/') {                 // folder without slash: redirect so links resolve
            char loc[260]; snprintf(loc, sizeof loc, "Location: %s/\r\n", url);
            respond_status(fd, 301, "Moved Permanently", head, loc);
            return 301;
        }
        char idx[440];
        snprintf(idx, sizeof idx, "%s/index.html", path);
        if (!exists(idx, &size)) { snprintf(idx, sizeof idx, "%s/index.htm", path); if (!exists(idx, &size)) { snprintf(idx, sizeof idx, "%s/index.php", path); if (!exists(idx, &size)) { listing(fd, path, url, head); return 200; } } }
        memcpy(path, idx, strlen(idx) + 1);
    } else if (!exists(path, &size)) { respond_status(fd, 404, "Not Found", head); return 404; }

    if (ends_with_ci(path, ".php") || ends_with_ci(path, ".phtml")) {
        respond_status(fd, 501, "PHP runtime required", head);
        return 501;
    }
    int file = open(path);
    if (file < 0) { respond_status(fd, 404, "Not Found", head); return 404; }
    char hdr[560];
    int hl = snprintf(hdr, sizeof hdr, "HTTP/1.0 200 OK\r\nContent-Type: %s\r\nContent-Length: %lu\r\n"
                      "Cache-Control: no-store\r\nConnection: close\r\n%s\r\n", mime_of(path), (unsigned long)size, root_header);
    bool ok = write_all(fd, hdr, hl) == hl;
    if (ok && !head) {
        char buf[8192]; long n;
        while ((n = read(file, buf, sizeof buf)) > 0) { if (write_all(fd, buf, n) != n) break; *bytes_out += (int)n; }
    }
    close(file);
    return 200;
}

void handle(int fd) {
    char req[4096];
    int used = 0;
    for (;;) {
        if (used + 1 >= (int)sizeof req) { respond_status(fd, 431, "Request Header Fields Too Large", false); return; }
        long n = read(fd, req + used, sizeof req - 1 - used);
        if (n <= 0) return;
        used += (int)n; req[used] = 0;
        if (headers_done(req, used)) break;
    }
    int bytes = 0;
    int code = serve(fd, req, &bytes);
    char* eol = req; while (*eol && *eol != '\r' && *eol != '\n') eol++;
    *eol = 0;
    if (!quiet) printf("%d  %s  (%d B)\n", code, req, bytes);
}

} // namespace

int main() {
    const char* a = args();
    while (*a == ' ') a++;
    if (a[0] == '-' && a[1] == 'q' && (a[2] == ' ' || !a[2])) { quiet = true; a += 2; while (*a == ' ') a++; }
    int n = 0;
    while (a[n] && a[n] != ' ' && n < (int)sizeof(root) - 1) { root[n] = a[n]; n++; }
    root[n] = 0;
    int port = 8080;
    for (const char* p = a + n; *p; p++) if (*p >= '0' && *p <= '9') { port = 0; while (*p >= '0' && *p <= '9') port = port * 10 + (*p++ - '0'); break; }
    if (root[0] != '/' || port < 1 || port > 65535) { print("pouziti: preview [-q] /SLOZKA|/SOUBOR.html [PORT]\n"); return 1; }
    snprintf(root_header, sizeof root_header, "X-Enoa-Root: %s\r\n", root);
    while (n > 1 && root[n - 1] == '/') root[--n] = 0;
    if (!is_dir(root)) {                                    // a single file: its folder is the root
        uint64_t size;
        if (!exists(root, &size)) { printf("preview: %s neexistuje\n", root); return 1; }
        memcpy(index_file, root, n + 1);
        char* slash = root; for (char* p = root; *p; p++) if (*p == '/') slash = p;
        if (slash == root) root[1] = 0, root[0] = '/'; else *slash = 0;
        if (!strcmp(root, "/")) root[0] = 0;             // "/" + url must not double the slash
    } else if (!strcmp(root, "/")) root[0] = 0;
    int listener = net_listen(port);
    if (listener < 0) { printf("preview: port %d je obsazeny nebo nedostupny (%s)\n", port, error_text(listener)); return 1; }
    if (!quiet) printf("preview: %s na http://127.0.0.1:%d/ (domeny z /etc/studio.domains), Ctrl+C konec\n",
           index_file[0] ? index_file : (root[0] ? root : "/"), port);
    for (;;) {
        int client = net_accept(listener);
        if (client < 0) break;
        handle(client);
        close(client);
    }
    close(listener);
    return 0;
}
