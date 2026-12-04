// EnoaOS system call ABI (shared by kernel and userspace).
//   syscall: rax = number, args in rdi, rsi, rdx, r10, r8, r9; result in rax.
//   Negative results are errors.
#pragma once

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
    SPAWN      = 9,   // (const char* program) -> pid
    WAIT       = 10,  // (pid) -> exit code
    COUNT
};

enum : long { E_FAULT = -14, E_INVAL = -22, E_NOENT = -2, E_NOSYS = -38 };
}
