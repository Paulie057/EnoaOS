// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "../common/bootinfo.h"

namespace shell {
[[noreturn]] void run(const enoa::BootInfo* bi);
}
