// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace exfat_entry {
inline uint16_t checksum(const uint8_t* entries, uint32_t count) {
    uint16_t sum = 0;
    for (uint32_t i = 0; i < count * 32; ++i) {
        if (i == 2 || i == 3) continue;
        sum = uint16_t((sum >> 1) + ((sum & 1) ? 0x8000 : 0) + entries[i]);
    }
    return sum;
}

// This driver understands one stream entry followed only by name entries.
// Unsupported secondary layouts must not become partially parsed files.
inline bool layout(const uint8_t* entries, uint32_t count) {
    if (count < 3 || count > 19 || entries[0] != 0x85 ||
        uint32_t(entries[1]) + 1 != count || entries[32] != 0xc0) return false;
    const uint32_t length = entries[35];
    if (!length || count != 2 + (length + 14) / 15) return false;
    for (uint32_t i = 2; i < count; ++i)
        if (entries[i * 32] != 0xc1) return false;
    return checksum(entries, count) == uint16_t(entries[2] | (uint16_t(entries[3]) << 8));
}

inline bool extent(uint32_t first, uint64_t size, uint64_t initialized,
                   uint32_t clusters, uint8_t shift, uint8_t flags, bool directory) {
    if (shift < 9 || shift > 25 || !clusters ||
        (flags & ~3u) || !(flags & 1) || initialized > size) return false;
    const uint64_t cluster_bytes = 1ULL << shift;
    if (size > uint64_t(clusters) * cluster_bytes) return false;
    if (!size) return !directory && !first;
    if (first < 2 || uint64_t(first) >= uint64_t(clusters) + 2) return false;
    if (directory && (size != initialized || size % cluster_bytes ||
                      size > 256ULL * 1024 * 1024)) return false;
    const uint64_t needed = (size + cluster_bytes - 1) >> shift;
    if ((flags & 2) && needed > uint64_t(clusters) + 2 - first) return false;
    return true;
}
}
