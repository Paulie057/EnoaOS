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
    READ_CHAR  = 2,   // (flags: 1 = do not block) -> next keyboard byte (UTF-8; arrows etc. as VT100 sequences), E_AGAIN if none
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
    NET_INFO   = 20,  // (NetInfo* out)
    NET_RESOLVE = 21, // (const char* host, uint8 out[4]) -> 0; /etc/hosts, dotted address or DNS
    NET_PING   = 22,  // (const uint8 ip[4], uint16 seq, uint32 timeout_ms) -> round trip in microseconds
    NET_CONNECT = 23, // (const char* host, uint16 port, uint32 flags NET_*, uint32 timeout_ms) -> fd
                      //   the fd works with READ (0 = peer closed), WRITE and CLOSE
    TTY_SIZE   = 24,  // () -> columns << 16 | rows of the terminal (for full-screen programs)
    BRK        = 25,  // (uint64 new_end, 0 = query) -> heap end after the call (unchanged if refused)
    SEEK       = 26,  // (fd, int64 offset, whence SEEK_*) -> new position; 0..size of the file
    NET_LISTEN = 27,  // (port) -> loopback-only listener fd
    NET_ACCEPT = 28,  // (listener fd) -> connected fd
    GETCWD     = 30,  // (char* buf, size_t size) -> length of the working folder (absolute)
    CHDIR      = 31,  // (const char* path) -> 0; changes the process's working folder
    PROJECT_DOMAIN = 29,  // (const char* name, flags: 0 add, 1 remove) -> 0; local-only Studio domains
    COUNT
};

enum : uint32_t { SEEK_SET = 0, SEEK_CUR = 1, SEEK_END = 2 };
enum : uint32_t { O_READ = 1, O_WRITE = 2, O_CREATE = 4, O_TRUNC = 8, O_APPEND = 16 };
enum : uint32_t { NET_TLS = 1 };          // NET_CONNECT: TLS 1.2 with certificate validation
constexpr int SOCKET_FD_BASE = 32, MAX_SOCKETS = 8;

struct NetInfo {
    uint32_t up;               // link up and DHCP lease
    uint8_t  ip[4], mask[4], gateway[4], dns[4];
    uint8_t  mac[6], _pad[2];
    char     nic[32];
};

struct DirEntry {
    char     name[96];
    uint64_t size;
    uint32_t is_dir;
    uint32_t _pad;
    uint64_t mtime;
};

struct LicenseInfo {
    uint32_t edition;          // 0 Free, 1 Osobni, 2 retired, 3 EnoaSoft
    uint32_t seats;
    uint64_t expires;          // unix time, 0 = never
    char     licensee[32];
    char     edition_name[16];
    uint32_t valid;            // a valid license key is installed
    uint32_t dev_key;          // kernel built with the public development key
};

enum : long { E_ACCES = -13, E_PERM = -1, E_IO = -5, E_EXIST = -17, E_NOSPC = -28, E_ROFS = -30, E_NOTEMPTY = -39, E_BADF = -9, E_MFILE = -24, E_FAULT = -14, E_INVAL = -22, E_NOENT = -2, E_NOSYS = -38,
               E_INTR = -4, E_AGAIN = -11, E_NOMEM = -12, E_NETDOWN = -100, E_CONNRESET = -104, E_TIMEDOUT = -110,
               E_CONNREFUSED = -111, E_NOHOST = -200, E_TLS = -201 };
}
