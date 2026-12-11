// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "keymap.h"

// PS/2 keyboard via IOAPIC, scancode set 1, Czech QWERTZ by default.
// Character input is UTF-8. Layout changes keep already queued bytes intact.
// Ctrl+C kills the foreground user process instead of being delivered.
namespace keyboard {
void init();
void set_layout(Layout value);
Layout layout();
bool has_key();
char getchar();                                       // blocks the calling thread
int  get_event();                                     // shell keys and desktop events
int  getchar_interruptible(volatile bool* abort,bool desktop_events=false);     // -1 if *abort became true
void wake_readers();
void inject_scancode(uint8_t byte);                // set-1 scancode from another keyboard (USB)
}
