// EnoaOS system call ABI (shared by kernel and userspace).
//   syscall: rax = number, args in rdi, rsi, rdx, r10, r8, r9; result in rax.
//   Negative results are errors.
#pragma once
#include <stdint.h>

namespace sys {
enum : long {
    EXIT       = 0,   // (int code)
    WRITE      = 1,   // (const char* buf, size_t len) -> console
    READ_CHAR  = 2,   // () -> blocking keyboard read
    SLEEP_MS   = 3,   // (uint64 ms)
    YIELD      = 4,
    GETPID     = 5,
    UPTIME_MS  = 6,
    FB_FILL    = 7,   // (x, y, w, h, 0xRRGGBB)
    FB_INFO    = 8,   // (uint32 out[2]) -> width, height
    SPAWN      = 9,   // (const char* program, const char* args) -> pid; bare names come from /bin
    WAIT       = 10,  // (pid) -> exit code
    OPEN       = 11,  // (const char* path) -> fd
    READ       = 12,  // (fd, void* buf, size_t len) -> bytes read, 0 at EOF
    CLOSE      = 13,  // (fd)
    STAT       = 14,  // (const char* path, DirEntry* out)
    READDIR    = 15,  // (const char* path, uint64 index, DirEntry* out) -> 1 entry, 0 end
    COUNT
};

struct DirEntry {
    char     name[96];
    uint64_t size;
    uint32_t is_dir;
    uint32_t _pad;
};

enum : long { E_BADF = -9, E_MFILE = -24, E_FAULT = -14, E_INVAL = -22, E_NOENT = -2, E_NOSYS = -38 };
}
