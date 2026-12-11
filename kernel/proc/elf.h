// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "../mm/vmm.h"

namespace elf {
// Loads a validated static native executable. ELF32 requires explicit experimental opt-in.
// *image_end: first page after the highest segment (the heap starts there).
bool load(vmm::AddressSpace* as, const uint8_t* data, uint64_t size, uint64_t* entry, const char** error,
          uint64_t* image_end = nullptr,bool allow32=false);
}
