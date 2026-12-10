/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: general utilities */
#ifndef _ENOA_STDLIB_H
#define _ENOA_STDLIB_H
#include <stddef.h>
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX 0x7fffffff
#define MB_CUR_MAX 4
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int quot, rem; } div_t;
typedef struct { long quot, rem; } ldiv_t;
typedef struct { long long quot, rem; } lldiv_t;
void* malloc(size_t n);
void* calloc(size_t count, size_t size);
void* realloc(void* p, size_t n);
void  free(void* p);
_Noreturn void exit(int code);
_Noreturn void _Exit(int code);
_Noreturn void abort(void);
int   atexit(void (*fn)(void));
char* getenv(const char* name);
char* realpath(const char* path, char* resolved);   /* normalizes . and .. against the working folder */
int   setenv(const char* name, const char* value, int overwrite);
int   system(const char* command);
int   abs(int v); long labs(long v); long long llabs(long long v);
div_t div(int a, int b); ldiv_t ldiv(long a, long b); lldiv_t lldiv(long long a, long long b);
int   atoi(const char* s); long atol(const char* s); long long atoll(const char* s); double atof(const char* s);
long  strtol(const char* s, char** end, int base);
long long strtoll(const char* s, char** end, int base);
unsigned long strtoul(const char* s, char** end, int base);
unsigned long long strtoull(const char* s, char** end, int base);
double strtod(const char* s, char** end);
float  strtof(const char* s, char** end);
long double strtold(const char* s, char** end);
int   rand(void); void srand(unsigned seed);
void  qsort(void* base, size_t n, size_t size, int (*cmp)(const void*, const void*));
void* bsearch(const void* key, const void* base, size_t n, size_t size, int (*cmp)(const void*, const void*));
#ifdef __cplusplus
}
#endif
#endif
