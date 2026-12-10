/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: math. Computed in x87 extended precision (64-bit mantissa)
   with the FPU's own transcendental instructions, then rounded to double. */
#include <math.h>
#include <stdint.h>

typedef long double ld;

static inline ld sqrt_l(ld x) { ld r; __asm__("fsqrt" : "=t"(r) : "0"(x)); return r; }

static inline uint64_t bits(double x) { uint64_t u; __builtin_memcpy(&u, &x, 8); return u; }
static inline double from_bits(uint64_t u) { double x; __builtin_memcpy(&x, &u, 8); return x; }

double fabs(double x) { return __builtin_fabs(x); }
double copysign(double a, double b) { return __builtin_copysign(a, b); }
double fmin(double a, double b) { return a != a ? b : b != b ? a : a < b ? a : b; }
double fmax(double a, double b) { return a != a ? b : b != b ? a : a > b ? a : b; }

double trunc(double x) {
    if (!(fabs(x) < 4503599627370496.0)) return x;           /* >= 2^52, inf or nan: already integral */
    double t = (double)(int64_t)x;
    return t == 0 ? copysign(0.0, x) : t;
}
double floor(double x) { double t = trunc(x); return t > x ? t - 1 : t; }
double ceil(double x) { double t = trunc(x); return t < x ? t + 1 : t; }
double round(double x) { double t = trunc(x); if (fabs(x - t) >= 0.5) t += copysign(1.0, x); return t; }
double modf(double x, double* ip) {
    double t = trunc(x);
    *ip = t;
    if (isinf(x)) return copysign(0.0, x);
    return copysign(x - t, x);
}

static ld fprem_l(ld x, ld y) {
    ld r;
    unsigned short sw;
    __asm__("1: fprem\n\tfnstsw %%ax\n\ttestw $0x400, %%ax\n\tjnz 1b" : "=t"(r), "=a"(sw) : "0"(x), "u"(y));
    return r;
}
double fmod(double x, double y) {
    if (y == 0 || isinf(x) || x != x || y != y) return NAN;
    if (isinf(y)) return x;
    return (double)fprem_l(x, y);
}

double frexp(double x, int* e) {
    uint64_t u = bits(x);
    int ex = (int)(u >> 52 & 0x7FF);
    if (!ex) {
        if (x == 0) { *e = 0; return x; }
        x *= 18014398509481984.0;                             /* 2^54: normalise a subnormal */
        u = bits(x); ex = (int)(u >> 52 & 0x7FF) - 54;
    } else if (ex == 0x7FF) { *e = 0; return x; }
    *e = ex - 1022;
    return from_bits((u & ~(0x7FFULL << 52)) | (1022ULL << 52));
}

static ld scale_l(ld x, ld e) { ld r; __asm__("fscale" : "=t"(r) : "0"(x), "u"(e)); return r; }
double ldexp(double x, int e) { return (double)scale_l(x, (ld)e); }
double scalbn(double x, int e) { return ldexp(x, e); }

double sqrt(double x) { double r; __asm__("sqrtsd %1, %0" : "=x"(r) : "x"(x)); return r; }   /* a builtin could call sqrt itself */
double hypot(double x, double y) { ld a = x, b = y; if (isinf(x) || isinf(y)) return INFINITY; return (double)sqrt_l(a * a + b * b); }

/* 2^x for any finite x: integer part by fscale, fraction by f2xm1 (|f| <= 1) */
static ld exp2_l(ld x) {
    if (x != x) return x;
    if (x > 20000) return __builtin_infl();
    if (x < -20000) return 0;
    ld i;
    __asm__("frndint" : "=t"(i) : "0"(x));
    ld f = x - i, r;
    __asm__("f2xm1" : "=t"(r) : "0"(f));
    return scale_l(r + 1, i);
}
static ld log2_l(ld x) { ld r; __asm__("fyl2x" : "=t"(r) : "0"(x), "u"(1.0L) : "st(1)"); return r; }   /* 1 * log2(x) */

double exp(double x) { return (double)exp2_l((ld)x * 1.44269504088896340735992468100189214L); }
double exp2(double x) { return (double)exp2_l(x); }
double expm1(double x) {
    if (fabs(x) < 1e-5) return x + x * x / 2 + x * x * x / 6;
    return (double)(exp2_l((ld)x * 1.44269504088896340735992468100189214L) - 1);
}

