// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace crypto {

struct Sha256 {
    uint32_t h[8];
    uint8_t  buf[64];
    uint64_t len;
    size_t   used;
    Sha256();
    void update(const void* data, size_t n);
    void final(uint8_t out[32]);
};

void sha256(const void* data, size_t n, uint8_t out[32]);
void to_hex(const uint8_t* bytes, size_t n, char* out);       // out: 2n+1 chars
bool ct_equal(const void* a, const void* b, size_t n);         // constant time

void random_bytes(void* out, size_t n);
uint32_t crc32(const void* data, size_t n, uint32_t crc = 0);   // IEEE 802.3 (GPT, zip)                        // RDRAND if present, else TSC mix
}
