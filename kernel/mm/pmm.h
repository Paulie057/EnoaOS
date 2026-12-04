// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "../../common/bootinfo.h"

// Physical memory manager: one bit per 4 KiB frame.
namespace pmm {
constexpr uint64_t PAGE_SIZE = 4096;

void     init(const enoa::BootInfo* bi);
uint64_t alloc_page();                 // returns physical address, 0 on OOM (zeroed)
uint64_t alloc_pages(uint64_t count);  // contiguous
void     free_page(uint64_t phys);
void     free_pages(uint64_t phys, uint64_t count);

uint64_t total_bytes();
uint64_t free_bytes();
uint64_t used_bytes();

inline void* phys_to_virt(uint64_t p) { return (void*)(p + enoa::HHDM_BASE); }
inline uint64_t virt_to_phys(const void* v) { return (uint64_t)v - enoa::HHDM_BASE; }
}
