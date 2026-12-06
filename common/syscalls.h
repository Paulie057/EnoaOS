// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// EnoaOS system call ABI (shared by kernel and userspace).
//   syscall: rax = number, args in rdi, rsi, rdx, r10, r8, r9; result in rax.
//   Negative results are errors.
#pragma once
#include <stdint.h>

namespace sys {
enum : long {
    EXIT       = 0,   // (int code)
    WRITE      = 1,   // (fd, const void* buf, size_t len); fd 1/2 = console
    READ_CHAR  = 2,   // () -> blocking keyboard read
    SLEEP_MS   = 3,   // (uint64 ms)
    YIELD      = 4,
    GETPID     = 5,
    UPTIME_MS  = 6,
    FB_FILL    = 7,   // (x, y, w, h, 0xRRGGBB)
    FB_INFO    = 8,   // (uint32 out[2]) -> width, height
    SPAWN      = 9,   // (const char* program, const char* args) -> pid; bare names come from /bin
    WAIT       = 10,  // (pid) -> exit code
    OPEN       = 11,  // (const char* path, uint32 flags) -> fd   (flags: O_*)
    READ       = 12,  // (fd, void* buf, size_t len) -> bytes read, 0 at EOF
    CLOSE      = 13,  // (fd)
    STAT       = 14,  // (const char* path, DirEntry* out)
    READDIR    = 15,  // (const char* path, uint64 index, DirEntry* out) -> 1 entry, 0 end
    MKDIR      = 16,  // (const char* path)
    UNLINK     = 17,  // (const char* path) files and empty directories
    TIME       = 18,  // () -> unix time (UTC)
    LICENSE_INFO = 19,  // (LicenseInfo* out)
    COUNT
};

enum : uint32_t { O_READ = 1, O_WRITE = 2, O_CREATE = 4, O_TRUNC = 8, O_APPEND = 16 };

struct DirEntry {
    char     name[96];
    uint64_t size;
    uint32_t is_dir;
    uint32_t _pad;
    uint64_t mtime;
};

struct LicenseInfo {
    uint32_t edition;          // 0 Free, 1 Personal, 2 Business, 3 EnoaSoft
    uint32_t seats;
    uint64_t expires;          // unix time, 0 = never
    char     licensee[32];
    char     edition_name[16];
    uint32_t valid;            // a valid license key is installed
    uint32_t dev_key;          // kernel built with the public development key
};

enum : long { E_PERM = -1, E_IO = -5, E_EXIST = -17, E_NOSPC = -28, E_ROFS = -30, E_NOTEMPTY = -39, E_BADF = -9, E_MFILE = -24, E_FAULT = -14, E_INVAL = -22, E_NOENT = -2, E_NOSYS = -38 };
}
