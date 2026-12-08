/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: signals. Ctrl+C ends the foreground program in the kernel;
   handlers are accepted and never called. */
#ifndef _ENOA_SIGNAL_H
#define _ENOA_SIGNAL_H
typedef int sig_atomic_t;
typedef void (*__sighandler)(int);
#define SIG_DFL ((__sighandler)0)
#define SIG_IGN ((__sighandler)1)
#define SIG_ERR ((__sighandler)-1)
#define SIGABRT 6
#define SIGFPE 8
#define SIGILL 4
#define SIGINT 2
#define SIGSEGV 11
#define SIGTERM 15
#ifdef __cplusplus
extern "C" {
#endif
__sighandler signal(int sig, __sighandler handler);
int raise(int sig);
#ifdef __cplusplus
}
#endif
#endif
