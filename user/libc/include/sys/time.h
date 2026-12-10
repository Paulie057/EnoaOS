/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: time of day */
#ifndef _ENOA_SYS_TIME_H
#define _ENOA_SYS_TIME_H
#include <time.h>
struct timeval { time_t tv_sec; long tv_usec; };
struct timezone { int tz_minuteswest, tz_dsttime; };
#ifdef __cplusplus
extern "C" {
#endif
int gettimeofday(struct timeval* tv, void* tz);
#ifdef __cplusplus
}
#endif
#endif
