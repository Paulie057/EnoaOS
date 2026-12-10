/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: math (x87 long double underneath, results rounded to double) */
#ifndef _ENOA_MATH_H
#define _ENOA_MATH_H
#define HUGE_VAL (__builtin_huge_val())
#define HUGE_VALF (__builtin_huge_valf())
#define INFINITY (__builtin_inff())
#define NAN (__builtin_nanf(""))
#define M_PI 3.14159265358979323846
#define M_E 2.7182818284590452354
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4
#define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x)
#ifdef __cplusplus
extern "C" {
#endif
double fabs(double x); double floor(double x); double ceil(double x); double trunc(double x); double round(double x);
double fmod(double x, double y); double modf(double x, double* ip); double frexp(double x, int* e); double ldexp(double x, int e);
double scalbn(double x, int e);
long double ldexpl(long double x, int e); long double frexpl(long double x, int* e);
double sqrt(double x); double cbrt(double x); double hypot(double x, double y);
double exp(double x); double exp2(double x); double expm1(double x); double log(double x); double log2(double x); double log10(double x); double log1p(double x);
double pow(double x, double y);
double sin(double x); double cos(double x); double tan(double x);
double asin(double x); double acos(double x); double atan(double x); double atan2(double y, double x);
double sinh(double x); double cosh(double x); double tanh(double x);
double fmin(double a, double b); double fmax(double a, double b); double copysign(double a, double b);
float floorf(float x); float ceilf(float x); float sqrtf(float x); float fabsf(float x); float fmodf(float x, float y);
float powf(float x, float y); float sinf(float x); float cosf(float x);
#ifdef __cplusplus
}
#endif
#endif
