// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Signed system update packages (.enu), see docs/UPDATES.md.
namespace updater {

struct Manifest {
    char     version[16];
    char     min_version[16];
    uint32_t files;
    uint64_t payload;
};

int verify(const char* path, Manifest* out, const char** why);            // signature + structure
bool dev_key();                         // built with the public development update key
const uint8_t* signing_key();           // Ed25519 public key that update packages must be signed with
int apply(const char* path, bool force, const char** why);                 // backup, install, os-release
int rollback(char* restored_version, int size, const char** why);
int last_backup(char* version, int size);
}
