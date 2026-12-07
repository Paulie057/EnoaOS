// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "http.h"
#include "stream.h"
#include "tls.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../version.h"
#include "../fs/vfs.h"
#include "../lib/crypto.h"
#include "../mm/heap.h"

namespace {
constexpr uint32_t TIMEOUT = 15000;
}

namespace http {

bool exchange(const char* method, const web::Address& a, const char* content_type,
              const void* body, size_t body_len, char* out, size_t max, size_t* got,
              char* error, size_t error_size) {
    *got = 0;
    char head[768], authority[144];
    unsigned default_port = a.tls ? 443 : 80;
    if (a.port == default_port) ksnprintf(authority, sizeof(authority), "%s", a.host);
    else ksnprintf(authority, sizeof(authority), "%s:%u", a.host, a.port);
    int n = ksnprintf(head, sizeof(head),
        "%s %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: EnoaOS/%s\r\nConnection: close\r\n"
        "Accept: text/html, text/plain, application/json\r\n",
        method, a.path, authority, ENOA_VERSION);
    if (body) n += ksnprintf(head + n, sizeof(head) - n, "Content-Type: %s\r\nContent-Length: %lu\r\n",
                             content_type ? content_type : "application/octet-stream", (uint64_t)body_len);
    n += ksnprintf(head + n, sizeof(head) - n, "\r\n");
    if (n >= (int)sizeof(head)) { ksnprintf(error, error_size, "pozadavek je prilis dlouhy"); return false; }

    tls::Conn* tc = nullptr;
    net::Stream* st = nullptr;
    if (a.tls) {
        tc = tls::connect(a.host, (uint16_t)a.port, TIMEOUT, error, error_size);
        if (!tc) return false;
    } else {
        const char* why = nullptr;
        st = net::connect(a.host, (uint16_t)a.port, TIMEOUT, &why);
        if (!st) { ksnprintf(error, error_size, "%s", why ? why : "spojeni selhalo"); return false; }
    }
    auto send_all = [&](const void* p, size_t len) {
        return a.tls ? tls::write(tc, p, len) == (long)len : net::send(st, p, len, TIMEOUT) == (long)len;
    };
    bool ok = send_all(head, (size_t)n) && (!body || !body_len || send_all(body, body_len));
    if (!ok) ksnprintf(error, error_size, "pozadavek se nepodarilo odeslat");
    while (ok) {
        if (*got + 1 >= max) { ksnprintf(error, error_size, "odpoved prekrocila limit %lu B", (uint64_t)max - 1); ok = false; break; }
        long r = a.tls ? tls::read(tc, out + *got, max - 1 - *got) : net::recv(st, out + *got, max - 1 - *got, TIMEOUT);
        if (r == 0) break;
        if (r < 0) { ksnprintf(error, error_size, "prijem odpovedi selhal"); ok = false; break; }
        *got += (size_t)r;
    }
    out[*got] = 0;
    if (a.tls) tls::close(tc); else net::close(st);
    return ok;
}

bool parse(char* raw, size_t len, int* status, char** body, size_t* body_len) {
    if (len < 12 || strncmp(raw, "HTTP/1.", 7) || raw[8] != ' ') return false;
    *status = (raw[9] - '0') * 100 + (raw[10] - '0') * 10 + (raw[11] - '0');
    for (size_t i = 0; i + 3 < len; i++)
        if (raw[i] == '\r' && raw[i + 1] == '\n' && raw[i + 2] == '\r' && raw[i + 3] == '\n') {
            *body = raw + i + 4;
            *body_len = len - i - 4;
            return true;
        }
    return false;
}

namespace {

struct Conn {
    bool tls;
    tls::Conn* t;
    net::Stream* s;
    bool open(const web::Address& a, char* error, size_t size) {
        tls = a.tls; t = nullptr; s = nullptr;
        if (tls) return (t = tls::connect(a.host, (uint16_t)a.port, TIMEOUT, error, size)) != nullptr;
        const char* why = nullptr;
        s = net::connect(a.host, (uint16_t)a.port, TIMEOUT, &why);
        if (!s) ksnprintf(error, size, "%s", why ? why : "spojeni selhalo");
        return s != nullptr;
    }
    bool send(const void* p, size_t n) { return tls ? tls::write(t, p, n) == (long)n : net::send(s, p, n, TIMEOUT) == (long)n; }
    long recv(void* p, size_t n) { return tls ? tls::read(t, p, n) : net::recv(s, p, n, TIMEOUT); }
    void close() { if (tls) tls::close(t); else net::close(s); }
};

bool header_value(const char* head, const char* name, char* out, size_t size) {
    size_t nl = strlen(name);
    for (const char* line = head; *line;) {
        const char* end = line; while (*end && *end != '\r') end++;
        bool match = (size_t)(end - line) > nl && line[nl] == ':';
        for (size_t i = 0; match && i < nl; i++) {
            char a = line[i], b = name[i];
            if (a >= 'A' && a <= 'Z') a += 32;
            if (b >= 'A' && b <= 'Z') b += 32;
            if (a != b) match = false;
        }
        if (match) {
            const char* v = line + nl + 1; while (*v == ' ' || *v == '\t') v++;
            size_t k = 0; while (v < end && k + 1 < size) out[k++] = *v++;
            out[k] = 0;
            return true;
        }
        line = *end ? end + 2 : end;
    }
    return false;
}

}

bool download(const char* url_in, const char* path, uint64_t max, Download* out,
              char* error, size_t error_size, void (*progress)(uint64_t, uint64_t)) {
    char url[web::url_size];
    ksnprintf(url, sizeof(url), "%s", url_in);
    memset(out, 0, sizeof(*out));
    if (error_size) error[0] = 0;
    constexpr size_t HEAD = 8192, CHUNK = 16384;
    char* head = (char*)kmalloc(HEAD + CHUNK);
    uint8_t* chunk = (uint8_t*)head + HEAD;
    bool ok = false;

    for (int hop = 0; hop < 4 && !ok; hop++) {
        web::Address a{};
        if (!web::parse(url, a)) { ksnprintf(error, error_size, "neplatna adresa: %s", url); break; }
        Conn c;
        if (!c.open(a, error, error_size)) break;
        char req[512], authority[144];
        if (a.port == (a.tls ? 443u : 80u)) ksnprintf(authority, sizeof(authority), "%s", a.host);
        else ksnprintf(authority, sizeof(authority), "%s:%u", a.host, a.port);
        int n = ksnprintf(req, sizeof(req), "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: EnoaOS/%s\r\nConnection: close\r\n\r\n",
                          a.path, authority, ENOA_VERSION);
        if (n >= (int)sizeof(req) || !c.send(req, (size_t)n)) { ksnprintf(error, error_size, "pozadavek se nepodarilo odeslat"); c.close(); break; }

        // headers
        size_t got = 0, end = 0;
        while (!end) {
            if (got + 1 >= HEAD) { ksnprintf(error, error_size, "hlavicky odpovedi jsou prilis dlouhe"); break; }
            long r = c.recv(head + got, HEAD - 1 - got);
            if (r <= 0) { ksnprintf(error, error_size, "server ukoncil spojeni pred odpovedi"); break; }
            got += (size_t)r; head[got] = 0;
            for (size_t i = 0; i + 3 < got; i++)
                if (head[i] == '\r' && head[i + 1] == '\n' && head[i + 2] == '\r' && head[i + 3] == '\n') { end = i + 4; break; }
        }
        if (!end) { c.close(); break; }
        if (strncmp(head, "HTTP/1.", 7) || got < 12) { ksnprintf(error, error_size, "neplatna odpoved HTTP"); c.close(); break; }
        int status = (head[9] - '0') * 100 + (head[10] - '0') * 10 + (head[11] - '0');
        out->status = status;
        char saved = head[end]; head[end] = 0;
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            char loc[web::url_size];
            bool has = header_value(head, "location", loc, sizeof(loc));
            c.close();
            if (!has || strncmp(loc, "https://", 8)) { ksnprintf(error, error_size, "neplatne presmerovani"); break; }
            ksnprintf(url, sizeof(url), "%s", loc);
            continue;
        }
        if (status != 200) { ksnprintf(error, error_size, "server vratil HTTP %d", status); c.close(); break; }
        uint64_t length = 0;
        char cl[24];
        bool has_length = header_value(head, "content-length", cl, sizeof(cl));
        for (const char* p = cl; has_length && *p >= '0' && *p <= '9'; p++) length = length * 10 + (uint64_t)(*p - '0');
        char te[32];
        if (header_value(head, "transfer-encoding", te, sizeof(te)) && strcmp(te, "identity")) {
            ksnprintf(error, error_size, "kodovani prenosu %s neni podporovano", te); c.close(); break;
        }
        head[end] = saved;
        if (has_length && length > max) { ksnprintf(error, error_size, "soubor je prilis velky (%lu B)", length); c.close(); break; }

        int ferr = 0;
        vfs::File* f = vfs::open(path, vfs::O_WRITE | vfs::O_CREATE | vfs::O_TRUNC, &ferr);
        if (!f) { ksnprintf(error, error_size, "nelze zapsat %s: %s", path, vfs::strerror(ferr)); c.close(); break; }
        crypto::Sha256 h;
        bool wok = true;
        // FAT32 appends cost a chain walk + metadata write each, so batch the disk writes
        constexpr size_t BATCH = 64 * 1024;
        uint8_t* batch = (uint8_t*)kmalloc(BATCH);
        size_t pending = 0;
        auto flush = [&]() {
            if (wok && pending && vfs::write(f, batch, pending) != (int64_t)pending) { ksnprintf(error, error_size, "zapis na disk selhal"); wok = false; }
            pending = 0;
        };
        auto put = [&](const void* p, size_t len) {
            if (!len || !wok) return;
            if (out->bytes + len > max) { ksnprintf(error, error_size, "soubor prekrocil limit %lu B", max); wok = false; return; }
            h.update(p, len);
            out->bytes += len;
            for (size_t done = 0; done < len && wok;) {
                size_t n = BATCH - pending < len - done ? BATCH - pending : len - done;
                memcpy(batch + pending, (const uint8_t*)p + done, n);
                pending += n; done += n;
                if (pending == BATCH) flush();
            }
            if (progress) progress(out->bytes, length);
        };
        put(head + end, got - end);
        while (wok) {
            long r = c.recv(chunk, CHUNK);
            if (r == 0) break;
            if (r < 0) { ksnprintf(error, error_size, "prenos byl prerusen"); wok = false; break; }
            put(chunk, (size_t)r);
        }
        flush();
        kfree(batch);
        vfs::close(f);
        c.close();
        if (wok && has_length && out->bytes != length) { ksnprintf(error, error_size, "neuplny soubor (%lu z %lu B)", out->bytes, length); wok = false; }
        if (!wok) { vfs::unlink(path); break; }
        h.final(out->sha256);
        ok = true;
    }
    kfree(head);
    if (!ok && !error[0]) ksnprintf(error, error_size, "prilis mnoho presmerovani");
    return ok;
}

}
