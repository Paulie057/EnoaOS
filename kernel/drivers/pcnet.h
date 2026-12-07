// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// AMD PCnet-PCI II / PCnet-FAST III (Am79C970A, Am79C973): the default NIC of VirtualBox.
namespace pcnet {
bool init(uint8_t mac[6]);
bool link_up();
bool transmit(const uint8_t* frame, unsigned bytes);
void receive(void (*consume)(const uint8_t*, unsigned));
const char* model();
}
