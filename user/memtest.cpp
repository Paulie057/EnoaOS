// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// memtest - exercises malloc/free/realloc and checks every byte.
//   usage: memtest [rounds]
#include "lib/enoa.h"
using namespace enoa;

static uint64_t seed = 0x9E3779B97F4A7C15ULL;
static uint32_t rnd() { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return (uint32_t)seed; }

int main() {
    const char* a = args();
    int rounds = 0; while (*a >= '0' && *a <= '9') rounds = rounds * 10 + (*a++ - '0');
    if (!rounds) rounds = 200000;
    constexpr int SLOTS = 512;
    static uint8_t* ptr[SLOTS]; static uint32_t len[SLOTS]; static uint8_t tag[SLOTS];
    uint64_t t0 = uptime_ms(), peak = 0, live = 0;
    int errors = 0;
    for (int r = 0; r < rounds; r++) {
        int i = (int)(rnd() % SLOTS);
        if (ptr[i]) {                                        // verify, then free or realloc
            for (uint32_t k = 0; k < len[i]; k++) if (ptr[i][k] != (uint8_t)(tag[i] + k)) { errors++; break; }
            if (rnd() & 1) { free(ptr[i]); live -= len[i]; ptr[i] = nullptr; continue; }
            uint32_t n = rnd() % ((rnd() & 15) ? 512 : 200000) + 1;
            uint8_t* q = (uint8_t*)realloc(ptr[i], n);
            if (!q) { errors++; continue; }
            uint32_t keep = n < len[i] ? n : len[i];
            for (uint32_t k = 0; k < keep; k++) if (q[k] != (uint8_t)(tag[i] + k)) { errors++; break; }
            live += n; live -= len[i];
            ptr[i] = q; len[i] = n;
        } else {
            uint32_t n = rnd() % ((rnd() & 15) ? 512 : 200000) + 1;
            ptr[i] = (uint8_t*)((rnd() & 3) ? malloc(n) : calloc(n, 1));
            if (!ptr[i]) { errors++; continue; }
            if ((uint64_t)ptr[i] & 15) errors++;             // 16-byte alignment
            len[i] = n; live += n;
        }
        tag[i] = (uint8_t)rnd();
        for (uint32_t k = 0; k < len[i]; k++) ptr[i][k] = (uint8_t)(tag[i] + k);
        if (live > peak) peak = live;
    }
    for (auto& p : ptr) free(p);
    printf("memtest: %d operaci, spicka %lu KiB, %lu ms, chyb %d\n", rounds, peak >> 10, uptime_ms() - t0, errors);
    return errors ? 1 : 0;
}
