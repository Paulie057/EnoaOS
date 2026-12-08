// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Per-process TCP/TLS connections behind the READ/WRITE/CLOSE system calls.
namespace net {

struct Socket;

// Results are sys::E_* codes on failure (see common/syscalls.h).
long socket_listen(uint16_t port, Socket** out);
long socket_accept(Socket* s, Socket** out, volatile bool* cancel);
long    socket_connect(const char* host, uint16_t port, bool tls, uint32_t timeout_ms, Socket** out);
long    socket_read(Socket* s, void* buf, size_t len, volatile bool* cancel);   // 0 = closed by peer
long    socket_write(Socket* s, const void* buf, size_t len);
void    socket_close(Socket* s);
int     error_code(int err);                                                   // net::Err -> sys::E_*
}
