// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "../../common/bootinfo.h"

// Virtual memory manager: 4-level paging, one AddressSpace per process.
// The upper half (PML4 256..511) is the kernel and is shared by every address space.
//
// Kernel virtual layout:
//   0xFFFF800000000000  HHDM - all RAM, 2 MiB pages (from bootloader)
//   0xFFFF900000000000  kernel heap
//   0xFFFFFFFF00000000  MMIO window (4 KiB pages, uncached)
//   0xFFFFFFFF80000000  kernel image
namespace vmm {

constexpr uint64_t PRESENT = 1ULL << 0;
constexpr uint64_t WRITE   = 1ULL << 1;
constexpr uint64_t USER    = 1ULL << 2;
constexpr uint64_t PWT     = 1ULL << 3;
constexpr uint64_t PCD     = 1ULL << 4;
constexpr uint64_t HUGE    = 1ULL << 7;
constexpr uint64_t NX      = 1ULL << 63;

constexpr uint64_t HEAP_BASE = 0xFFFF900000000000ULL;
constexpr uint64_t HEAP_MAX  = 1ULL << 30;
constexpr uint64_t MMIO_BASE = 0xFFFFFFFF00000000ULL;
constexpr uint64_t USER_TOP  = 0x0000800000000000ULL;

struct AddressSpace {
    uint64_t pml4_phys;
};

void init(const enoa::BootInfo* bi);
AddressSpace* kernel_space();

bool     map(AddressSpace* as, uint64_t virt, uint64_t phys, uint64_t flags);
uint64_t unmap(AddressSpace* as, uint64_t virt);            // returns old phys (0 if none)
uint64_t translate(AddressSpace* as, uint64_t virt);        // phys or 0
uint64_t flags_of(AddressSpace* as, uint64_t virt);         // PTE flag bits or 0
bool     is_user_range(AddressSpace* as, uint64_t virt, uint64_t len, bool write);

void* map_mmio(uint64_t phys, uint64_t size);

AddressSpace* create_user_space();
void          destroy_user_space(AddressSpace* as);          // frees all user pages + tables
void          activate(AddressSpace* as);

bool nx_supported();
}
