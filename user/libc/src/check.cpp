// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Compile-time check that libc's C copy of the system call ABI matches common/syscalls.h.
#include "../../../common/syscalls.h"
extern "C" {
#include "sys.h"
}
static_assert((long)SYS_EXIT == (long)sys::EXIT && (long)SYS_WRITE == (long)sys::WRITE && (long)SYS_READ_CHAR == (long)sys::READ_CHAR);
static_assert((long)SYS_SLEEP_MS == (long)sys::SLEEP_MS && (long)SYS_UPTIME_MS == (long)sys::UPTIME_MS && (long)SYS_SPAWN == (long)sys::SPAWN);
static_assert((long)SYS_WAIT == (long)sys::WAIT && (long)SYS_OPEN == (long)sys::OPEN && (long)SYS_READ == (long)sys::READ && (long)SYS_CLOSE == (long)sys::CLOSE);
static_assert((long)SYS_STAT == (long)sys::STAT && (long)SYS_MKDIR == (long)sys::MKDIR && (long)SYS_UNLINK == (long)sys::UNLINK && (long)SYS_TIME == (long)sys::TIME);
static_assert((long)SYS_TTY_SIZE == (long)sys::TTY_SIZE && (long)SYS_SEEK == (long)sys::SEEK);
static_assert((long)SYS_GETCWD == (long)sys::GETCWD && (long)SYS_CHDIR == (long)sys::CHDIR && (long)SYS_GETPID == (long)sys::GETPID && (long)SYS_READDIR == (long)sys::READDIR);
static_assert((long)SO_READ == (long)sys::O_READ && (long)SO_WRITE == (long)sys::O_WRITE && (long)SO_CREATE == (long)sys::O_CREATE);
static_assert((long)SO_TRUNC == (long)sys::O_TRUNC && (long)SO_APPEND == (long)sys::O_APPEND);
static_assert(sizeof(sys_dirent) == sizeof(sys::DirEntry) && __builtin_offsetof(sys_dirent, mtime) == __builtin_offsetof(sys::DirEntry, mtime));
