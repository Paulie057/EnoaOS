// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/exfat_stream.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace exfat_stream;
    assert(initialized_read(0, 20, 10) == 10);
    assert(initialized_read(10, 20, 10) == 0);
    assert(initialized_read(8, 1, 10) == 1);
    assert(initialized_read(UINT64_MAX - 1, 2, UINT64_MAX) == 1);
    uint32_t fat[] = {0, 0, 4, 0xffffffffu, 3, 5, 7, 6, 0, 12};
    auto next = [&](uint32_t c) { assert(c < 10); return fat[c]; };
    uint64_t n = 0;
    assert(chain_count(2, 8, 3, next, n) && n == 3);
    assert(!chain_count(2, 8, 2, next, n));
    assert(!chain_count(5, 8, 8, next, n));
    assert(!chain_count(6, 8, 8, next, n));
    assert(!chain_count(8, 8, 8, next, n));
    assert(!chain_count(9, 8, 8, next, n));
    assert(!chain_count(0, 8, 8, next, n));
    assert(!chain_count(2, 8, 0, next, n));
    assert(chain_count(3, 8, 1, next, n) && n == 1);
    std::puts("exFAT stream integrity passed");
}
