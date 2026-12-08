// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "socket.h"
#include "stream.h"
#include "tls.h"
#include "../../common/syscalls.h"
#include "../sched/timer.h"
#include "../sched/sched.h"

namespace net {

struct Socket {
    bool         tls;
    Stream*      stream;
    tls::Conn*   conn;
    Listener* listener;
};

namespace {
constexpr uint32_t IO_TIMEOUT = 30000;
}

int error_code(int err) {
    switch (err) {
    case DOWN:    return sys::E_NETDOWN;
    case DNS:     return sys::E_NOHOST;
    case REFUSED: return sys::E_CONNREFUSED;
    case TIMEOUT: return sys::E_TIMEDOUT;
    case RESET:   return sys::E_CONNRESET;
    case NOMEM:   return sys::E_NOMEM;
    case TLS:     return sys::E_TLS;
    default:      return sys::E_IO;
    }
}

long socket_connect(const char* host, uint16_t port, bool use_tls, uint32_t timeout_ms, Socket** out) {
    if (!timeout_ms || timeout_ms > 60000) timeout_ms = 15000;
    Err code = OK;
    auto* s = new Socket{use_tls, nullptr, nullptr, nullptr};
    if (use_tls) {
        char why[96];
        s->conn = tls::connect(host, port, timeout_ms, why, sizeof(why), &code);
        if (!s->conn) { delete s; return error_code(code); }
    } else {
        const char* why;
        s->stream = connect(host, port, timeout_ms, &why, &code);
        if (!s->stream) { delete s; return error_code(code); }
    }
    *out = s;
    return 0;
}

long socket_listen(uint16_t port, Socket** out) {
    auto* l = listen_local(port);
    if (!l) return sys::E_IO;
    *out = new Socket{false, nullptr, nullptr, l};
    return 0;
}

long socket_accept(Socket* s, Socket** out, volatile bool* cancel) {
    if (!s || !s->listener) return sys::E_BADF;
    while (!*cancel) {
        if (auto* stream = take_pending(s->listener)) {
            *out = new Socket{false, stream, nullptr, nullptr};
            return 0;
        }
        sched::sleep_ms(5);
    }
    return sys::E_INTR;
}

long socket_read(Socket* s, void* buf, size_t len, volatile bool* cancel) {
    if (s->listener) return sys::E_BADF;
    if (s->tls) {
        long n = tls::read(s->conn, buf, len);   // the TLS layer waits up to its connect timeout
        return n < 0 ? sys::E_IO : n;
    }
    uint64_t deadline = timer::uptime_ms() + IO_TIMEOUT;
    for (;;) {
        long n = recv(s->stream, buf, len, 250);  // short slices so Ctrl+C is noticed
        if (n >= 0) return n;
        if (n == -1) return sys::E_CONNRESET;
        if (cancel && *cancel) return sys::E_INTR;
        if (timer::uptime_ms() >= deadline) return sys::E_TIMEDOUT;
    }
}

long socket_write(Socket* s, const void* buf, size_t len) {
    if (s->listener) return sys::E_BADF;
    long n = s->tls ? tls::write(s->conn, buf, len) : send(s->stream, buf, len, IO_TIMEOUT);
    return n < 0 ? sys::E_CONNRESET : n;
}

void socket_close(Socket* s) {
    if (!s) return;
    if (s->listener) close_listener(s->listener);
    else if (s->tls) tls::close(s->conn); else close(s->stream);
    delete s;
}

}
