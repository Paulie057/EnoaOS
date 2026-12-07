// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include "license.h"

// Online activation of paid licenses (see docs/LICENSING.md):
//   - the activation server counts seats and signs a token bound to this machine,
//   - /etc/activation keeps the token, it is renewed in the background,
//   - without a token a paid license works for GRACE_DAYS after installation.
namespace activation {

constexpr int GRACE_DAYS = 14;

void evaluate(license::Info& info);           // fills activated/grace fields, may downgrade to FREE
void license_installed();                     // new license key: reset grace period, drop old token
void license_removed();                       // release the seat online (best effort), delete token

bool activate_online(char* message, size_t size);   // contacts the server now; message for the user
bool deactivate_online(char* message, size_t size);
void start_background();                      // renewal thread
void machine_id(char out_hex[33]);            // fingerprint sent to the server
const char* server_url();
}
