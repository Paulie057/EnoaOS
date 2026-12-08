// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// printf-family formatting for user programs (C99 conversions).
// Flags - + space # 0, width and precision (also *), length hh h l ll z j t L,
// conversions d i u o x X c s p % f F e E g G. Floating point goes through
// x87 long double (64-bit mantissa), so up to 17 significant digits are
// exact or off by one in the last place.
#include "enoa.h"

namespace {

struct Sink {
    char* buf; size_t cap; size_t n;               // snprintf: bounded buffer
    void (*flush)(const char*, size_t, void*);     // printf: streamed output
    void* ctx;
    char tmp[256]; size_t tn;
    void put(char c) {
        if (flush) { tmp[tn++] = c; if (tn == sizeof(tmp)) { flush(tmp, tn, ctx); tn = 0; } }
        else if (n + 1 < cap) buf[n] = c;
        n++;
    }
    void puts(const char* s, size_t len) { for (size_t i = 0; i < len; i++) put(s[i]); }
    void pad(char c, int count) { for (int i = 0; i < count; i++) put(c); }
};

struct Spec { bool left, plus, space, alt, zero; int width, prec; char len; };

void emit(Sink& s, const Spec& sp, const char* prefix, const char* body, size_t blen, int zeros = 0) {
    size_t plen = 0; while (prefix[plen]) plen++;
    int total = (int)(plen + blen) + zeros;
    int fill = sp.width > total ? sp.width - total : 0;
    if (!sp.left && !sp.zero) s.pad(' ', fill);
    s.puts(prefix, plen);
    if (!sp.left && sp.zero) s.pad('0', fill);
    s.pad('0', zeros);
    s.puts(body, blen);
    if (sp.left) s.pad(' ', fill);
}

void integer(Sink& s, Spec sp, uint64_t v, bool neg, int base, bool upper) {
    char digits[72]; int n = 0;
    const char* set = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if (!(v == 0 && sp.prec == 0)) { do { digits[n++] = set[v % base]; v /= base; } while (v); }
    char body[72]; for (int i = 0; i < n; i++) body[i] = digits[n - 1 - i];
    char prefix[4] = {0}; int p = 0;
    if (neg) prefix[p++] = '-'; else if (sp.plus) prefix[p++] = '+'; else if (sp.space) prefix[p++] = ' ';
    if (sp.alt && base == 16 && n && !(n == 1 && body[0] == '0')) { prefix[p++] = '0'; prefix[p++] = upper ? 'X' : 'x'; }
    int zeros = sp.prec > n ? sp.prec - n : 0;
    if (sp.alt && base == 8 && !zeros && (n == 0 || body[0] != '0')) zeros = 1;
    if (sp.prec >= 0) sp.zero = false;
    emit(s, sp, prefix, body, n, zeros);
}

// ---- floating point
long double pow10l_(int e) {                       // 10^e, |e| <= 5000, by squaring
    long double r = 1, b = 10;
    bool inv = e < 0; unsigned u = inv ? -e : e;
    while (u) { if (u & 1) r *= b; b *= b; u >>= 1; }
    return inv ? 1 / r : r;
}

// Decimal digits of v > 0: digits[0..count) with v ~ 0.d1d2... * 10^(exp10+1).
// Produces `count` significant digits, rounded half-up at the last one.
int decimal(long double v, int count, char* digits, int* exp10) {
    int e = 0;
    // estimate the exponent: log10(v) from the binary exponent
    int bexp; { long double m = v; bexp = 0; while (m >= 2) { m /= 2; bexp++; if (bexp > 20000) break; } while (m < 1) { m *= 2; bexp--; if (bexp < -20000) break; } }
    e = (int)((long double)bexp * 0.301029995663981195L);
    long double scaled = v / pow10l_(e);
    while (scaled >= 10) { scaled /= 10; e++; }
    while (scaled < 1) { scaled *= 10; e--; }
    if (count > 40) count = 40;
    int real = count > 21 ? 21 : count;           // long double carries ~19.3 digits
    for (int i = real; i < count; i++) digits[i] = '0';
    for (int i = 0; i < real; i++) {
        int d = (int)scaled;
        if (d > 9) d = 9;
        digits[i] = (char)('0' + d);
        scaled = (scaled - d) * 10;
    }
    bool tie = scaled == 5 && real == count;       // exactly half: round to even, like glibc
    if (scaled > 5 || (scaled == 5 && (!tie || ((digits[count - 1] - '0') & 1)))) {   // round up
        int i = real - 1;
        while (i >= 0 && digits[i] == '9') digits[i--] = '0';
        if (i >= 0) digits[i]++;
        else { for (int k = real - 1; k > 0; k--) digits[k] = digits[k - 1]; digits[0] = '1'; e++; }
    }
    *exp10 = e;
    return count;
}

void floating(Sink& s, Spec sp, long double v, char conv) {
    bool upper = conv == 'F' || conv == 'E' || conv == 'G';
    char c = conv | 0x20;
    bool neg = __builtin_signbit((double)v);
    if (neg) v = -v;
    char prefix[2] = {0}; prefix[0] = neg ? '-' : sp.plus ? '+' : sp.space ? ' ' : 0;
    if (v != v || v > 1.7976931348623157e308L * 10) {
        sp.zero = false;
        const char* t = v != v ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf");
        emit(s, sp, prefix, t, 3);
        return;
    }
    int prec = sp.prec < 0 ? 6 : sp.prec;
    char body[760]; int n = 0;
    char dig[48]; int e10 = 0;
    bool strip = false;
    if (c == 'g') {
        int P = prec == 0 ? 1 : prec;
        if (P > 40) P = 40;
        if (v == 0) e10 = 0; else decimal(v, P, dig, &e10);
        if (e10 < -4 || e10 >= P) { c = 'e'; prec = P - 1; }
        else { c = 'f'; prec = P - 1 - e10; }
        strip = !sp.alt;
    }
    if (c == 'e') {
        int count = prec + 1; if (count > 40) count = 40;
        if (v == 0) { for (int i = 0; i < count; i++) dig[i] = '0'; e10 = 0; } else decimal(v, count, dig, &e10);
        body[n++] = dig[0];
        if (prec || sp.alt) body[n++] = '.';
        for (int i = 1; i <= prec; i++) body[n++] = i < count ? dig[i] : '0';
        if (strip) { while (n > 1 && body[n - 1] == '0') n--; if (body[n - 1] == '.') n--; }
        body[n++] = upper ? 'E' : 'e';
        int ex = e10; body[n++] = ex < 0 ? '-' : '+'; if (ex < 0) ex = -ex;
        if (ex >= 100) body[n++] = (char)('0' + ex / 100);
        body[n++] = (char)('0' + ex / 10 % 10); body[n++] = (char)('0' + ex % 10);
    } else {                                       // f
        if (prec > 400) prec = 400;
        // digits before the point + prec after, at most 40 significant ones
        int ip_digits;
        if (v == 0) { e10 = -1; ip_digits = 0; }
        else {
            int sig;
            decimal(v, 1, dig, &e10);
            sig = e10 + 1 + prec;                  // significant digits needed
            if (sig <= 0) { e10 = -1; v = 0; }
            else { if (sig > 40) sig = 40; decimal(v, sig, dig, &e10); }
            ip_digits = e10 + 1;
        }
        int total_sig = v == 0 ? 0 : (e10 + 1 + prec > 40 ? 40 : e10 + 1 + prec);
        auto digit_at = [&](int pos) -> char {     // pos 0 = first significant digit
            return (v != 0 && pos >= 0 && pos < total_sig) ? dig[pos] : '0';
        };
        if (ip_digits <= 0) body[n++] = '0';
        else for (int i = 0; i < ip_digits && n < 340; i++) body[n++] = digit_at(i);
        if (prec || sp.alt) body[n++] = '.';
        for (int i = 0; i < prec && n < 755; i++) body[n++] = digit_at(ip_digits + i);
        if (strip && (prec || sp.alt)) { while (body[n - 1] == '0') n--; if (body[n - 1] == '.') n--; }
    }
    emit(s, sp, prefix, body, n);
}

void hexfloat(Sink& s, Spec sp, double d, bool upper) {
    uint64_t u; __builtin_memcpy(&u, &d, 8);
    bool neg = u >> 63;
    int ex = (int)(u >> 52 & 0x7FF);
    uint64_t man = u & ((1ULL << 52) - 1);
    char prefix[4] = {0}; int p = 0;
    prefix[p++] = neg ? '-' : sp.plus ? '+' : sp.space ? ' ' : 0;
    if (!prefix[0]) p = 0;
    if (ex == 0x7FF) {
        sp.zero = false;
        const char* t = man ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf");
        emit(s, sp, prefix, t, 3);
        return;
    }
    prefix[p++] = '0'; prefix[p++] = upper ? 'X' : 'x'; prefix[p] = 0;
    int lead = 1, e2;
    if (ex == 0) { lead = 0; e2 = man ? -1022 : 0; } else e2 = ex - 1023;
    if (sp.prec >= 0 && sp.prec < 13) {                 // round to prec hex digits, ties to even
        int drop = (13 - sp.prec) * 4;
        uint64_t half = 1ULL << (drop - 1), rest = man & ((1ULL << drop) - 1);
        man >>= drop;
        if (rest > half || (rest == half && (man & 1))) man++;
        if (man >> (sp.prec * 4)) { man = 0; lead++; }
        man <<= drop;
        if (lead == 2) { lead = 1; e2++; }
    }
    const char* set = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char body[40]; int n = 0;
    body[n++] = (char)('0' + lead);
    int digits = 13;
    if (sp.prec >= 0) digits = sp.prec;
    else while (digits && !((man >> ((13 - digits) * 4)) & 0xF)) digits--;
    if (digits || sp.alt) body[n++] = '.';
    for (int i = 0; i < digits; i++) body[n++] = i < 13 ? set[(man >> ((12 - i) * 4)) & 0xF] : '0';
    body[n++] = upper ? 'P' : 'p';
    body[n++] = e2 < 0 ? '-' : '+';
    int ae = e2 < 0 ? -e2 : e2; char t[6]; int k = 0;
    do { t[k++] = (char)('0' + ae % 10); ae /= 10; } while (ae);
    while (k) body[n++] = t[--k];
    emit(s, sp, prefix, body, n);
}

int vformat(Sink& s, const char* f, va_list ap) {
    for (; *f; f++) {
        if (*f != '%') { s.put(*f); continue; }
        f++;
        Spec sp{false, false, false, false, false, 0, -1, 0};
        for (;; f++) {
            if (*f == '-') sp.left = true; else if (*f == '+') sp.plus = true; else if (*f == ' ') sp.space = true;
            else if (*f == '#') sp.alt = true; else if (*f == '0') sp.zero = true; else break;
        }
        if (*f == '*') { sp.width = va_arg(ap, int); if (sp.width < 0) { sp.left = true; sp.width = -sp.width; } f++; }
        else while (*f >= '0' && *f <= '9') sp.width = sp.width * 10 + (*f++ - '0');
        if (*f == '.') {
            f++; sp.prec = 0;
            if (*f == '*') { sp.prec = va_arg(ap, int); if (sp.prec < 0) sp.prec = -1; f++; }
            else while (*f >= '0' && *f <= '9') sp.prec = sp.prec * 10 + (*f++ - '0');
        }
        if (sp.left) sp.zero = false;
        char len = 0;
        if (*f == 'h') { len = 'h'; f++; if (*f == 'h') { len = 'H'; f++; } }
        else if (*f == 'l') { len = 'l'; f++; if (*f == 'l') f++; }
        else if (*f == 'z' || *f == 'j' || *f == 't') { len = 'l'; f++; }
        else if (*f == 'L') { len = 'L'; f++; }
        switch (*f) {
        case 'd': case 'i': {
            long long v = len == 'l' ? va_arg(ap, long) : va_arg(ap, int);
            if (len == 'h') v = (short)v; else if (len == 'H') v = (signed char)v;
            integer(s, sp, v < 0 ? 0ULL - (unsigned long long)v : (unsigned long long)v, v < 0, 10, false);
            break;
        }
        case 'u': case 'x': case 'X': case 'o': {
            unsigned long long v = len == 'l' ? va_arg(ap, unsigned long) : va_arg(ap, unsigned);
            if (len == 'h') v = (unsigned short)v; else if (len == 'H') v = (unsigned char)v;
            integer(s, sp, v, false, *f == 'o' ? 8 : *f == 'u' ? 10 : 16, *f == 'X');
            break;
        }
        case 'p': { sp.alt = true; integer(s, sp, (uint64_t)va_arg(ap, void*), false, 16, false); break; }
        case 'c': { char c = (char)va_arg(ap, int); sp.zero = false; emit(s, sp, "", &c, 1); break; }
        case 's': {
            const char* str = va_arg(ap, const char*);
            if (!str) str = "(null)";
            size_t l = 0; while (str[l] && (sp.prec < 0 || (int)l < sp.prec)) l++;
            sp.zero = false;
            emit(s, sp, "", str, l);
            break;
        }
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': {
            long double v = len == 'L' ? va_arg(ap, long double) : (long double)va_arg(ap, double);
            floating(s, sp, v, *f);
            break;
        }
        case 'a': case 'A': {
            double v = len == 'L' ? (double)va_arg(ap, long double) : va_arg(ap, double);
            hexfloat(s, sp, v, *f == 'A');
            break;
        }
        case '%': s.put('%'); break;
        case 0: f--; break;
        default: s.put('%'); s.put(*f); break;
        }
    }
    if (s.flush && s.tn) { s.flush(s.tmp, s.tn, s.ctx); s.tn = 0; }
    if (!s.flush && s.cap) s.buf[s.n < s.cap ? s.n : s.cap - 1] = 0;
    return (int)s.n;
}

void to_fd(const char* b, size_t n, void* ctx) { enoa::write_all((int)(long)ctx, b, n); }

} // namespace

extern "C" {

int vsnprintf(char* buf, size_t size, const char* fmt, va_list ap) {
    Sink s{buf, size, 0, nullptr, nullptr, {}, 0};
    return vformat(s, fmt, ap);
}

int snprintf(char* buf, size_t size, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

// streamed formatting to a callback (libc's FILE uses this)
int __enoa_vformat(void (*out)(const char*, size_t, void*), void* ctx, const char* fmt, va_list ap) {
    Sink s{nullptr, 0, 0, out, ctx, {}, 0};
    return vformat(s, fmt, ap);
}

int __enoa_vdprintf(int fd, const char* fmt, va_list ap) {
    Sink s{nullptr, 0, 0, to_fd, (void*)(long)fd, {}, 0};
    return vformat(s, fmt, ap);
}

}
