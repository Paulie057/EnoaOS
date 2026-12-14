// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Online update channel (docs/UPDATES.md, docs/UPDATE_API.md): the release
// catalog of api.enoaos.com (or a channel.json set in /etc/update-channel)
// points to a signed .enu package. Verified packages are staged as /system/update/pending.enu
// and installed by the pre-login updater at the next start.
namespace update_channel {

enum Policy { OFF = 0, NOTIFY = 1, AUTO = 2 };

struct Release {
    char     version[16];
    char     url[256];
    uint64_t size;
    uint8_t  sha256[32];
    bool     development_key;
    bool     automatic_allowed;                      // catalog "automatic_install"
    char     notes[256];
};

const char* url();                                   // /etc/update-channel or the catalog URL of the track
const char* api();                                   // API base: /etc/update-api or the build default
const char* track();                                 // stable | beta | dev (/etc/update-track or the build default)
bool        custom();                                // /etc/update-channel sets the address (test servers, channel.json)
int         set_track(const char* name);             // stable | beta | dev; E_INVAL otherwise
Policy      policy();                                // /etc/update-policy (default NOTIFY)
int         set_policy(Policy p);
const char* policy_name(Policy p);

bool check(Release& r, char* message, size_t size);              // fetch catalog or channel.json, pick the release
bool is_newer(const Release& r);                                  // than the installed version
bool stage(const Release& r, char* message, size_t size,
           void (*progress)(uint64_t done, uint64_t total) = nullptr);
bool staged_version(char* out, size_t size);                      // verified pending package
const char* available();                                          // newer version seen by the background check
const char* waiting();                                            // newer release without a reviewed upgrade path
bool recovery(char* message, size_t size);                        // distribution status of the installed version (withdrawn?)
void start_background();
}
