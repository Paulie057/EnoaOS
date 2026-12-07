// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Online update channel (docs/UPDATES.md): channel.json over HTTPS points to a
// signed .enu package. Verified packages are staged as /system/update/pending.enu
// and installed by the pre-login updater at the next start.
namespace update_channel {

enum Policy { OFF = 0, NOTIFY = 1, AUTO = 2 };

struct Release {
    char     version[16];
    char     url[256];
    uint64_t size;
    uint8_t  sha256[32];
    bool     development_key;
};

const char* url();                                   // /etc/update-channel or the built-in default
Policy      policy();                                // /etc/update-policy (default NOTIFY)
int         set_policy(Policy p);
const char* policy_name(Policy p);

bool check(Release& r, char* message, size_t size);              // fetch + parse channel.json
bool is_newer(const Release& r);                                  // than the installed version
bool stage(const Release& r, char* message, size_t size,
           void (*progress)(uint64_t done, uint64_t total) = nullptr);
bool staged_version(char* out, size_t size);                      // verified pending package
const char* available();                                          // newer version seen by the background check
void start_background();
}
