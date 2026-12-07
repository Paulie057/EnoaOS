// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#pragma once
#include <stdint.h>

namespace e1000 {
bool init(uint8_t mac[6]);
bool link_up();
bool transmit(const uint8_t* frame, unsigned bytes);
void receive(void (*consume)(const uint8_t*, unsigned));
const char* model();
}
