/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: format macros for fixed-width integers (LP64) */
#ifndef _ENOA_INTTYPES_H
#define _ENOA_INTTYPES_H
#include <stdint.h>
#define PRId8 "d"
#define PRId16 "d"
#define PRId32 "d"
#define PRId64 "ld"
#define PRIi64 "li"
#define PRIu8 "u"
#define PRIu16 "u"
#define PRIu32 "u"
#define PRIu64 "lu"
#define PRIx32 "x"
#define PRIx64 "lx"
#define PRIX64 "lX"
#define PRIdPTR "ld"
#define PRIuPTR "lu"
#define PRIxPTR "lx"
#define PRIdMAX "ld"
#define PRIuMAX "lu"
#define SCNd64 "ld"
#define SCNu64 "lu"
typedef struct { long quot, rem; } imaxdiv_t;
#ifdef __cplusplus
extern "C" {
#endif
long strtoimax(const char* s, char** end, int base);
unsigned long strtoumax(const char* s, char** end, int base);
#ifdef __cplusplus
}
#endif
#endif
