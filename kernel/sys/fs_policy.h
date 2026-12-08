// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// Protection of system data. Every change to a file or directory goes
// through vfs::open (write, create, truncate, append), vfs::mkdir and
// vfs::unlink, and those call fs_policy::check(). A change inside a
// protected zone needs the zone's maintenance scope, which only the kernel
// code doing that maintenance grants to itself, for the time of the
// operation, with fs_policy::Grant. User processes (whoever started them,
// administrators included), the shell's file commands and the file manager
// never hold a scope.
#pragma once
#include <stdint.h>

namespace fs_policy {

enum Scope : uint32_t {
    BOOT     = 1u << 0,   // /EFI, /EnoaOS (loader, kernel, boot.cfg)
    SYSTEM   = 1u << 1,   // /bin, /lib, /apps, /system, /etc (default)
    ACCOUNTS = 1u << 2,   // /etc/passwd, the /home folder itself
    SETTINGS = 1u << 3,   // keymap, wallpaper, hostname, language, update policy, hosts
    LICENSE  = 1u << 4,   // license, activation token, machine id
    UPDATE   = 1u << 5,   // /system/update, /system/backup
    DOMAINS  = 1u << 6,   // /etc/studio.domains (changed only through the domain service)
    MOUNTS   = 1u << 7,   // the /media and /mnt mount folders, /mnt contents (install target)
    ALL      = 0xFFu,
};

enum Op { MODIFY, CREATE, REMOVE, MAKE_DIR };

// 0 when allowed, -13 (permission denied) when the path is protected and the
// calling thread holds none of the scopes that zone accepts. `path` may be
// unnormalized; comparison is case-insensitive like FAT32 and exFAT.
int check(const char* path, Op op);

// Scope needed for a path (0 = not protected); for messages and tests.
uint32_t required(const char* path);

// Grants scopes to the current kernel thread until the end of the block.
class Grant {
public:
    explicit Grant(uint32_t scopes);
    ~Grant();
    Grant(const Grant&) = delete;
    Grant& operator=(const Grant&) = delete;
private:
    uint32_t saved_;
};

// Project domains for Enoa Studio. Names are validated, the reserved ones
// (system services, localhost) refused; at most MAX_DOMAINS.
constexpr int MAX_DOMAINS = 64;
int domain_add(const char* name);       // 0, -22 invalid, -13 reserved, -28 list full
int domain_remove(const char* name);    // 0 or -2 not listed

}
