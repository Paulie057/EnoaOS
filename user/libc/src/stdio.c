/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: buffered streams.
   stdin reads the keyboard a line at a time with an editable line
   (arrows, Home/End, Delete, Backspace, history on Up/Down, Ctrl+D = end
   of input on an empty line). stdout is line buffered, stderr unbuffered. */
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sys.h"

enum { F_READ = 1, F_WRITE = 2, F_EOF = 4, F_ERR = 8, F_TTY = 16, F_APPEND = 32 };
enum { LAST_NONE, LAST_READ, LAST_WRITE };

struct __enoa_file {
    int fd;
    int flags;
    int mode;                    /* _IOFBF, _IOLBF, _IONBF */
    int last;                    /* last operation, to switch between reading and writing */
    unsigned char* buf; size_t cap;
    size_t rpos, rlen;           /* read buffer window */
    size_t wlen;                 /* bytes waiting to be written */
    int unget;                   /* ungetc slot, -1 empty */
    char* tmpname;               /* tmpfile(): removed on close */
    int own_buf;
    struct __enoa_file* next;
};

static unsigned char in_buf[1024], out_buf[1024];
static FILE f_in  = { 0, F_READ | F_TTY, _IOLBF, LAST_NONE, in_buf, sizeof in_buf, 0, 0, 0, -1, NULL, 0, NULL };
static FILE f_out = { 1, F_WRITE | F_TTY, _IOLBF, LAST_NONE, out_buf, sizeof out_buf, 0, 0, 0, -1, NULL, 0, NULL };
static FILE f_err = { 2, F_WRITE | F_TTY, _IONBF, LAST_NONE, NULL, 0, 0, 0, 0, -1, NULL, 0, NULL };
FILE* stdin = &f_in;
FILE* stdout = &f_out;
FILE* stderr = &f_err;
static FILE* open_files;          /* fopen'd streams, for fflush(NULL) */

/* ------------------------------------------------------------------ low level */
static int write_out(FILE* f, const void* p, size_t n) {
    const char* c = p;
    while (n) {
        long w = sys3(SYS_WRITE, f->fd, c, n);
        if (w <= 0) { if (w < 0) errno = (int)-w; f->flags |= F_ERR; return -1; }
        c += w; n -= (size_t)w;
    }
    return 0;
}
static int flush_write(FILE* f) {
    if (!f->wlen) return 0;
    size_t n = f->wlen; f->wlen = 0;
    return write_out(f, f->buf, n);
}

/* the keyboard line editor behind stdin */
#define HISTORY 32
static char* history[HISTORY];
static int history_count;

static void tty(const char* s, size_t n) { sys3(SYS_WRITE, 1, s, n); }
static void tty_s(const char* s) { tty(s, strlen(s)); }
static int chars(const char* s, size_t n) { int c = 0; for (size_t i = 0; i < n; i++) if (((unsigned char)s[i] & 0xC0) != 0x80) c++; return c; }
static void move_left(int n) { if (n > 0) { char b[16]; int l = snprintf(b, sizeof b, "\x1b[%dD", n); tty(b, (size_t)l); } }

