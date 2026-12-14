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
// Copies the index-th object of the top-level array "key" into out (NUL-terminated),
// so the get_* calls above can read its members. false: no such element or too long.
bool array_object(const char* text, const char* key, size_t index, char* out, size_t size);
// Copies the top-level object member "key" into out, for reading nested objects.
bool get_object(const char* text, const char* key, char* out, size_t size);
// true when a top-level member "key" exists (any type)
bool has(const char* text, const char* key);
}
