// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// libenoa - minimal userspace runtime for EnoaOS programs.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include "../../common/syscalls.h"

extern "C" int main();   // C linkage so crt0 can call it (freestanding: main is not special)

namespace enoa {

inline long syscall0(long n) {
    long r; asm volatile("syscall" : "=a"(r) : "a"(n) : "rcx", "r11", "memory"); return r;
}
inline long syscall1(long n, long a) {
    long r; asm volatile("syscall" : "=a"(r) : "a"(n), "D"(a) : "rcx", "r11", "memory"); return r;
}
inline long syscall2(long n, long a, long b) {
    long r; asm volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b) : "rcx", "r11", "memory"); return r;
}
inline long syscall5(long n, long a, long b, long c, long d, long e) {
    long r;
    register long r10 asm("r10") = d;
    register long r8 asm("r8") = e;
    asm volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8) : "rcx", "r11", "memory");
    return r;
}

[[noreturn]] inline void exit(int code) { syscall1(sys::EXIT, code); __builtin_unreachable(); }

inline long brk(uint64_t end)              { return syscall1(sys::BRK, (long)end); }   // 0 = query
inline int  read_char()                    { return (int)syscall1(sys::READ_CHAR, 0); }
inline int  read_char_nowait()             { return (int)syscall1(sys::READ_CHAR, 1); }   // E_AGAIN if no key
inline void tty_size(int* cols, int* rows) { long v = syscall0(sys::TTY_SIZE); *cols = (int)(v >> 16); *rows = (int)(v & 0xFFFF); }
inline void sleep_ms(uint64_t ms)          { syscall1(sys::SLEEP_MS, (long)ms); }
inline void yield()                        { syscall0(sys::YIELD); }
inline int  getpid()                       { return (int)syscall0(sys::GETPID); }
inline uint64_t uptime_ms()                { return (uint64_t)syscall0(sys::UPTIME_MS); }
inline long fb_fill(int x, int y, int w, int h, uint32_t rgb) { return syscall5(sys::FB_FILL, x, y, w, h, rgb); }
inline long fb_info(uint32_t out[2])       { return syscall1(sys::FB_INFO, (long)out); }
inline int  spawn(const char* prog, const char* args = "") { return (int)syscall2(sys::SPAWN, (long)prog, (long)args); }
inline int  wait(int pid)                  { return (int)syscall1(sys::WAIT, pid); }
inline long syscall3(long n, long a, long b, long c) {
    long r; asm volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory"); return r;
}
inline long write(int fd, const void* buf, size_t n) { return syscall3(sys::WRITE, fd, (long)buf, (long)n); }
inline long write(const char* s, size_t n)         { return write(1, s, n); }
inline int  open(const char* path, uint32_t flags = sys::O_READ) { return (int)syscall2(sys::OPEN, (long)path, flags); }
inline int  mkdir(const char* path)                { return (int)syscall1(sys::MKDIR, (long)path); }
inline int  unlink(const char* path)               { return (int)syscall1(sys::UNLINK, (long)path); }
inline uint64_t time()                             { return (uint64_t)syscall0(sys::TIME); }
inline int  license_info(sys::LicenseInfo* out)    { return (int)syscall1(sys::LICENSE_INFO, (long)out); }
inline long read(int fd, void* buf, size_t len)    { return syscall3(sys::READ, fd, (long)buf, (long)len); }
inline int  close(int fd)                          { return (int)syscall1(sys::CLOSE, fd); }
inline long seek(int fd, long offset, int whence) { return syscall3(sys::SEEK, fd, offset, whence); }
inline int  stat(const char* path, sys::DirEntry* out) { return (int)syscall2(sys::STAT, (long)path, (long)out); }
inline int  readdir(const char* path, uint64_t i, sys::DirEntry* out) { return (int)syscall3(sys::READDIR, (long)path, (long)i, (long)out); }

inline long syscall4(long n, long a, long b, long c, long d) {
    long r;
    register long r10 asm("r10") = d;
    asm volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10) : "rcx", "r11", "memory");
    return r;
}

inline int net_listen(uint16_t port) { return syscall1(sys::NET_LISTEN, port); }
inline int net_accept(int fd) { return syscall1(sys::NET_ACCEPT, fd); }
// Registers (or with remove = true unregisters) a project domain that resolves to 127.0.0.1.
inline int project_domain(const char* name, bool remove = false) { return (int)syscall2(sys::PROJECT_DOMAIN, (uint64_t)name, remove ? 1 : 0); }

// ---- networking (fds from connect work with read/write/close)
inline int  net_info(sys::NetInfo* out)                 { return (int)syscall1(sys::NET_INFO, (long)out); }
inline int  resolve(const char* host, uint8_t ip[4])    { return (int)syscall2(sys::NET_RESOLVE, (long)host, (long)ip); }
inline long ping(const uint8_t ip[4], uint16_t seq, uint32_t timeout_ms = 2000) { return syscall3(sys::NET_PING, (long)ip, seq, timeout_ms); }
inline int  connect(const char* host, uint16_t port, uint32_t flags = 0, uint32_t timeout_ms = 15000) {
    return (int)syscall4(sys::NET_CONNECT, (long)host, port, flags, timeout_ms);
}
long        write_all(int fd, const void* buf, size_t n);   // loops until everything is written
const char* error_text(long err);                           // Czech description of a sys::E_* code

const char* args();                    // command line arguments (one string)
int    strcmp(const char* a, const char* b);
int    strncmp(const char* a, const char* b, size_t n);

size_t strlen(const char* s);
void   print(const char* s);
int    printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
int    read_line(char* buf, int max);   // echoes input, returns length (-1 if killed)

} // namespace enoa

extern "C" {
void* memset(void* d, int c, size_t n);
void* memcpy(void* d, const void* s, size_t n);
void* malloc(size_t n);                // user/lib/malloc.cpp, heap grown with BRK
void  free(void* p);
void* calloc(size_t count, size_t size);
void* realloc(void* p, size_t n);
int   snprintf(char* buf, size_t size, const char* fmt, ...) __attribute__((format(printf, 3, 4)));   // format.cpp
int   vsnprintf(char* buf, size_t size, const char* fmt, va_list ap);
}
