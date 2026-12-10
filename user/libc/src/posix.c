/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: the POSIX calls ported programs (TinyCC, build tools) use,
   mapped onto EnoaOS system calls. */
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
#include "sys.h"

static char* env_store[32] = {
    "LUA_PATH=/lib/lua/?.lua;/lib/lua/?/init.lua;./?.lua;./?/init.lua", "LUA_CPATH=", "OS=EnoaOS", "TERM=ansi", 0
};
char** environ = env_store;

int open(const char* path, int flags, ...) {
    int sf = 0;
    switch (flags & O_ACCMODE) {
    case O_RDONLY: sf = SO_READ; break;
    case O_WRONLY: sf = SO_WRITE; break;
    default:       sf = SO_READ | SO_WRITE; break;
    }
    if (flags & O_CREAT) sf |= SO_CREATE;
    if (flags & O_TRUNC) sf |= SO_TRUNC;
    if (flags & O_APPEND) sf |= SO_APPEND;
    if ((flags & O_EXCL) && (flags & O_CREAT)) {
        struct sys_dirent e;
        if (sys2(SYS_STAT, path, &e) >= 0) { errno = EEXIST; return -1; }
    }
    return (int)__enoa_ret(sys2(SYS_OPEN, path, sf));
}
int creat(const char* path, mode_t mode) { (void)mode; return open(path, O_WRONLY | O_CREAT | O_TRUNC); }
ssize_t read(int fd, void* buf, size_t n) {
    if (fd == 0) {                                   /* keyboard: one line through stdin */
        FILE* in = stdin;
        size_t got = 0; int c;
        while (got < n && (c = fgetc(in)) != EOF) { ((char*)buf)[got++] = (char)c; if (c == '\n') break; }
        return (ssize_t)got;
    }
    return (ssize_t)__enoa_ret(sys3(SYS_READ, fd, buf, n));
}
ssize_t write(int fd, const void* buf, size_t n) { return (ssize_t)__enoa_ret(sys3(SYS_WRITE, fd, buf, n)); }
int close(int fd) { return fd <= 2 ? 0 : (int)__enoa_ret(sys1(SYS_CLOSE, fd)); }
off_t lseek(int fd, off_t off, int whence) { if (fd <= 2) { errno = ESPIPE; return -1; } return (off_t)__enoa_ret(sys3(SYS_SEEK, fd, off, whence)); }
int unlink(const char* path) { return __enoa_ret(sys1(SYS_UNLINK, path)) < 0 ? -1 : 0; }
int rmdir(const char* path) { return unlink(path); }
int mkdir(const char* path, mode_t mode) { (void)mode; return __enoa_ret(sys1(SYS_MKDIR, path)) < 0 ? -1 : 0; }
int access(const char* path, int mode) { struct sys_dirent e; (void)mode; return __enoa_ret(sys2(SYS_STAT, path, &e)) < 0 ? -1 : 0; }
char* getcwd(char* buf, size_t size) {
    static char own[256];
    if (!buf) { buf = own; size = sizeof own; }
    return __enoa_ret(sys2(SYS_GETCWD, buf, size)) < 0 ? NULL : buf;
}
int chdir(const char* path) { return __enoa_ret(sys1(SYS_CHDIR, path)) < 0 ? -1 : 0; }
int isatty(int fd) { return fd >= 0 && fd <= 2; }
unsigned sleep(unsigned s) { sys1(SYS_SLEEP_MS, (long)s * 1000); return 0; }
int usleep(unsigned long us) { sys1(SYS_SLEEP_MS, (long)((us + 999) / 1000)); return 0; }
int getpid(void) { return (int)sys0(SYS_GETPID); }
mode_t umask(mode_t m) { (void)m; return 022; }
int chmod(const char* path, mode_t mode) { (void)mode; return access(path, F_OK); }

