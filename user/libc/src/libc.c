/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: strings, characters, conversions, environment, time, start-up.
   malloc/free, memset/memcpy and the printf engine come from libenoa. */
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sys.h"

int errno;

long __enoa_ret(long r) {
    if (r < 0 && r > -4096) { errno = (int)-r; return -1; }
    return r;
}

/* ------------------------------------------------------------------ ctype */
int isdigit(int c) { return c >= '0' && c <= '9'; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int isalpha(int c) { return islower(c) || isupper(c); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isxdigit(int c) { return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int isspace(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
int isblank(int c) { return c == ' ' || c == '\t'; }
int iscntrl(int c) { return (c >= 0 && c < 32) || c == 127; }
int isprint(int c) { return c >= 32 && c < 127; }
int isgraph(int c) { return c > 32 && c < 127; }
int ispunct(int c) { return isgraph(c) && !isalnum(c); }
int tolower(int c) { return isupper(c) ? c + 32 : c; }
int toupper(int c) { return islower(c) ? c - 32 : c; }

/* ------------------------------------------------------------------ string */
void* memmove(void* d, const void* s, size_t n) {
    unsigned char* dp = d; const unsigned char* sp = s;
    if (dp == sp || !n) return d;
    if (dp < sp || dp >= sp + n) return memcpy(d, s, n);
    while (n--) dp[n] = sp[n];
    return d;
}
int memcmp(const void* a, const void* b, size_t n) {
    const unsigned char *x = a, *y = b;
    for (size_t i = 0; i < n; i++) if (x[i] != y[i]) return x[i] - y[i];
    return 0;
}
void* memchr(const void* s, int c, size_t n) {
    const unsigned char* p = s;
    for (size_t i = 0; i < n; i++) if (p[i] == (unsigned char)c) return (void*)(p + i);
    return NULL;
}
size_t strlen(const char* s) { const char* p = s; while (*p) p++; return (size_t)(p - s); }
size_t strnlen(const char* s, size_t max) { size_t n = 0; while (n < max && s[n]) n++; return n; }
char* strcpy(char* d, const char* s) { char* r = d; while ((*d++ = *s++)) {} return r; }
char* strncpy(char* d, const char* s, size_t n) {
    size_t i = 0;
    for (; i < n && s[i]; i++) d[i] = s[i];
    for (; i < n; i++) d[i] = 0;
    return d;
}
char* strcat(char* d, const char* s) { strcpy(d + strlen(d), s); return d; }
char* strncat(char* d, const char* s, size_t n) {
    char* e = d + strlen(d);
    while (n-- && *s) *e++ = *s++;
    *e = 0;
    return d;
}
int strcmp(const char* a, const char* b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
int strncmp(const char* a, const char* b, size_t n) {
    for (; n; n--, a++, b++) { if (*a != *b || !*a) return (unsigned char)*a - (unsigned char)*b; }
    return 0;
}
int strcoll(const char* a, const char* b) { return strcmp(a, b); }
size_t strxfrm(char* d, const char* s, size_t n) { size_t l = strlen(s); if (l < n) strcpy(d, s); return l; }
char* strchr(const char* s, int c) {
    for (;; s++) { if (*s == (char)c) return (char*)s; if (!*s) return NULL; }
}
char* strrchr(const char* s, int c) {
    const char* r = NULL;
    for (;; s++) { if (*s == (char)c) r = s; if (!*s) return (char*)r; }
}
char* strstr(const char* h, const char* n) {
    size_t l = strlen(n);
    if (!l) return (char*)h;
    for (; *h; h++) if (*h == *n && !strncmp(h, n, l)) return (char*)h;
    return NULL;
}
size_t strspn(const char* s, const char* a) { size_t n = 0; while (s[n] && strchr(a, s[n])) n++; return n; }
size_t strcspn(const char* s, const char* r) { size_t n = 0; while (s[n] && !strchr(r, s[n])) n++; return n; }
char* strpbrk(const char* s, const char* a) { s += strcspn(s, a); return *s ? (char*)s : NULL; }
char* strtok(char* s, const char* delim) {
    static char* next;
    if (!s) s = next;
    if (!s) return NULL;
    s += strspn(s, delim);
    if (!*s) { next = NULL; return NULL; }
    char* e = s + strcspn(s, delim);
    if (*e) { *e = 0; next = e + 1; } else next = NULL;
    return s;
}
char* strdup(const char* s) { size_t n = strlen(s) + 1; char* d = malloc(n); if (d) memcpy(d, s, n); return d; }

char* strerror(int e) {
    switch (e) {
    case 0: return "Success";
    case EPERM: return "Operation not permitted";
    case ENOENT: return "No such file or directory";
    case EIO: return "Input/output error";
    case EBADF: return "Bad file descriptor";
    case EAGAIN: return "Resource temporarily unavailable";
    case ENOMEM: return "Out of memory";
    case EACCES: return "Permission denied";
    case EFAULT: return "Bad address";
    case EEXIST: return "File exists";
    case ENOTDIR: return "Not a directory";
    case EISDIR: return "Is a directory";
    case EINVAL: return "Invalid argument";
    case EMFILE: return "Too many open files";
    case ENOSPC: return "No space left on device";
    case ESPIPE: return "Illegal seek";
    case EROFS: return "Read-only file system";
    case EDOM: return "Numerical argument out of domain";
    case ERANGE: return "Numerical result out of range";
    case ENOSYS: return "Function not implemented";
    case ENOTEMPTY: return "Directory not empty";
    default: return "Unknown error";
    }
}

/* ------------------------------------------------------------------ numbers */
int abs(int v) { return v < 0 ? -v : v; }
long labs(long v) { return v < 0 ? -v : v; }
long long llabs(long long v) { return v < 0 ? -v : v; }
div_t div(int a, int b) { div_t r = {a / b, a % b}; return r; }
ldiv_t ldiv(long a, long b) { ldiv_t r = {a / b, a % b}; return r; }
lldiv_t lldiv(long long a, long long b) { lldiv_t r = {a / b, a % b}; return r; }

static int digit_value(int c) {
    if (isdigit(c)) return c - '0';
    if (c >= 'a' && c <= 'z') return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    return 99;
}

/* parses into an unsigned magnitude; *neg reports a leading minus */
static unsigned long long parse_unsigned(const char* s, char** end, int base, int* neg, int* overflow) {
    const char* p = s;
    *neg = 0; *overflow = 0;
    while (isspace((unsigned char)*p)) p++;
    if (*p == '+' || *p == '-') { *neg = *p == '-'; p++; }
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && digit_value((unsigned char)p[2]) < 16) { p += 2; base = 16; }
    else if (base == 0) base = p[0] == '0' ? 8 : 10;
    unsigned long long v = 0;
    const char* start = p;
    for (; digit_value((unsigned char)*p) < base; p++) {
        unsigned d = (unsigned)digit_value((unsigned char)*p);
        if (v > (ULLONG_MAX - d) / (unsigned)base) *overflow = 1;
        v = v * (unsigned)base + d;
    }
    if (end) *end = (char*)(p == start ? s : p);
    return v;
}
unsigned long long strtoull(const char* s, char** end, int base) {
    int neg, of; unsigned long long v = parse_unsigned(s, end, base, &neg, &of);
    if (of) { errno = ERANGE; return ULLONG_MAX; }
    return neg ? 0ULL - v : v;
}
unsigned long strtoul(const char* s, char** end, int base) { return (unsigned long)strtoull(s, end, base); }
long long strtoll(const char* s, char** end, int base) {
    int neg, of; unsigned long long v = parse_unsigned(s, end, base, &neg, &of);
    if (of || (!neg && v > (unsigned long long)LLONG_MAX) || (neg && v > (unsigned long long)LLONG_MAX + 1)) {
        errno = ERANGE; return neg ? LLONG_MIN : LLONG_MAX;
    }
    return neg ? (long long)(0ULL - v) : (long long)v;
}
long strtol(const char* s, char** end, int base) { return (long)strtoll(s, end, base); }
int atoi(const char* s) { return (int)strtol(s, NULL, 10); }
long atol(const char* s) { return strtol(s, NULL, 10); }
long long atoll(const char* s) { return strtoll(s, NULL, 10); }

static long double pow_int(long double base, int e) {
    long double r = 1;
    unsigned u = e < 0 ? (unsigned)-e : (unsigned)e;
    while (u) { if (u & 1) r *= base; base *= base; u >>= 1; }
    return e < 0 ? 1 / r : r;
}

static int ci_prefix(const char* s, const char* word) {   /* case-insensitive prefix match */
    int n = 0;
    for (; word[n]; n++) if (tolower((unsigned char)s[n]) != word[n]) return 0;
    return n;
}

long double strtold(const char* s, char** end) {
    const char* p = s;
    while (isspace((unsigned char)*p)) p++;
    int neg = 0;
    if (*p == '+' || *p == '-') { neg = *p == '-'; p++; }
    int n;
    if ((n = ci_prefix(p, "infinity")) || (n = ci_prefix(p, "inf"))) {
        if (end) *end = (char*)(p + n);
        return neg ? -__builtin_infl() : __builtin_infl();
    }
    if ((n = ci_prefix(p, "nan"))) {
        p += n;
        if (*p == '(') { const char* q = p + 1; while (isalnum((unsigned char)*q) || *q == '_') q++; if (*q == ')') p = q + 1; }
        if (end) *end = (char*)p;
        return __builtin_nanl("");
    }
    unsigned long long m = 0;
    int exp = 0, digits = 0, any = 0;
    long double v;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && (isxdigit((unsigned char)p[2]) || (p[2] == '.' && isxdigit((unsigned char)p[3])))) {
        p += 2;
        for (; isxdigit((unsigned char)*p); p++, any = 1) {
            if (digits < 16) { m = m * 16 + (unsigned)digit_value((unsigned char)*p); if (m) digits++; } else exp += 4;
        }
        if (*p == '.') for (p++; isxdigit((unsigned char)*p); p++, any = 1)
            if (digits < 16) { m = m * 16 + (unsigned)digit_value((unsigned char)*p); if (m) digits++; exp -= 4; }
        if (any && (*p == 'p' || *p == 'P')) {
            const char* q = p + 1; int en = 0, e = 0;
            if (*q == '+' || *q == '-') { en = *q == '-'; q++; }
            if (isdigit((unsigned char)*q)) { for (; isdigit((unsigned char)*q); q++) if (e < 100000) e = e * 10 + (*q - '0'); exp += en ? -e : e; p = q; }
        }
        v = pow_int(2.0L, exp) * (long double)m;
    } else {
        for (; isdigit((unsigned char)*p); p++, any = 1) {
            if (digits < 19) { m = m * 10 + (unsigned)(*p - '0'); if (m) digits++; } else exp++;
        }
        if (*p == '.') for (p++; isdigit((unsigned char)*p); p++, any = 1)
            if (digits < 19) { m = m * 10 + (unsigned)(*p - '0'); if (m) digits++; exp--; }
        if (any && (*p == 'e' || *p == 'E')) {
            const char* q = p + 1; int en = 0, e = 0;
            if (*q == '+' || *q == '-') { en = *q == '-'; q++; }
            if (isdigit((unsigned char)*q)) { for (; isdigit((unsigned char)*q); q++) if (e < 100000) e = e * 10 + (*q - '0'); exp += en ? -e : e; p = q; }
        }
        if (!m) v = 0;
        else if (exp < -4900) v = 0;
        else if (exp > 4900) v = __builtin_infl();
        else if (exp < 0) v = (long double)m / pow_int(10.0L, -exp);   /* dividing keeps 10^k exact up to k = 27 */
        else v = (long double)m * pow_int(10.0L, exp);
    }
    if (!any) { if (end) *end = (char*)s; return 0; }
    if (end) *end = (char*)p;
    return neg ? -v : v;
}
double strtod(const char* s, char** end) {
    long double v = strtold(s, end);
    double d = (double)v;
    if ((d == __builtin_inf() || d == -__builtin_inf()) && v == v && v != __builtin_infl() && v != -__builtin_infl()) errno = ERANGE;
    return d;
}
float strtof(const char* s, char** end) { return (float)strtold(s, end); }
double atof(const char* s) { return strtod(s, NULL); }

static unsigned long long rand_state = 1;
int rand(void) { rand_state = rand_state * 6364136223846793005ULL + 1442695040888963407ULL; return (int)(rand_state >> 33); }
void srand(unsigned seed) { rand_state = seed; }

static void swap_bytes(char* a, char* b, size_t n) { while (n--) { char t = *a; *a++ = *b; *b++ = t; } }
void qsort(void* base, size_t n, size_t size, int (*cmp)(const void*, const void*)) {
    char* b = base;
    while (n > 1) {                               /* quicksort on the smaller side, loop on the larger */
        if (n < 8) {
            for (size_t i = 1; i < n; i++)
                for (size_t j = i; j > 0 && cmp(b + (j - 1) * size, b + j * size) > 0; j--) swap_bytes(b + (j - 1) * size, b + j * size, size);
            return;
        }
        swap_bytes(b, b + (n / 2) * size, size);  /* middle element as pivot */
        size_t i = 1, j = n - 1;
        for (;;) {
            while (i <= j && cmp(b + i * size, b) < 0) i++;
            while (j >= i && cmp(b + j * size, b) > 0) j--;
            if (i >= j) break;
            swap_bytes(b + i * size, b + j * size, size); i++; j--;
        }
        swap_bytes(b, b + j * size, size);
        if (j < n - j - 1) { qsort(b, j, size, cmp); b += (j + 1) * size; n -= j + 1; }
        else { qsort(b + (j + 1) * size, n - j - 1, size, cmp); n = j; }
    }
}
void* bsearch(const void* key, const void* base, size_t n, size_t size, int (*cmp)(const void*, const void*)) {
    const char* b = base;
    while (n) {
        const char* mid = b + (n / 2) * size;
        int c = cmp(key, mid);
        if (!c) return (void*)mid;
        if (c > 0) { b = mid + size; n -= n / 2 + 1; } else n /= 2;
    }
    return NULL;
}

/* ------------------------------------------------------------------ environment */
static char* environment[] = {
    "LUA_PATH=/lib/lua/?.lua;/lib/lua/?/init.lua;./?.lua;./?/init.lua",
    "LUA_CPATH=",
    "OS=EnoaOS",
    "TERM=ansi",
    NULL
};
char* getenv(const char* name) {
    size_t n = strlen(name);
    for (char** e = environment; *e; e++) if (!strncmp(*e, name, n) && (*e)[n] == '=') return *e + n + 1;
    return NULL;
}

int system(const char* command) {
    if (!command) return 1;                      /* a command processor exists: programs in /bin */
    char prog[96]; size_t i = 0;
    while (*command == ' ') command++;
    while (command[i] && command[i] != ' ' && i < sizeof(prog) - 1) { prog[i] = command[i]; i++; }
    prog[i] = 0;
    const char* args = command + i;
    while (*args == ' ') args++;
    fflush(NULL);
    long pid = __enoa_ret(sys2(SYS_SPAWN, prog, args));
    if (pid < 0) return -1;
    return (int)sys1(SYS_WAIT, pid);
}

/* ------------------------------------------------------------------ locale, signals */
static struct lconv c_locale = {".", "", ""};
char* setlocale(int category, const char* locale) {
    (void)category;
    if (!locale || !*locale || !strcmp(locale, "C") || !strcmp(locale, "POSIX")) return "C";
    return NULL;
}
struct lconv* localeconv(void) { return &c_locale; }
__sighandler signal(int sig, __sighandler handler) { (void)sig; (void)handler; return SIG_DFL; }
int raise(int sig) { if (sig == SIGABRT || sig == SIGTERM || sig == SIGINT) _Exit(128 + sig); return 0; }

/* ------------------------------------------------------------------ time */
static uint64_t start_ms;
time_t time(time_t* out) { time_t t = (time_t)sys0(SYS_TIME); if (out) *out = t; return t; }
clock_t clock(void) { return (clock_t)((uint64_t)sys0(SYS_UPTIME_MS) - start_ms) * (CLOCKS_PER_SEC / 1000); }
double difftime(time_t a, time_t b) { return (double)(a - b); }


static long days_from_civil(long y, int m, int d) {     /* m 1..12; days since 1970-01-01 */
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    long yoe = y - era * 400;
    long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
struct tm* gmtime_r(const time_t* tp, struct tm* t) {
    long s = *tp, days = s / 86400, rem = s % 86400;
    if (rem < 0) { rem += 86400; days--; }
    t->tm_hour = (int)(rem / 3600); t->tm_min = (int)(rem / 60 % 60); t->tm_sec = (int)(rem % 60);
    t->tm_wday = (int)((days % 7 + 11) % 7);              /* 1970-01-01 was a Thursday */
    long z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
    long doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long y = yoe + era * 400, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    int d = (int)(doy - (153 * mp + 2) / 5 + 1), m = (int)(mp < 10 ? mp + 3 : mp - 9);
    if (m <= 2) y++;
    t->tm_year = (int)(y - 1900); t->tm_mon = m - 1; t->tm_mday = d;
    t->tm_yday = (int)(days - days_from_civil(y, 1, 1));
    t->tm_isdst = 0;
    return t;
}
struct tm* localtime_r(const time_t* tp, struct tm* t) { return gmtime_r(tp, t); }
struct tm* gmtime(const time_t* tp) { static struct tm t; return gmtime_r(tp, &t); }
struct tm* localtime(const time_t* tp) { return gmtime(tp); }
time_t mktime(struct tm* t) {
    long y = t->tm_year + 1900L + t->tm_mon / 12;
    int mon = t->tm_mon % 12;
    if (mon < 0) { mon += 12; y--; }
    long days = days_from_civil(y, mon + 1, 1) + t->tm_mday - 1;
    time_t r = (time_t)(days * 86400 + t->tm_hour * 3600L + t->tm_min * 60L + t->tm_sec);
    gmtime_r(&r, t);                                       /* normalise the fields */
    return r;
}

static const char* const WDAY[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
static const char* const MON[] = {"January", "February", "March", "April", "May", "June", "July", "August",
                                  "September", "October", "November", "December"};
size_t strftime(char* s, size_t max, const char* f, const struct tm* t) {
    size_t n = 0;
#define PUT(str) do { const char* _p = (str); while (*_p) { if (n + 1 >= max) return 0; s[n++] = *_p++; } } while (0)
    char b[64];
    for (; *f; f++) {
        if (*f != '%') { if (n + 1 >= max) return 0; s[n++] = *f; continue; }
        f++;
        if (*f == 'E' || *f == 'O') f++;
        switch (*f) {
        case 'a': snprintf(b, sizeof b, "%.3s", WDAY[t->tm_wday % 7]); PUT(b); break;
        case 'A': PUT(WDAY[t->tm_wday % 7]); break;
        case 'b': case 'h': snprintf(b, sizeof b, "%.3s", MON[t->tm_mon % 12]); PUT(b); break;
        case 'B': PUT(MON[t->tm_mon % 12]); break;
        case 'c': snprintf(b, sizeof b, "%.3s %.3s %2d %02d:%02d:%02d %d", WDAY[t->tm_wday % 7], MON[t->tm_mon % 12],
                           t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec, t->tm_year + 1900); PUT(b); break;
        case 'C': snprintf(b, sizeof b, "%02d", (t->tm_year + 1900) / 100); PUT(b); break;
        case 'd': snprintf(b, sizeof b, "%02d", t->tm_mday); PUT(b); break;
        case 'D': case 'x': snprintf(b, sizeof b, "%02d/%02d/%02d", t->tm_mon + 1, t->tm_mday, t->tm_year % 100); PUT(b); break;
        case 'e': snprintf(b, sizeof b, "%2d", t->tm_mday); PUT(b); break;
        case 'F': snprintf(b, sizeof b, "%d-%02d-%02d", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday); PUT(b); break;
        case 'H': snprintf(b, sizeof b, "%02d", t->tm_hour); PUT(b); break;
        case 'I': snprintf(b, sizeof b, "%02d", t->tm_hour % 12 ? t->tm_hour % 12 : 12); PUT(b); break;
        case 'j': snprintf(b, sizeof b, "%03d", t->tm_yday + 1); PUT(b); break;
        case 'm': snprintf(b, sizeof b, "%02d", t->tm_mon + 1); PUT(b); break;
        case 'M': snprintf(b, sizeof b, "%02d", t->tm_min); PUT(b); break;
        case 'n': PUT("\n"); break;
        case 'p': PUT(t->tm_hour < 12 ? "AM" : "PM"); break;
        case 'R': snprintf(b, sizeof b, "%02d:%02d", t->tm_hour, t->tm_min); PUT(b); break;
        case 'S': snprintf(b, sizeof b, "%02d", t->tm_sec); PUT(b); break;
        case 's': { time_t r; struct tm c = *t; r = mktime(&c); snprintf(b, sizeof b, "%ld", r); PUT(b); break; }
        case 't': PUT("\t"); break;
        case 'T': case 'X': snprintf(b, sizeof b, "%02d:%02d:%02d", t->tm_hour, t->tm_min, t->tm_sec); PUT(b); break;
        case 'u': snprintf(b, sizeof b, "%d", t->tm_wday ? t->tm_wday : 7); PUT(b); break;
        case 'w': snprintf(b, sizeof b, "%d", t->tm_wday); PUT(b); break;
        case 'y': snprintf(b, sizeof b, "%02d", t->tm_year % 100); PUT(b); break;
        case 'Y': snprintf(b, sizeof b, "%d", t->tm_year + 1900); PUT(b); break;
        case 'z': PUT("+0000"); break;
        case 'Z': PUT("UTC"); break;
        case '%': PUT("%"); break;
        default: if (!*f) { f--; break; } b[0] = '%'; b[1] = *f; b[2] = 0; PUT(b); break;
        }
    }
#undef PUT
    s[n] = 0;
    return n;
}
char* asctime(const struct tm* t) {
    static char b[32];
    strftime(b, sizeof b, "%a %b %e %H:%M:%S %Y\n", t);
    return b;
}
char* ctime(const time_t* t) { return asctime(gmtime(t)); }

/* ------------------------------------------------------------------ exit, start-up */
static void (*exit_fns[32])(void);
static int exit_count;
int atexit(void (*fn)(void)) { if (exit_count == 32) return -1; exit_fns[exit_count++] = fn; return 0; }
_Noreturn void _Exit(int code) { sys1(SYS_EXIT, code); __builtin_unreachable(); }
_Noreturn void exit(int code) {
    while (exit_count) exit_fns[--exit_count]();
    fflush(NULL);
    _Exit(code);
}
_Noreturn void abort(void) { fflush(NULL); fputs("abort\n", stderr); _Exit(134); }
void __assert_fail(const char* expr, const char* file, int line) {
    fprintf(stderr, "assertion failed: %s (%s:%d)\n", expr, file, line);
    abort();
}

/* C programs are built with -Dmain=__enoa_c_main; crt0 calls this main. */
extern const char* __enoa_args;
int __enoa_c_main(int argc, char** argv);
int main(void) {
    start_ms = (uint64_t)sys0(SYS_UPTIME_MS);
    static char line[1024];
    static char* argv[64];
    int argc = 0;
    argv[argc++] = "";                            /* the kernel does not pass the program name */
    size_t n = 0;
    const char* a = __enoa_args ? __enoa_args : "";
    while (*a && argc < 63) {
        while (*a == ' ') a++;
        if (!*a) break;
        argv[argc++] = line + n;
        int quoted = 0;
        while (*a && (quoted || *a != ' ') && n < sizeof(line) - 1) {
            if (*a == '"') { quoted = !quoted; a++; continue; }
            if (*a == '\\' && quoted && (a[1] == '"' || a[1] == '\\')) a++;
            line[n++] = *a++;
        }
        line[n++] = 0;
        if (n >= sizeof(line)) break;
    }
    argv[argc] = NULL;
    exit(__enoa_c_main(argc, argv));
}
