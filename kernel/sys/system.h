// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// System identity: version, live mode, /etc/os-release.
namespace sys_info {
const char* version();                   // compiled-in ENOA_VERSION
bool        live();                      // booted from the ISO (root on the RAM disk)
void        set_live(bool v);
int         installed_version(const char* root, char* out, int size);   // reads <root>/etc/os-release
int         write_os_release(const char* root, const char* version);
int         compare_versions(const char* a, const char* b);  // <0, 0, >0 for MAJOR.MINOR.PATCH
}
