// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Blocking TCP connections on top of lwIP for kernel threads (HTTP, TLS).
// Host names are looked up in /etc/hosts first, then through DNS.
namespace net {

struct Stream;

Stream* connect(const char* host, uint16_t port, uint32_t timeout_ms, const char** error);
long    send(Stream* s, const void* data, size_t len, uint32_t timeout_ms);   // bytes sent or -1
long    recv(Stream* s, void* buf, size_t len, uint32_t timeout_ms);          // bytes, 0 = closed by peer, -1 error/timeout
void    close(Stream* s);
bool    online();                                                             // link up and an IPv4 address
}
