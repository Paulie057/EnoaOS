// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once

// COM1 (0x3F8), 115200 8N1 - debug log mirrored from kprintf.
namespace serial {
void init();
void putc(char c);
void write(const char* s);
}
