// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "../mm/vmm.h"

namespace elf {
// Loads a static ELF64 executable into a user address space.
bool load(vmm::AddressSpace* as, const uint8_t* data, uint64_t size, uint64_t* entry, const char** error);
}
