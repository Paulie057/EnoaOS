// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// fetch - download a URL over HTTP or HTTPS with the socket system calls.
//   usage: fetch [-i] URL [FILE]     -i prints the response headers
#include "lib/enoa.h"
using namespace enoa;

namespace {

struct Url { bool tls; char host[128]; uint16_t port; char path[512]; };

bool parse(const char* u, Url& out) {
    if (!strncmp(u, "https://", 8)) { out.tls = true; u += 8; out.port = 443; }
    else if (!strncmp(u, "http://", 7)) { out.tls = false; u += 7; out.port = 80; }
    else return false;
    int n = 0;
    while (*u && *u != '/' && *u != ':' && n < 127) out.host[n++] = *u++;
    out.host[n] = 0;
    if (!n) return false;
    if (*u == ':') {
        u++; long p = 0;
        while (*u >= '0' && *u <= '9') p = p * 10 + (*u++ - '0');
        if (p <= 0 || p > 65535) return false;
        out.port = (uint16_t)p;
    }
    n = 0;
    if (*u != '/') out.path[n++] = '/';
    while (*u && n < 511) out.path[n++] = *u++;
    out.path[n] = 0;
    return *u == 0;
}

int append(char* buf, int at, int cap, const char* s) { while (*s && at < cap - 1) buf[at++] = *s++; buf[at] = 0; return at; }

}

int main() {
    char argv[3][512]; int argc = 0;
    for (const char* a = args(); *a && argc < 3;) {
        while (*a == ' ') a++;
        if (!*a) break;
        int n = 0; while (*a && *a != ' ' && n < 511) argv[argc][n++] = *a++;
        argv[argc++][n] = 0;
    }
    bool headers = argc && !strcmp(argv[0], "-i");
    int first = headers ? 1 : 0;
    Url url;
    if (argc - first < 1 || !parse(argv[first], url)) { print("pouziti: fetch [-i] http(s)://server[:port]/cesta [SOUBOR]\n"); return 2; }
    const char* file = argc - first > 1 ? argv[first + 1] : nullptr;

    int fd = connect(url.host, url.port, url.tls ? sys::NET_TLS : 0);
    if (fd < 0) { printf("fetch: %s: %s\n", url.host, error_text(fd)); return 1; }
    char req[900]; int n = 0;
    n = append(req, n, sizeof(req), "GET "); n = append(req, n, sizeof(req), url.path);
    n = append(req, n, sizeof(req), " HTTP/1.0\r\nHost: "); n = append(req, n, sizeof(req), url.host);
    n = append(req, n, sizeof(req), "\r\nUser-Agent: EnoaOS-fetch\r\nConnection: close\r\n\r\n");
    long w = write_all(fd, req, (size_t)n);
    if (w < 0) { printf("fetch: %s\n", error_text(w)); close(fd); return 1; }

    static char buf[16384];
    char head[4096]; int hlen = 0; bool body = false; int status = 0;
    int out = 1;
    uint64_t total = 0;
    for (;;) {
        long r = read(fd, buf, sizeof(buf));
        if (r == 0) break;
        if (r < 0) { printf("\nfetch: %s\n", error_text(r)); close(fd); if (out > 2) close(out); return 1; }
        long off = 0;
        while (!body && off < r) {                         // collect headers up to the blank line
            if (hlen < (int)sizeof(head) - 1) head[hlen++] = buf[off];
            off++;
            if (hlen >= 4 && !strncmp(head + hlen - 4, "\r\n\r\n", 4)) {
                head[hlen] = 0; body = true;
                if (hlen > 12 && !strncmp(head, "HTTP/1.", 7)) status = (head[9] - '0') * 100 + (head[10] - '0') * 10 + (head[11] - '0');
                if (headers) write(1, head, (size_t)hlen);
                if (status != 200) {
                    int e = 0; while (e < hlen && head[e] != '\r') e++;
                    head[e] = 0;
                    printf("fetch: server odpovedel %s\n", head);
                    close(fd); return 1;
                }
                if (file) {
                    out = open(file, sys::O_WRITE | sys::O_CREATE | sys::O_TRUNC);
                    if (out < 0) { printf("fetch: %s: %s\n", file, error_text(out)); close(fd); return 1; }
                }
            } else if (hlen >= (int)sizeof(head) - 1) { print("fetch: hlavicky jsou prilis dlouhe\n"); close(fd); return 1; }
        }
        if (body && off < r) {
            long wr = write_all(out, buf + off, (size_t)(r - off));
            if (wr < 0) { printf("fetch: zapis selhal: %s\n", error_text(wr)); close(fd); if (out > 2) close(out); return 1; }
            total += (uint64_t)(r - off);
        }
    }
    close(fd);
    if (!body) { print("fetch: server neposlal platnou odpoved\n"); return 1; }
    if (out > 2) { close(out); printf("ulozeno %lu B do %s\n", total, file); }
    return 0;
}