static long edit_line(char* line, size_t max) {
    size_t len = 0, pos = 0;
    int hist = history_count;               /* history position; == count is the line being typed */
    char saved[1024]; size_t saved_len = 0;
    fflush(stdout);
    for (;;) {
        long c = sys1(SYS_READ_CHAR, 0);
        if (c < 0) return -1;
        int redraw_from = -1;                  /* byte offset to repaint from, cursor is there */
        if (c == 27) {
            long b = sys1(SYS_READ_CHAR, 1);
            if (b != '[') continue;
            char seq[8]; int sl = 0;
            for (;;) { long x = sys1(SYS_READ_CHAR, 1); if (x < 0) break; if (sl < 7) seq[sl++] = (char)x; if ((x >= 'A' && x <= 'Z') || x == '~') break; }
            if (!sl) continue;
            char k = seq[sl - 1];
            if (k == 'D' && pos) { size_t p = pos; do p--; while (p && ((unsigned char)line[p] & 0xC0) == 0x80); move_left(chars(line + p, pos - p)); pos = p; }
            else if (k == 'C' && pos < len) { size_t p = pos + 1; while (p < len && ((unsigned char)line[p] & 0xC0) == 0x80) p++; tty(line + pos, p - pos); pos = p; }
            else if (k == 'H' || (k == '~' && (seq[0] == '1' || seq[0] == '7'))) { move_left(chars(line, pos)); pos = 0; }
            else if (k == 'F' || (k == '~' && (seq[0] == '4' || seq[0] == '8'))) { tty(line + pos, len - pos); pos = len; }
            else if (k == '~' && seq[0] == '3' && pos < len) {
                size_t p = pos + 1; while (p < len && ((unsigned char)line[p] & 0xC0) == 0x80) p++;
                memmove(line + pos, line + p, len - p); len -= p - pos; redraw_from = (int)pos;
            } else if ((k == 'A' && hist > 0) || (k == 'B' && hist < history_count)) {
                if (hist == history_count) { memcpy(saved, line, len); saved_len = len; }
                hist += k == 'A' ? -1 : 1;
                const char* src = hist == history_count ? saved : history[hist];
                size_t sl2 = hist == history_count ? saved_len : strlen(src);
                if (sl2 > max - 1) sl2 = max - 1;
                move_left(chars(line, pos));
                memcpy(line, src, sl2); len = sl2; pos = 0; redraw_from = 0;
                tty(line, len); pos = len; tty_s("\x1b[K");
                continue;
            }
        } else if (c == '\n' || c == '\r') {
            tty(line + pos, len - pos); tty_s("\n");
            if (len) {
                if (history_count && !strncmp(history[history_count - 1], line, len) && !history[history_count - 1][len]) {}
                else {
                    if (history_count == HISTORY) { free(history[0]); memmove(history, history + 1, sizeof(char*) * (HISTORY - 1)); history_count--; }
                    char* h = malloc(len + 1);
                    if (h) { memcpy(h, line, len); h[len] = 0; history[history_count++] = h; }
                }
            }
            line[len++] = '\n';
            return (long)len;
        } else if (c == 4) {                       /* Ctrl+D */
            if (!len) { tty_s("\n"); return 0; }
        } else if (c == 8 || c == 127) {
            if (pos) {
                size_t p = pos; do p--; while (p && ((unsigned char)line[p] & 0xC0) == 0x80);
                move_left(chars(line + p, pos - p));
                memmove(line + p, line + pos, len - pos); len -= pos - p; pos = p; redraw_from = (int)pos;
            }
        } else if (c == 1) { move_left(chars(line, pos)); pos = 0; }                 /* Ctrl+A */
        else if (c == 5) { tty(line + pos, len - pos); pos = len; }                   /* Ctrl+E */
        else if (c == 21) { move_left(chars(line, pos)); memmove(line, line + pos, len - pos); len -= pos; pos = 0; redraw_from = 0; } /* Ctrl+U */
        else if (c >= 32 && c != 127 && len + 2 < max) {
            memmove(line + pos + 1, line + pos, len - pos);
            line[pos] = (char)c; len++;
            size_t p = pos; pos++;
            /* the rest of a UTF-8 character follows at once */
            int need = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
            while (need-- > 0 && len + 2 < max) {
                long b = sys1(SYS_READ_CHAR, 0); if (b < 0) return -1;
                memmove(line + pos + 1, line + pos, len - pos); line[pos++] = (char)b; len++;
            }
            if (pos == len) { tty(line + p, pos - p); continue; }
            tty(line + p, pos - p); redraw_from = (int)pos;
        }
        if (redraw_from >= 0) {
            tty(line + redraw_from, len - (size_t)redraw_from); tty_s("\x1b[K");
            move_left(chars(line + redraw_from, len - (size_t)redraw_from));
            (void)0;
        }
    }
}

static int fill(FILE* f) {
    if (f->flags & F_EOF) return -1;
    if (f == stdin || f->fd == 0) {
        if (f == stdin) fflush(stdout);
        long n = edit_line((char*)f->buf, f->cap);
        if (n <= 0) { f->flags |= n < 0 ? F_ERR : F_EOF; return -1; }
        f->rpos = 0; f->rlen = (size_t)n;
        return 0;
    }
    long n = sys3(SYS_READ, f->fd, f->buf, f->cap);
    if (n <= 0) { if (n < 0) { errno = (int)-n; f->flags |= F_ERR; } else f->flags |= F_EOF; return -1; }
    f->rpos = 0; f->rlen = (size_t)n;
    return 0;
}

/* before reading after a write, or writing after a read, sync the position */
static int to_read(FILE* f) {
    if (!(f->flags & F_READ)) { f->flags |= F_ERR; errno = EBADF; return -1; }
    if (f->last == LAST_WRITE && flush_write(f)) return -1;
    f->last = LAST_READ;
    return 0;
}
static int to_write(FILE* f) {
    if (!(f->flags & F_WRITE)) { f->flags |= F_ERR; errno = EBADF; return -1; }
    if (f->last == LAST_READ) {
        long back = (long)(f->rlen - f->rpos) + (f->unget >= 0);
        if (back && f->fd > 2) sys3(SYS_SEEK, f->fd, -back, SEEK_CUR);
        f->rpos = f->rlen = 0; f->unget = -1;
    }
    f->last = LAST_WRITE;
    return 0;
}

