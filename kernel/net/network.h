// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#pragma once
#include "web.h"

namespace network {
void init();
const char* status(); // link and DHCP state, suitable for the desktop bar
void mac(unsigned char out[6]);  // hardware address of the NIC (zeros without one)
void describe(char* out,unsigned capacity);
// Loads one small HTTP document. Call only from the foreground shell thread.
bool fetch(const char* url,web::Page& out);
}
