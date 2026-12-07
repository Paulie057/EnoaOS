// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "http.h"
#include "stream.h"
#include "tls.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../version.h"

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

}
