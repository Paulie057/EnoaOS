// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "block.h"

// RAM disk backed by the initrd image the bootloader loaded (live / installer boot).
namespace ramdisk {
BlockDevice* create(uint64_t phys, uint64_t size);   // registers "ram0"
}
