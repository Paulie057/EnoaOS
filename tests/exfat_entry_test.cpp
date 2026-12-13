// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/exfat_entry.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace exfat_entry;
    uint8_t entries[96]{};
    entries[0] = 0x85; entries[1] = 2;
    entries[32] = 0xc0; entries[35] = 5; entries[64] = 0xc1;
    auto seal = [&] {
        auto sum = checksum(entries, 3);
        entries[2] = uint8_t(sum); entries[3] = uint8_t(sum >> 8);
    };
    seal();
    assert(layout(entries, 3));
    entries[66] ^= 1; assert(!layout(entries, 3)); seal(); assert(layout(entries, 3));
    entries[35] = 0; seal(); assert(!layout(entries, 3));
    entries[35] = 16; seal(); assert(!layout(entries, 3));
    entries[35] = 5; entries[64] = 0xc2; seal(); assert(!layout(entries, 3));
    assert(!layout(entries, 2)); assert(!layout(entries, 20));
    assert(extent(2, 4096, 4096, 10, 12, 3, false));
    assert(extent(11, 4096, 4096, 10, 12, 3, false));
    assert(!extent(11, 4097, 4097, 10, 12, 3, false));
    assert(extent(11, 8192, 8192, 10, 12, 1, false));
    assert(!extent(12, 1, 1, 10, 12, 1, false));
    assert(!extent(2, 1, 2, 10, 12, 1, false));
    assert(!extent(2, UINT64_MAX, 0, 10, 12, 1, false));
    assert(extent(0, 0, 0, 10, 12, 1, false));
    assert(!extent(2, 0, 0, 10, 12, 1, false));
    assert(!extent(0, 0, 0, 10, 12, 1, true));
    assert(!extent(2, 4095, 4095, 10, 12, 1, true));
    assert(!extent(2, 4096, 1, 10, 12, 1, true));
    assert(!extent(2, 4096, 4096, 10, 12, 5, false));
    assert(!extent(2, 4096, 4096, 10, 32, 1, false));
    std::puts("exFAT entry validation passed");
}
