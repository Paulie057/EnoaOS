/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: POSIX-style I/O on EnoaOS file descriptors */
#ifndef _ENOA_UNISTD_H
#define _ENOA_UNISTD_H
#include <stddef.h>
#include <sys/types.h>
#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4
#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif
#ifdef __cplusplus
extern "C" {
#endif
ssize_t read(int fd, void* buf, size_t n);
ssize_t write(int fd, const void* buf, size_t n);
int     close(int fd);
off_t   lseek(int fd, off_t off, int whence);
int     unlink(const char* path);
int     rmdir(const char* path);
int     access(const char* path, int mode);
char*   getcwd(char* buf, size_t size);
int     chdir(const char* path);
int     isatty(int fd);
unsigned sleep(unsigned seconds);
int     usleep(unsigned long us);
int     getpid(void);
_Noreturn void _exit(int code);
int     execvp(const char* file, char* const argv[]);   /* runs the program and exits with its code */
int     execv(const char* path, char* const argv[]);
extern char** environ;
#ifdef __cplusplus
}
#endif
#endif
