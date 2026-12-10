/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: buffered streams over EnoaOS file descriptors */
#ifndef _ENOA_STDIO_H
#define _ENOA_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#define EOF (-1)
#define BUFSIZ 4096
#define FILENAME_MAX 256
#define FOPEN_MAX 16
#define L_tmpnam 32
#define TMP_MAX 10000
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2
typedef struct __enoa_file FILE;
typedef long fpos_t;
#ifdef __cplusplus
extern "C" {
#endif
extern FILE* stdin; extern FILE* stdout; extern FILE* stderr;
FILE*  fopen(const char* path, const char* mode);
FILE*  freopen(const char* path, const char* mode, FILE* f);
FILE*  fdopen(int fd, const char* mode);
int    fileno(FILE* f);
int    fclose(FILE* f);
int    fflush(FILE* f);
size_t fread(void* p, size_t size, size_t n, FILE* f);
size_t fwrite(const void* p, size_t size, size_t n, FILE* f);
int    fgetc(FILE* f); int getc(FILE* f); int getchar(void); int ungetc(int c, FILE* f);
char*  fgets(char* s, int n, FILE* f);
int    fputc(int c, FILE* f); int putc(int c, FILE* f); int putchar(int c);
int    fputs(const char* s, FILE* f); int puts(const char* s);
int    fseek(FILE* f, long off, int whence); long ftell(FILE* f); void rewind(FILE* f);
int    fgetpos(FILE* f, fpos_t* p); int fsetpos(FILE* f, const fpos_t* p);
int    feof(FILE* f); int ferror(FILE* f); void clearerr(FILE* f);
int    setvbuf(FILE* f, char* buf, int mode, size_t size); void setbuf(FILE* f, char* buf);
int    printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
int    fprintf(FILE* f, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
int    sprintf(char* s, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
int    snprintf(char* s, size_t n, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
int    vprintf(const char* fmt, va_list ap); int vfprintf(FILE* f, const char* fmt, va_list ap);
int    vsprintf(char* s, const char* fmt, va_list ap); int vsnprintf(char* s, size_t n, const char* fmt, va_list ap);
int    remove(const char* path); int rename(const char* from, const char* to);
FILE*  tmpfile(void); char* tmpnam(char* s);
void   perror(const char* s);
#ifdef __cplusplus
}
#endif
#endif
