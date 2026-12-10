/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: system calls from C. Numbers mirror common/syscalls.h;
   check.cpp asserts that they still match. */
#ifndef _ENOA_LIBC_SYS_H
#define _ENOA_LIBC_SYS_H
#include <stdint.h>
#include <stddef.h>

enum {
    SYS_EXIT = 0, SYS_WRITE = 1, SYS_READ_CHAR = 2, SYS_SLEEP_MS = 3, SYS_UPTIME_MS = 6, SYS_SPAWN = 9, SYS_WAIT = 10,
    SYS_OPEN = 11, SYS_READ = 12, SYS_CLOSE = 13, SYS_STAT = 14, SYS_MKDIR = 16, SYS_UNLINK = 17, SYS_TIME = 18,
    SYS_TTY_SIZE = 24, SYS_SEEK = 26, SYS_GETCWD = 30, SYS_CHDIR = 31, SYS_GETPID = 5, SYS_READDIR = 15
};
enum { SO_READ = 1, SO_WRITE = 2, SO_CREATE = 4, SO_TRUNC = 8, SO_APPEND = 16 };
struct sys_dirent { char name[96]; uint64_t size; uint32_t is_dir; uint32_t pad; uint64_t mtime; };

static inline long __sc(long n, long a, long b, long c) {
    long r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
    return r;
}
#define sys0(n) __sc((n), 0, 0, 0)
#define sys1(n, a) __sc((n), (long)(a), 0, 0)
#define sys2(n, a, b) __sc((n), (long)(a), (long)(b), 0)
#define sys3(n, a, b, c) __sc((n), (long)(a), (long)(b), (long)(c))

/* kernel result -> errno; returns -1 on error, the value otherwise */
long __enoa_ret(long r);
#endif
