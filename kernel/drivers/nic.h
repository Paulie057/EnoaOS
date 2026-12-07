// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Common interface of Ethernet drivers; the network stack uses whichever probes first.
namespace nic {
struct Driver {
    const char* model;                                               // shown in the UI
    bool (*link_up)();
    bool (*transmit)(const uint8_t* frame, unsigned bytes);
    void (*receive)(void (*consume)(const uint8_t*, unsigned));
};
const Driver* probe(uint8_t mac[6]);                                 // nullptr if no supported NIC
}