static double log_base(double x, ld factor) {
    if (x != x) return x;
    if (x < 0) return NAN;
    if (x == 0) return -INFINITY;
    if (isinf(x)) return x;
    return (double)(log2_l(x) * factor);
}
double log(double x) { return log_base(x, 0.693147180559945309417232121458176568L); }
double log2(double x) { return log_base(x, 1.0L); }
double log10(double x) {
    double r = log_base(x, 0.301029995663981195213738894724493027L);
    if (x > 0 && !isinf(x)) { double n = round(r); if (fabs(r - n) < 1e-15 && pow(10, n) == x) return n; }   /* exact powers of ten */
    return r;
}
double log1p(double x) { if (fabs(x) < 1e-5) return x - x * x / 2 + x * x * x / 3; return log(1 + x); }

double pow(double x, double y) {
    if (y == 0) return 1;
    if (x == 1) return 1;
    if (x != x || y != y) return NAN;
    double yi = trunc(y);
    int y_int = yi == y, y_odd = y_int && fabs(y) < 9007199254740992.0 && fmod(fabs(y), 2) == 1;
    if (isinf(y)) {
        double ax = fabs(x);
        if (ax == 1) return 1;
        return (ax > 1) == (y > 0) ? INFINITY : 0;
    }
    if (x == 0) {
        if (y > 0) return y_odd ? x : 0;
        return y_odd ? copysign(INFINITY, x) : INFINITY;
    }
    if (isinf(x)) {
        if (x > 0) return y > 0 ? INFINITY : 0;
        if (y > 0) return y_odd ? -INFINITY : INFINITY;
        return y_odd ? -0.0 : 0;
    }
    if (x < 0 && !y_int) return NAN;
    ld ax = x < 0 ? -(ld)x : (ld)x;
    ld r;
    if (y_int && fabs(y) <= 64) {                     /* exact for small integer powers */
        ld b = ax; r = 1;
        unsigned n = (unsigned)fabs(y);
        while (n) { if (n & 1) r *= b; b *= b; n >>= 1; }
        if (y < 0) r = 1 / r;
    } else r = exp2_l((ld)y * log2_l(ax));
    return (double)(x < 0 && y_odd ? -r : r);
}

double cbrt(double x) {
    if (x == 0 || x != x || isinf(x)) return x;
    ld r = exp2_l(log2_l(fabs(x)) / 3);
    r = r - (r * r * r - fabs(x)) / (3 * r * r);    /* one Newton step */
    return copysign((double)r, x);
}

static ld sin_l(ld x) { ld r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
static ld cos_l(ld x) { ld r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }
static ld reduce(ld x) {                             /* fsin/fcos need |x| < 2^63 */
    if (__builtin_fabsl(x) < 9.2e18L) return x;
    return fprem_l(x, 6.28318530717958647692528676655900577L);
}
double sin(double x) { if (isinf(x) || x != x) return NAN; return (double)sin_l(reduce(x)); }
double cos(double x) { if (isinf(x) || x != x) return NAN; return (double)cos_l(reduce(x)); }
double tan(double x) {
    if (isinf(x) || x != x) return NAN;
    ld r = reduce(x), s = sin_l(r), c = cos_l(r);
    return (double)(s / c);
}
static ld atan2_l(ld y, ld x) { ld r; __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)"); return r; }
double atan2(double y, double x) {
    if (x != x || y != y) return NAN;
    return (double)atan2_l(y, x);
}
double atan(double x) { return atan2(x, 1.0); }
double asin(double x) { if (!(fabs(x) <= 1)) return NAN; ld a = x; return (double)atan2_l(a, sqrt_l(1 - a * a)); }
double acos(double x) { if (!(fabs(x) <= 1)) return NAN; ld a = x; return (double)atan2_l(sqrt_l(1 - a * a), a); }

double sinh(double x) { if (fabs(x) < 1e-5) return x; ld e = exp2_l((ld)x * 1.44269504088896340736L); return (double)((e - 1 / e) / 2); }
double cosh(double x) { ld e = exp2_l((ld)x * 1.44269504088896340736L); return (double)((e + 1 / e) / 2); }
double tanh(double x) {
    if (fabs(x) > 30) return copysign(1.0, x);
    if (fabs(x) < 1e-5) return x;
    ld e = exp2_l(2 * (ld)x * 1.44269504088896340736L);
    return (double)((e - 1) / (e + 1));
}

float floorf(float x) { return (float)floor(x); }
float ceilf(float x) { return (float)ceil(x); }
float sqrtf(float x) { float r; __asm__("sqrtss %1, %0" : "=x"(r) : "x"(x)); return r; }
float fabsf(float x) { return __builtin_fabsf(x); }
float fmodf(float x, float y) { return (float)fmod(x, y); }
float powf(float x, float y) { return (float)pow(x, y); }
float sinf(float x) { return (float)sin(x); }
float cosf(float x) { return (float)cos(x); }

long double ldexpl(long double x, int e) { return scale_l(x, (ld)e); }
long double frexpl(long double x, int* e) { double m = frexp((double)x, e); return (ld)m; }