/* ------------------------------------------------------------------ open / close */
static int parse_mode(const char* m, int* sys_flags) {
    int fl;
    switch (*m) {
    case 'r': fl = F_READ; *sys_flags = SO_READ; break;
    case 'w': fl = F_WRITE; *sys_flags = SO_WRITE | SO_CREATE | SO_TRUNC; break;
    case 'a': fl = F_WRITE | F_APPEND; *sys_flags = SO_WRITE | SO_CREATE | SO_APPEND; break;
    default: return -1;
    }
    for (m++; *m; m++) {
        if (*m == '+') { fl |= F_READ | F_WRITE; *sys_flags |= SO_READ | SO_WRITE; }
        else if (*m != 'b' && *m != 't' && *m != 'x' && *m != 'e') return -1;
    }
    return fl;
}

static FILE* open_into(FILE* f, const char* path, const char* mode) {
    int sf, fl = parse_mode(mode, &sf);
    if (fl < 0) { errno = EINVAL; return NULL; }
    long fd = __enoa_ret(sys2(SYS_OPEN, path, sf));
    if (fd < 0) return NULL;
    f->fd = (int)fd; f->flags = fl; f->mode = _IOFBF; f->last = LAST_NONE;
    f->rpos = f->rlen = f->wlen = 0; f->unget = -1;
    if (!f->buf) { f->buf = malloc(BUFSIZ); f->cap = BUFSIZ; f->own_buf = 1; }
    if (!f->buf) { sys1(SYS_CLOSE, fd); errno = ENOMEM; return NULL; }
    return f;
}

FILE* fopen(const char* path, const char* mode) {
    FILE* f = calloc(1, sizeof(FILE));
    if (!f) { errno = ENOMEM; return NULL; }
    if (!open_into(f, path, mode)) { free(f); return NULL; }
    f->next = open_files; open_files = f;
    return f;
}

static int close_fd(FILE* f) {
    int r = fflush(f);
    if (f->fd > 2) { if (sys1(SYS_CLOSE, f->fd) < 0) r = EOF; }
    if (f->tmpname) { sys1(SYS_UNLINK, f->tmpname); free(f->tmpname); f->tmpname = NULL; }
    return r;
}

int fclose(FILE* f) {
    int r = close_fd(f);
    if (f == stdin || f == stdout || f == stderr) { f->flags = 0; return r; }
    for (FILE** p = &open_files; *p; p = &(*p)->next) if (*p == f) { *p = f->next; break; }
    if (f->own_buf) free(f->buf);
    free(f);
    return r;
}

FILE* freopen(const char* path, const char* mode, FILE* f) {
    if (!path) {                                  /* change mode only: allowed as a no-op */
        int sf; if (parse_mode(mode, &sf) < 0) { errno = EINVAL; return NULL; }
        clearerr(f); return f;
    }
    close_fd(f);
    if (f == stdin || f == stdout || f == stderr) {
        if (f->buf == in_buf || f->buf == out_buf || !f->buf) { f->buf = NULL; f->own_buf = 0; }
        if (!open_into(f, path, mode)) return NULL;
        return f;
    }
    return open_into(f, path, mode);
}

int fflush(FILE* f) {
    if (!f) {
        int r = 0;
        if (fflush(stdout)) r = EOF;
        if (fflush(stderr)) r = EOF;
        for (FILE* p = open_files; p; p = p->next) if (fflush(p)) r = EOF;
        return r;
    }
    if (f->last == LAST_WRITE && flush_write(f)) return EOF;
    if (f->last == LAST_READ && f->fd > 2) {      /* discard read-ahead and seek back to the logical position */
        long back = (long)(f->rlen - f->rpos) + (f->unget >= 0);
        if (back) sys3(SYS_SEEK, f->fd, -back, SEEK_CUR);
        f->rpos = f->rlen = 0; f->unget = -1;
    }
    return 0;
}

