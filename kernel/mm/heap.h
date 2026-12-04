// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Kernel heap: first-fit free list with block splitting and coalescing,
// grows on demand inside [vmm::HEAP_BASE, +HEAP_MAX).
void* kmalloc(size_t size);
void* kcalloc(size_t n, size_t size);
void* krealloc(void* p, size_t size);
void  kfree(void* p);

namespace heap {
void init();
struct Stats { uint64_t mapped, used, free, blocks, allocations; };
Stats stats();
bool check();   // walks all blocks, verifies headers
}
