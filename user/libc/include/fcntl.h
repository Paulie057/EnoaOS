/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: file control (open flags as in POSIX, mapped by open()) */
#ifndef _ENOA_FCNTL_H
#define _ENOA_FCNTL_H
#include <sys/types.h>
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_ACCMODE 3
#define O_CREAT 0100
#define O_EXCL 0200
#define O_TRUNC 01000
#define O_APPEND 02000
#define O_BINARY 0
#define O_TEXT 0
#define O_CLOEXEC 0
#ifdef __cplusplus
extern "C" {
#endif
int open(const char* path, int flags, ...);
int creat(const char* path, mode_t mode);
#ifdef __cplusplus
}
#endif
#endif
