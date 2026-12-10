/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: time (the system clock is UTC; local time is UTC) */
#ifndef _ENOA_TIME_H
#define _ENOA_TIME_H
#include <stddef.h>
#ifndef _ENOA_TIME_T
#define _ENOA_TIME_T
typedef long time_t;
#endif
typedef long clock_t;
#define CLOCKS_PER_SEC 1000000L
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; };
#ifdef __cplusplus
extern "C" {
#endif
time_t time(time_t* out);
clock_t clock(void);
double difftime(time_t a, time_t b);
time_t mktime(struct tm* t);
struct tm* gmtime(const time_t* t);
struct tm* localtime(const time_t* t);
struct tm* gmtime_r(const time_t* t, struct tm* out);
struct tm* localtime_r(const time_t* t, struct tm* out);
size_t strftime(char* s, size_t max, const char* fmt, const struct tm* t);
char* asctime(const struct tm* t);
char* ctime(const time_t* t);
#ifdef __cplusplus
}
#endif
#endif
