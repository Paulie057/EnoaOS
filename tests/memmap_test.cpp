// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Host test of EnoaBoot's memory map conversion: a firmware map far larger
// than the loader's former fixed buffer (8 pages = 1365 regions) is handed
// over completely, merging only neighbours of the same type.
#include "../boot/memmap.h"
#include <cstdio>
#include <vector>

static int failures;
static void expect(const char* name, bool ok) { std::printf("  %s %s\n", ok ? "ok  " : "FAIL", name); failures += !ok; }

int main() {
    for (uint64_t dsize : {40ULL, 48ULL}) {                  // UEFI descriptor sizes seen in firmware
        const int N = 5000;
        std::vector<uint8_t> buf(N * dsize + 32 * dsize);
        uint64_t addr = 0x100000;
        for (int i = 0; i < N; i++) {
            auto* d = (memmap::Desc*)(buf.data() + i * dsize);
            d->type = i % 2 ? 7 : 3;                           // alternate: never mergeable
            d->phys = addr; d->pages = 1 + i % 3;
            addr += d->pages * 4096 + (i % 5 == 0 ? 4096 : 0); // some gaps
        }
        uint64_t cap = memmap::capacity(buf.size(), dsize);
        std::vector<enoa::MemRegion> out(cap);
        auto conv = [](uint32_t t) { return t == 7 ? 1u : 4u; };
        uint64_t n = memmap::convert(buf.data(), N * dsize, dsize, out.data(), cap, conv);
        char label[120];
        std::snprintf(label, sizeof label, "dsize %llu: %d descriptors -> %llu regions (old buffer held 1365)", (unsigned long long)dsize, N, (unsigned long long)n);
        expect(label, n == (uint64_t)N);
        uint64_t total = 0; for (uint64_t i = 0; i < n; i++) total += out[i].length;
        uint64_t want = 0; for (int i = 0; i < N; i++) want += (1 + i % 3) * 4096ULL;
        expect("no memory lost in the conversion", total == want);

        // contiguous same-type descriptors merge
        std::vector<uint8_t> m(3 * dsize);
        for (int i = 0; i < 3; i++) { auto* d = (memmap::Desc*)(m.data() + i * dsize); d->type = 7; d->phys = 0x1000 * (1 + i); d->pages = 1; }
        enoa::MemRegion o[4];
        expect("adjacent usable descriptors merge into one region", memmap::convert(m.data(), m.size(), dsize, o, 4, conv) == 1 && o[0].length == 3 * 4096);
        expect("a too small output buffer is reported, never truncated", memmap::convert(buf.data(), N * dsize, dsize, out.data(), 100, conv) == ~0ULL);
    }
    if (failures) { std::printf("%d failures\n", failures); return 1; }
    std::puts("PASS: memory map conversion");
    return 0;
}
