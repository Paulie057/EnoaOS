// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once

// NVMe SSDs (PCI class 01:08:02). Namespaces appear as block devices nvme<c>n<ns>.
namespace nvme {
int init();                 // number of namespaces registered
}
