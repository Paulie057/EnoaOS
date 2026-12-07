// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Realtek RTL8169/8168/8111/8101 gigabit Ethernet (PCI 10ec:8168 and relatives).
namespace rtl8169 {
bool init(uint8_t mac[6]);
bool link_up();
bool transmit(const uint8_t* frame, unsigned bytes);
void receive(void (*consume)(const uint8_t*, unsigned));
const char* model();
}
