// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace exfat_stream {
inline uint64_t initialized_read(uint64_t offset, uint64_t length, uint64_t initialized) {
    if (offset >= initialized) return 0;
    uint64_t available = initialized - offset;
    return length < available ? length : available;
}

// Count a FAT chain with a strict cluster budget and constant-space cycle
// detection (Brent). Only the exFAT end-of-chain marker terminates a chain.
// A failed FAT read must be represented by an invalid cluster, not EOC.
template<class Next>
bool chain_count(uint32_t first, uint32_t clusters, uint64_t budget, Next next, uint64_t& count) {
    count = 0;
    if (budget > clusters) budget = clusters;
    auto valid = [clusters](uint32_t c) { return c >= 2 && uint64_t(c) < uint64_t(clusters) + 2; };
    uint32_t current = first, anchor = first;
    uint64_t power = 1, distance = 0;
    while (valid(current) && count < budget) {
        ++count;
        uint32_t following = next(current);
        if (following == 0xffffffffu) return true;
        if (!valid(following) || following == anchor) return false;
        ++distance;
        if (distance == power) {
            anchor = following;
            power *= 2;
            distance = 0;
        }
        current = following;
    }
    return false;
}
}
