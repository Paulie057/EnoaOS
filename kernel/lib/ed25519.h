// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

// SHA-512 (FIPS 180-4) and Ed25519 signature verification (RFC 8032).
// Freestanding: no allocation, no floating point. Verification only - the
// signing key never exists on an EnoaOS machine.
namespace crypto {

struct Sha512 {
    uint64_t h[8];
    uint8_t  buf[128];
    uint64_t len;
    size_t   used;
    Sha512();
    void update(const void* data, size_t n);
    void final(uint8_t out[64]);
};

void sha512(const void* data, size_t n, uint8_t out[64]);

// true if `sig` is a valid Ed25519 signature of `msg` under `public_key`
bool ed25519_verify(const uint8_t sig[64], const void* msg, size_t len, const uint8_t public_key[32]);
}
