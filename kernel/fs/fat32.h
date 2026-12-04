// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "vfs.h"
#include "../drivers/block.h"

namespace fat32 {
bool probe(BlockDevice* dev);                 // is there a FAT32 volume?
vfs::FileSystem* mount(BlockDevice* dev);     // read-only for now
}
