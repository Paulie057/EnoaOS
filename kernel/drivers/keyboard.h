// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// PS/2 keyboard via IOAPIC, scancode set 1, US layout.
// Ctrl+C kills the foreground user process instead of being delivered.
namespace keyboard {
void init();
bool has_key();
char getchar();                                       // blocks the calling thread
int  getchar_interruptible(volatile bool* abort);     // -1 if *abort became true
void wake_readers();
}
