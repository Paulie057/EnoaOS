// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once

// AHCI SATA driver: polled DMA reads/writes, registers disks as sata0, sata1, ...
namespace ahci {
int init();   // returns number of disks found
}
