// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Lookup of top-level members in a small, flat JSON object (server replies,
// channel.json). Not a general parser: nested objects are skipped by key name.
namespace json {
bool get_string(const char* text, const char* key, char* out, size_t size);
bool get_u64(const char* text, const char* key, uint64_t* out);
bool get_bool(const char* text, const char* key, bool* out);
}
