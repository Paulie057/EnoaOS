// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "stream.h"

// TLS 1.2 client (BearSSL) with certificate validation against
//   /system/ssl/ca-bundle.pem  (root CAs, shipped and updated with EnoaOS)
//   /etc/ssl/extra-ca.pem      (local additions: company CAs or pinned server certificates)
namespace tls {

struct Conn;

Conn* connect(const char* host, uint16_t port, uint32_t timeout_ms, char* error, size_t error_size, net::Err* code = nullptr);
long  write(Conn* c, const void* data, size_t len);     // sends and flushes; -1 on error
long  read(Conn* c, void* buf, size_t len);             // 0 = closed, -1 = error
void  close(Conn* c);

int   trust_anchors();                                  // loaded root/pinned certificates
void  reload_trust();                                   // re-read the PEM files
}
