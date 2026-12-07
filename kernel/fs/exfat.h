// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "vfs.h"
#include "../drivers/block.h"

// exFAT, the format of most SD cards and USB sticks over 32 GB. Read and write.
namespace exfat {
bool probe(BlockDevice* dev);
vfs::FileSystem* mount(BlockDevice* dev);
}
