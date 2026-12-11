// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Block devices: whole disks (drivers) and partitions (views into a parent).
struct BlockDevice {
    char     name[16];
    char     model[41];
    uint64_t sectors;            // 512-byte sectors
    bool (*read)(BlockDevice* dev, uint64_t lba, uint32_t count, void* buf);
    bool (*write)(BlockDevice* dev, uint64_t lba, uint32_t count, const void* buf);
    void*        driver;         // driver private data
    BlockDevice* parent;         // set for partitions
    uint64_t     offset;         // partition start LBA in parent
    char         part_type[24];
    uint8_t      partition_guid[16]; // nonzero for GPT partition views
    uint32_t     logical_block;  // device sector size in bytes (0 = 512)
};

namespace block {
constexpr uint32_t SECTOR = 512;

void         add(BlockDevice* dev);          // registers + scans partitions
void         rescan(BlockDevice* disk);      // drop known partitions of disk, read the table again
void         remove(BlockDevice* disk);      // unplugged: forget the disk and its partitions
int          count();
BlockDevice* get(int i);
BlockDevice* find(const char* name);

bool read(BlockDevice* dev, uint64_t lba, uint32_t count, void* buf);
bool write(BlockDevice* dev, uint64_t lba, uint32_t count, const void* buf);
}