int setvbuf(FILE* f, char* buf, int mode, size_t size) {
    if (mode != _IOFBF && mode != _IOLBF && mode != _IONBF) return -1;
    fflush(f);
    f->mode = mode;
    if (buf && size) { if (f->own_buf) free(f->buf); f->buf = (unsigned char*)buf; f->cap = size; f->own_buf = 0; }
    else if (mode != _IONBF && !f->buf) { f->buf = malloc(BUFSIZ); f->cap = BUFSIZ; f->own_buf = 1; }
    return 0;
}
void setbuf(FILE* f, char* buf) { setvbuf(f, buf, buf ? _IOFBF : _IONBF, BUFSIZ); }

/* ------------------------------------------------------------------ reading */
int fgetc(FILE* f) {
    if (to_read(f)) return EOF;
    if (f->unget >= 0) { int c = f->unget; f->unget = -1; return c; }
    if (f->rpos == f->rlen && fill(f)) return EOF;
    return f->buf[f->rpos++];
}
int getc(FILE* f) { return fgetc(f); }
int getchar(void) { return fgetc(stdin); }
int ungetc(int c, FILE* f) {
    if (c == EOF || f->unget >= 0) return EOF;
    f->unget = (unsigned char)c;
    f->flags &= ~F_EOF;
    return (unsigned char)c;
}

size_t fread(void* p, size_t size, size_t n, FILE* f) {
    size_t want = size * n, got = 0;
    if (!want || to_read(f)) return 0;
    unsigned char* d = p;
    if (f->unget >= 0) { d[got++] = (unsigned char)f->unget; f->unget = -1; }
    while (got < want) {
        if (f->rpos < f->rlen) {
            size_t k = f->rlen - f->rpos; if (k > want - got) k = want - got;
            memcpy(d + got, f->buf + f->rpos, k); f->rpos += k; got += k; continue;
        }
        if (want - got >= f->cap && f != stdin && f->fd != 0) {   /* large reads go straight through */
            long r = sys3(SYS_READ, f->fd, d + got, want - got);
            if (r <= 0) { if (r < 0) { errno = (int)-r; f->flags |= F_ERR; } else f->flags |= F_EOF; break; }
            got += (size_t)r; continue;
        }
        if (fill(f)) break;
    }
    return got / size;
}

char* fgets(char* s, int n, FILE* f) {
    if (n <= 0) return NULL;
    int i = 0;
    while (i < n - 1) {
        int c = fgetc(f);
        if (c == EOF) break;
        s[i++] = (char)c;
        if (c == '\n') break;
    }
    if (!i) return NULL;
    s[i] = 0;
    return s;
}

/* ------------------------------------------------------------------ writing */
size_t fwrite(const void* p, size_t size, size_t n, FILE* f) {
    size_t total = size * n;
    if (!total || to_write(f)) return 0;
    const unsigned char* c = p;
    if (f->mode == _IONBF || !f->buf) return write_out(f, c, total) ? 0 : n;
    if (total >= f->cap) {                        /* bypass the buffer for big writes */
        if (flush_write(f) || write_out(f, c, total)) return 0;
        return n;
    }
    if (f->wlen + total > f->cap && flush_write(f)) return 0;
    memcpy(f->buf + f->wlen, c, total); f->wlen += total;
    if (f->mode == _IOLBF && memchr(c, '\n', total) && flush_write(f)) return 0;
    return n;
}
int fputc(int c, FILE* f) { unsigned char b = (unsigned char)c; return fwrite(&b, 1, 1, f) == 1 ? b : EOF; }
int putc(int c, FILE* f) { return fputc(c, f); }
int putchar(int c) { return fputc(c, stdout); }
int fputs(const char* s, FILE* f) { size_t n = strlen(s); return fwrite(s, 1, n, f) == n || !n ? 0 : EOF; }
int puts(const char* s) { if (fputs(s, stdout) == EOF) return EOF; return fputc('\n', stdout) == EOF ? EOF : 0; }

int __enoa_vformat(void (*out)(const char*, size_t, void*), void* ctx, const char* fmt, va_list ap);
static void to_file(const char* b, size_t n, void* ctx) { fwrite(b, 1, n, (FILE*)ctx); }
int vfprintf(FILE* f, const char* fmt, va_list ap) {
    int n = __enoa_vformat(to_file, f, fmt, ap);
    return (f->flags & F_ERR) ? -1 : n;
}
int vprintf(const char* fmt, va_list ap) { return vfprintf(stdout, fmt, ap); }
int fprintf(FILE* f, const char* fmt, ...) { va_list ap; va_start(ap, fmt); int n = vfprintf(f, fmt, ap); va_end(ap); return n; }
int printf(const char* fmt, ...) { va_list ap; va_start(ap, fmt); int n = vfprintf(stdout, fmt, ap); va_end(ap); return n; }
int vsprintf(char* s, const char* fmt, va_list ap) { return vsnprintf(s, (size_t)INT32_MAX, fmt, ap); }
int sprintf(char* s, const char* fmt, ...) { va_list ap; va_start(ap, fmt); int n = vsprintf(s, fmt, ap); va_end(ap); return n; }

