// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// Converting the UEFI memory map into the kernel's MemRegion list. The
// output capacity is derived from the size of the firmware map buffer, so
// no entry can be dropped; tests/memmap_test.cpp runs this on the host.
#pragma once
#include <stdint.h>
#include "../common/bootinfo.h"

namespace memmap {

// UEFI descriptor prefix shared by every descriptor version.
struct Desc { uint32_t type, pad; uint64_t phys, virt, pages, attr; };

// Output entries needed for a firmware buffer of `bytes` with descriptors
// of `dsize` bytes: one per descriptor (merging only ever reduces it).
inline uint64_t capacity(uint64_t bytes, uint64_t dsize) { return dsize ? bytes / dsize + 1 : 0; }

// Converts `bytes` of descriptors; merges neighbours of the same type.
// Returns the number of entries, or ~0 if `cap` would be exceeded (cannot
// happen when cap == capacity(bytes, dsize)).
template <typename Convert>
uint64_t convert(const uint8_t* descs, uint64_t bytes, uint64_t dsize, enoa::MemRegion* out, uint64_t cap, Convert type_of) {
    uint64_t n = 0;
    for (uint64_t off = 0; dsize && off + sizeof(Desc) <= bytes; off += dsize) {
        const Desc* d = (const Desc*)(descs + off);
        uint32_t t = type_of(d->type);
        uint64_t base = d->phys, len = d->pages * 4096;
        if (n && out[n - 1].type == t && out[n - 1].base + out[n - 1].length == base) { out[n - 1].length += len; continue; }
        if (n == cap) return ~0ULL;
        out[n++] = enoa::MemRegion{base, len, t, 0};
    }
    return n;
}

} // namespace memmap
