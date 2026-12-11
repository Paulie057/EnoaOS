// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// EnoaOS - boot protocol shared between EnoaBoot (UEFI) and the kernel.
// Plain fixed-width types only: the bootloader is MS ABI, the kernel SysV.
#pragma once
#include <stdint.h>

namespace enoa {

constexpr uint64_t BOOTINFO_MAGIC = 0x454E4F41424F4F54ULL; // "ENOABOOT"
constexpr uint64_t HHDM_BASE      = 0xFFFF800000000000ULL;  // direct map of all physical memory
constexpr uint64_t KERNEL_BASE    = 0xFFFFFFFF80000000ULL;  // kernel image (-2 GiB)

enum MemType : uint32_t {
    MEM_USABLE          = 1,
    MEM_RESERVED        = 2,
    MEM_ACPI_RECLAIM    = 3,
    MEM_ACPI_NVS        = 4,
    MEM_KERNEL          = 5, // kernel image, boot stack, page tables, boot info
};

struct MemRegion {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t _pad;
};

enum FbFormat : uint32_t {
    FB_BGRX = 0, // 0x00RRGGBB as uint32 (QEMU/OVMF default)
    FB_RGBX = 1,
};

struct Framebuffer {
    uint64_t phys;
    uint64_t virt;     // HHDM address
    uint32_t width;
    uint32_t height;
    uint32_t pitch;    // bytes per scanline
    uint32_t bpp;
    uint32_t format;
    uint32_t _pad;
};

struct BootInfo {
    uint64_t    magic;
    Framebuffer fb;
    uint64_t    mem_count;
    uint64_t    mem_regions;   // virtual (HHDM) pointer to MemRegion[mem_count]
    uint64_t    rsdp_phys;     // ACPI RSDP, 0 if not found
    uint64_t    kernel_phys;
    uint64_t    kernel_virt;
    uint64_t    kernel_size;
    uint64_t    hhdm_base;
    uint64_t    pml4_phys;
    char        bootloader[32];
    uint64_t    initrd_phys;   // RAM disk image loaded by the bootloader (live/installer boot), 0 if none
    uint64_t    initrd_size;
    uint8_t     slot;          // system started: bootstate::LEGACY, SLOT_A or SLOT_B
    uint8_t     trial;         // 1 = first starts of an update; the kernel confirms a good start
    uint8_t     _pad[6];        // EIDv1 tag when the following GPT GUID is present
    uint8_t     boot_partition_guid[16];
};

} // namespace enoa
