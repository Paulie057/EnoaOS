// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "crypto.h"
#include "string.h"
#include "../arch/x86_64/cpu.h"

namespace {

const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

inline uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

void block(uint32_t h[8], const uint8_t* p) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = hh + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

bool has_rdrand() {
    uint32_t a, b, c, d;
    cpu::cpuid(1, a, b, c, d);
    return c & (1u << 30);
}

}

namespace crypto {

Sha256::Sha256() : h{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19},
                   buf{}, len(0), used(0) {}

void Sha256::update(const void* data, size_t n) {
    auto* p = (const uint8_t*)data;
    len += n;
    while (n) {
        size_t take = 64 - used < n ? 64 - used : n;
        memcpy(buf + used, p, take);
        used += take; p += take; n -= take;
        if (used == 64) { block(h, buf); used = 0; }
    }
}

void Sha256::final(uint8_t out[32]) {
    uint64_t bits = len * 8;
    uint8_t pad = 0x80;
    update(&pad, 1);
    uint8_t zero = 0;
    while (used != 56) update(&zero, 1);
    uint8_t lb[8];
    for (int i = 0; i < 8; i++) lb[i] = (uint8_t)(bits >> (56 - i * 8));
    update(lb, 8);
    for (int i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)(h[i] >> 24); out[i * 4 + 1] = (uint8_t)(h[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(h[i] >> 8); out[i * 4 + 3] = (uint8_t)h[i];
    }
}

void sha256(const void* data, size_t n, uint8_t out[32]) { Sha256 s; s.update(data, n); s.final(out); }

void to_hex(const uint8_t* b, size_t n, char* out) {
    for (size_t i = 0; i < n; i++) { out[i * 2] = "0123456789abcdef"[b[i] >> 4]; out[i * 2 + 1] = "0123456789abcdef"[b[i] & 15]; }
    out[n * 2] = 0;
}

bool ct_equal(const void* a, const void* b, size_t n) {
    uint8_t d = 0;
    for (size_t i = 0; i < n; i++) d |= ((const uint8_t*)a)[i] ^ ((const uint8_t*)b)[i];
    return d == 0;
}

void random_bytes(void* out, size_t n) {
    static uint64_t counter;
    bool rd = has_rdrand();
    auto* p = (uint8_t*)out;
    while (n) {
        uint64_t v = 0;
        bool got = false;
        if (rd) for (int t = 0; t < 10 && !got; t++) { uint8_t ok; asm volatile("rdrand %0; setc %1" : "=r"(v), "=qm"(ok)); got = ok; }
        // always mix in TSC jitter + a counter through SHA-256
        struct { uint64_t v, tsc, c; } seed{v, cpu::rdtsc(), ++counter};
        uint8_t h[32];
        sha256(&seed, sizeof(seed), h);
        size_t take = n < 32 ? n : 32;
        memcpy(p, h, take);
        p += take; n -= take;
    }
}

uint32_t crc32(const void* data, size_t n, uint32_t crc) {
    auto* p = (const uint8_t*)data;
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

}
