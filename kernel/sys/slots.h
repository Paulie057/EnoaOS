// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// A/B system slots on the running system (see common/bootstate.h).
// The system files of a slot live in /EnoaOS/slots/<a|b>/ and are seen at
// their usual paths (/bin, /system, /etc/os-release, /readme.txt) through
// VFS aliases; /system/update and /system/backup stay shared.
#pragma once
#include <stdint.h>
#include "../../common/bootinfo.h"
#include "../../common/bootstate.h"

namespace slots {

void init(const enoa::BootInfo* bi);          // before the root file system is used by programs
uint8_t running();                            // bootstate::LEGACY, SLOT_A or SLOT_B
bool trial();                                 // started as an unconfirmed update
const char* dir(uint8_t slot);                // "/EnoaOS/slots/a" ("" for the legacy layout)

bool read_state(enoa::bootstate::State& s, int& which);      // false: no valid state (legacy only)
int  write_state(enoa::bootstate::State& s, int& which);     // next copy, seq+1; updates `which`

// Called once the system is up (login prompt): an update that started is
// confirmed and becomes the active system; its boot loader is installed.
void confirm_if_trial();

// Development builds only: fault injection for scripts/ab-update-test.py,
// read from /EnoaOS/update-fault. Halts like a power loss at `point`.
void fault(const char* point, int value = -1);

bool print_status();                          // for `update`; false when there are no slots yet

}