static void fill_stat(struct stat* st, int dir, unsigned long size, long mtime) {
    memset(st, 0, sizeof *st);
    st->st_mode = dir ? (S_IFDIR | 0755) : (S_IFREG | 0644);
    st->st_size = (off_t)size; st->st_nlink = 1; st->st_blksize = 4096; st->st_blocks = (blkcnt_t)((size + 511) / 512);
    st->st_mtime = st->st_atime = st->st_ctime = mtime;
}
int stat(const char* path, struct stat* st) {
    struct sys_dirent e;
    if (__enoa_ret(sys2(SYS_STAT, path, &e)) < 0) return -1;
    fill_stat(st, (int)e.is_dir, e.size, (long)e.mtime);
    return 0;
}
int fstat(int fd, struct stat* st) {
    if (fd <= 2) { fill_stat(st, 0, 0, 0); st->st_mode = 020666; return 0; }   /* character device */
    long cur = sys3(SYS_SEEK, fd, 0, SEEK_CUR);
    long end = sys3(SYS_SEEK, fd, 0, SEEK_END);
    if (cur < 0 || end < 0) { errno = EBADF; return -1; }
    sys3(SYS_SEEK, fd, cur, SEEK_SET);
    fill_stat(st, 0, (unsigned long)end, 0);
    return 0;
}
int gettimeofday(struct timeval* tv, void* tz) {
    (void)tz;
    if (tv) { tv->tv_sec = (time_t)sys0(SYS_TIME); tv->tv_usec = (long)(sys0(SYS_UPTIME_MS) % 1000) * 1000; }
    return 0;
}

/* "." and ".." resolved against the working folder; the file need not exist */
char* realpath(const char* path, char* resolved) {
    char buf[512];
    if (path[0] == '/') snprintf(buf, sizeof buf, "%s", path);
    else { char cwd[256]; if (!getcwd(cwd, sizeof cwd)) return NULL; snprintf(buf, sizeof buf, "%s/%s", strcmp(cwd, "/") ? cwd : "", path); }
    char* out = resolved ? resolved : malloc(512);
    if (!out) { errno = ENOMEM; return NULL; }
    size_t n = 0; out[0] = 0;
    char* save = buf;
    for (char* seg; (seg = strtok(save, "/")); save = NULL) {
        if (!strcmp(seg, ".")) continue;
        if (!strcmp(seg, "..")) { while (n && out[n - 1] != '/') n--; if (n) n--; out[n] = 0; continue; }
        n += (size_t)snprintf(out + n, 512 - n, "/%s", seg);
    }
    if (!n) { out[0] = '/'; out[1] = 0; }
    return out;
}

int setenv(const char* name, const char* value, int overwrite) {
    size_t nl = strlen(name);
    int i = 0;
    for (; env_store[i]; i++)
        if (!strncmp(env_store[i], name, nl) && env_store[i][nl] == '=') { if (!overwrite) return 0; break; }
    if (i >= 31) { errno = ENOMEM; return -1; }
    char* e = malloc(nl + strlen(value) + 2);
    if (!e) { errno = ENOMEM; return -1; }
    sprintf(e, "%s=%s", name, value);
    env_store[i] = e;
    return 0;
}

/* No process replacement yet: run the program, wait, exit with its code. */
int execv(const char* path, char* const argv[]) {
    const char* prog = path;                         /* names without '/' are looked up in /bin */
    char args[1024]; size_t n = 0; args[0] = 0;
    for (int i = 1; argv && argv[i]; i++) {
        int quote = strchr(argv[i], ' ') != NULL;
        n += (size_t)snprintf(args + n, sizeof args - n, "%s%s%s%s", n ? " " : "", quote ? "\"" : "", argv[i], quote ? "\"" : "");
        if (n >= sizeof args) { errno = EINVAL; return -1; }
    }
    fflush(NULL);
    long pid = __enoa_ret(sys2(SYS_SPAWN, prog, args));
    if (pid < 0) return -1;
    exit((int)sys1(SYS_WAIT, pid));
}
int execvp(const char* file, char* const argv[]) { return execv(file, argv); }
_Noreturn void _exit(int code) { _Exit(code); }

void* mmap(void* a, size_t l, int p, int f, int fd, off_t o) { (void)a; (void)l; (void)p; (void)f; (void)fd; (void)o; errno = ENOSYS; return MAP_FAILED; }
int munmap(void* a, size_t l) { (void)a; (void)l; errno = ENOSYS; return -1; }
int mprotect(void* a, size_t l, int p) { (void)a; (void)l; (void)p; errno = ENOSYS; return -1; }

long strtoimax(const char* s, char** end, int base) { return strtol(s, end, base); }
unsigned long strtoumax(const char* s, char** end, int base) { return strtoul(s, end, base); }