/* ------------------------------------------------------------------ positioning, state */
long ftell(FILE* f) {
    if (f->fd <= 2) { errno = ESPIPE; return -1; }
    long pos = __enoa_ret(sys3(SYS_SEEK, f->fd, 0, SEEK_CUR));
    if (pos < 0) return -1;
    if (f->last == LAST_READ) pos -= (long)(f->rlen - f->rpos) + (f->unget >= 0);
    if (f->last == LAST_WRITE) pos += (long)f->wlen;
    return pos;
}
int fseek(FILE* f, long off, int whence) {
    if (f->fd <= 2) { errno = ESPIPE; return -1; }
    if (whence == SEEK_CUR) { long cur = ftell(f); if (cur < 0) return -1; off += cur; whence = SEEK_SET; }
    if (f->last == LAST_WRITE && flush_write(f)) return -1;
    f->rpos = f->rlen = 0; f->unget = -1; f->last = LAST_NONE;
    if (__enoa_ret(sys3(SYS_SEEK, f->fd, off, whence)) < 0) return -1;
    f->flags &= ~F_EOF;
    return 0;
}
void rewind(FILE* f) { fseek(f, 0, SEEK_SET); clearerr(f); }
int fgetpos(FILE* f, fpos_t* p) { long v = ftell(f); if (v < 0) return -1; *p = v; return 0; }
int fsetpos(FILE* f, const fpos_t* p) { return fseek(f, *p, SEEK_SET); }
int feof(FILE* f) { return (f->flags & F_EOF) != 0; }
int ferror(FILE* f) { return (f->flags & F_ERR) != 0; }
void clearerr(FILE* f) { f->flags &= ~(F_EOF | F_ERR); }

/* ------------------------------------------------------------------ files */
int remove(const char* path) { return __enoa_ret(sys1(SYS_UNLINK, path)) < 0 ? -1 : 0; }

int rename(const char* from, const char* to) {
    /* no rename in the VFS yet: copy, then delete the original */
    struct sys_dirent st;
    if (__enoa_ret(sys2(SYS_STAT, from, &st)) < 0) return -1;
    if (st.is_dir) { errno = EISDIR; return -1; }
    FILE* in = fopen(from, "rb");
    if (!in) return -1;
    FILE* out = fopen(to, "wb");
    if (!out) { fclose(in); return -1; }
    char buf[4096]; size_t n; int bad = 0;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) if (fwrite(buf, 1, n, out) != n) { bad = 1; break; }
    if (ferror(in)) bad = 1;
    fclose(in);
    if (fclose(out) || bad) { remove(to); if (!errno) errno = EIO; return -1; }
    return remove(from);
}

char* tmpnam(char* s) {
    static char b[L_tmpnam];
    static unsigned counter;
    if (!s) s = b;
    sys1(SYS_MKDIR, "/tmp");
    for (int tries = 0; tries < 100; tries++) {
        struct sys_dirent st;
        snprintf(s, L_tmpnam, "/tmp/t%lu_%u", (unsigned long)sys0(SYS_UPTIME_MS) % 100000, counter++);
        if (sys2(SYS_STAT, s, &st) < 0) return s;
    }
    return NULL;
}
FILE* tmpfile(void) {
    char name[L_tmpnam];
    if (!tmpnam(name)) return NULL;
    FILE* f = fopen(name, "w+");
    if (f) f->tmpname = strdup(name);
    return f;
}

void perror(const char* s) {
    if (s && *s) fprintf(stderr, "%s: %s\n", s, strerror(errno));
    else fprintf(stderr, "%s\n", strerror(errno));
}

FILE* fdopen(int fd, const char* mode) {
    int sf, fl = parse_mode(mode, &sf);
    if (fl < 0) { errno = EINVAL; return NULL; }
    FILE* f = calloc(1, sizeof(FILE));
    if (!f) { errno = ENOMEM; return NULL; }
    f->fd = fd; f->flags = fl & ~F_APPEND; f->mode = _IOFBF; f->unget = -1;
    f->buf = malloc(BUFSIZ); f->cap = BUFSIZ; f->own_buf = 1;
    if (!f->buf) { free(f); errno = ENOMEM; return NULL; }
    f->next = open_files; open_files = f;
    return f;
}
int fileno(FILE* f) { return f->fd; }
