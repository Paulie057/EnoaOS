// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "web.h"

// Minimal HTTP/1.0 client over TCP or TLS (http:// and https://).
namespace http {

// Sends one request and reads the raw response (status line, headers, body)
// into out (at most max-1 bytes, NUL-terminated). false + error text on failure.
bool exchange(const char* method, const web::Address& addr, const char* content_type,
              const void* body, size_t body_len, char* out, size_t max, size_t* got,
              char* error, size_t error_size);

struct Download {
    int      status;
    uint64_t bytes;            // body bytes written
    uint8_t  sha256[32];
};

// GET url and stream the body into a file (created/truncated). Follows up to
// three redirects to https:// URLs. Fails if the body exceeds max bytes.
bool download(const char* url, const char* path, uint64_t max, Download* out,
              char* error, size_t error_size, void (*progress)(uint64_t done, uint64_t total) = nullptr);

// Splits a raw response; body points into raw.
bool parse(char* raw, size_t len, int* status, char** body, size_t* body_len);
}
