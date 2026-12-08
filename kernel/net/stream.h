// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Blocking TCP connections on top of lwIP for kernel threads (HTTP, TLS).
// Host names are looked up in /etc/hosts first, then through DNS.
namespace net {

struct Stream;
struct Listener;
Listener* listen_local(uint16_t port);
Stream* take_pending(Listener* l);
void close_listener(Listener* l);

enum Err { OK = 0, DOWN, DNS, REFUSED, TIMEOUT, RESET, NOMEM, TLS };

Stream* connect(const char* host, uint16_t port, uint32_t timeout_ms, const char** error, Err* code = nullptr);
long    send(Stream* s, const void* data, size_t len, uint32_t timeout_ms);   // bytes sent or -1
long    recv(Stream* s, void* buf, size_t len, uint32_t timeout_ms);          // bytes, 0 = closed by peer, -1 error, -2 timeout
// /etc/hosts, a dotted address or DNS; ip in network order (a.b.c.d -> ip[0..3])
bool    resolve(const char* host, uint8_t ip[4], uint32_t timeout_ms, const char** error, Err* code = nullptr);
void    close(Stream* s);
bool    online();                                                             // link up and an IPv4 address
}
