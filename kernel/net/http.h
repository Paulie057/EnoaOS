// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include "web.h"

// Minimal HTTP/1.0 client over TCP or TLS (http:// and https://).
namespace http {

// Sends one request and reads the raw response (status line, headers, body)
// into out (at most max-1 bytes, NUL-terminated). false + error text on failure.
bool exchange(const char* method, const web::Address& addr, const char* content_type,
              const void* body, size_t body_len, char* out, size_t max, size_t* got,
              char* error, size_t error_size);

// Splits a raw response; body points into raw.
bool parse(char* raw, size_t len, int* status, char** body, size_t* body_len);
}
