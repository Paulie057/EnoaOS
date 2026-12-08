// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "pmm.h"
#include "../lib/spinlock.h"
#include "../lib/string.h"
#include "../panic.h"

namespace {

uint8_t* bitmap;        // 1 = used
uint64_t total_frames;  // frames covered by the bitmap
uint64_t usable_frames;
uint64_t free_frames;
uint64_t search_hint;

inline void set_used(uint64_t f) { bitmap[f / 8] |=  (uint8_t)(1 << (f % 8)); }
inline void set_free(uint64_t f) { bitmap[f / 8] &= (uint8_t)~(1 << (f % 8)); }
inline bool is_used(uint64_t f)  { return bitmap[f / 8] & (1 << (f % 8)); }

} // namespace

namespace pmm {

void init(const enoa::BootInfo* bi) {
    auto* regions = (const enoa::MemRegion*)bi->mem_regions;

    uint64_t top = 0;
    for (uint64_t i = 0; i < bi->mem_count; i++)
        if (regions[i].type == enoa::MEM_USABLE || regions[i].type == enoa::MEM_KERNEL)
            if (regions[i].base + regions[i].length > top) top = regions[i].base + regions[i].length;

    total_frames = top / PAGE_SIZE;
    uint64_t bitmap_bytes = (total_frames + 7) / 8;
    uint64_t bitmap_pages = (bitmap_bytes + PAGE_SIZE - 1) / PAGE_SIZE;

    // place the bitmap in the first usable region above 1 MiB that fits
    uint64_t bitmap_phys = 0;
    for (uint64_t i = 0; i < bi->mem_count && !bitmap_phys; i++) {
        auto& r = regions[i];
        if (r.type != enoa::MEM_USABLE) continue;
        uint64_t base = r.base < 0x100000 ? 0x100000 : r.base;
        if (base >= r.base + r.length) continue;
        if (r.base + r.length - base >= bitmap_pages * PAGE_SIZE) bitmap_phys = base;
    }
    if (!bitmap_phys) panic("PMM: neni misto pro bitmapu (%lu B)", bitmap_bytes);

    bitmap = (uint8_t*)phys_to_virt(bitmap_phys);
    memset(bitmap, 0xFF, bitmap_bytes);

    for (uint64_t i = 0; i < bi->mem_count; i++) {
        auto& r = regions[i];
        if (r.type != enoa::MEM_USABLE) continue;
        uint64_t first = (r.base + PAGE_SIZE - 1) / PAGE_SIZE;
        uint64_t last  = (r.base + r.length) / PAGE_SIZE;
        for (uint64_t f = first; f < last; f++) { set_free(f); usable_frames++; free_frames++; }
    }

    // reserve: low 1 MiB (real-mode stuff, future SMP trampoline) + bitmap itself
    auto reserve = [](uint64_t f) { if (f < total_frames && !is_used(f)) { set_used(f); free_frames--; } };
    for (uint64_t f = 0; f < 0x100000 / PAGE_SIZE; f++) reserve(f);
    for (uint64_t f = 0; f < bitmap_pages; f++) reserve(bitmap_phys / PAGE_SIZE + f);

    search_hint = 0x100000 / PAGE_SIZE;
}

namespace { SpinLock pmm_lock; }

uint64_t alloc_pages(uint64_t count) {
    if (!count) return 0;
    uint64_t found = 0;
    {
    SpinGuard g(pmm_lock);
    for (int pass = 0; pass < 2 && !found; pass++) {
        uint64_t start = pass == 0 ? search_hint : 0x100000 / PAGE_SIZE;
        uint64_t run = 0;
        for (uint64_t f = start; f < total_frames; f++) {
            if (is_used(f)) { run = 0; continue; }
            if (++run == count) {
                uint64_t first = f + 1 - count;
                for (uint64_t i = first; i <= f; i++) set_used(i);
                free_frames -= count;
                search_hint = f + 1;
                found = first * PAGE_SIZE;
                break;
            }
        }
    }
    }
    if (found) memset(phys_to_virt(found), 0, count * PAGE_SIZE);   // outside the lock
    return found;
}

uint64_t alloc_page() { return alloc_pages(1); }

void free_pages(uint64_t phys, uint64_t count) {
    SpinGuard g(pmm_lock);
    uint64_t first = phys / PAGE_SIZE;
    for (uint64_t f = first; f < first + count; f++) {
        if (f >= total_frames || !is_used(f)) panic("PMM: double free / neplatna stranka 0x%lx", f * PAGE_SIZE);
        set_free(f); free_frames++;
    }
    if (first < search_hint) search_hint = first;
}

void free_page(uint64_t phys) { free_pages(phys, 1); }

uint64_t total_bytes() { return usable_frames * PAGE_SIZE; }
uint64_t free_bytes()  { return free_frames * PAGE_SIZE; }
uint64_t used_bytes()  { return (usable_frames - free_frames) * PAGE_SIZE; }

}
