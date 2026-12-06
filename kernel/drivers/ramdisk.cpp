// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "ramdisk.h"
#include "../lib/string.h"
#include "../lib/print.h"
#include "../mm/pmm.h"

namespace {
bool rd_read(BlockDevice* d, uint64_t lba, uint32_t n, void* buf) {
    memcpy(buf, (uint8_t*)d->driver + lba * block::SECTOR, (size_t)n * block::SECTOR);
    return true;
}
bool rd_write(BlockDevice* d, uint64_t lba, uint32_t n, const void* buf) {
    memcpy((uint8_t*)d->driver + lba * block::SECTOR, buf, (size_t)n * block::SECTOR);
    return true;
}
BlockDevice dev;
}

namespace ramdisk {

BlockDevice* create(uint64_t phys, uint64_t size) {
    ksnprintf(dev.name, sizeof(dev.name), "ram0");
    ksnprintf(dev.model, sizeof(dev.model), "EnoaOS live RAM disk");
    dev.sectors = size / block::SECTOR;
    dev.read = rd_read;
    dev.write = rd_write;
    dev.driver = pmm::phys_to_virt(phys);
    block::add(&dev);
    return &dev;
}

}
