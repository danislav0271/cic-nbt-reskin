/*
 * math.h for the CIC toolchain (written for this project from the C99 standard).
 *
 * openqnx does not ship the QNX maths headers. Every function declared here is exported by the
 * car's /lib/libm.so.2 (checked with `toolchain/mkstub.py --list`). Classification macros use
 * GCC built-ins, so they need no library call. On SH, long double is the same as double.
 */
#ifndef _MATH_H_INCLUDED
#define _MATH_H_INCLUDED

#ifdef __cplusplus
extern "C" {
#endif

typedef float float_t;
typedef double double_t;

#define HUGE_VAL  (__builtin_huge_val())
#define HUGE_VALF (__builtin_huge_valf())
#define HUGE_VALL (__builtin_huge_vall())
#define INFINITY  (__builtin_inff())
#define NAN       (__builtin_nanf(""))

#define FP_NAN       0
#define FP_INFINITE  1
#define FP_ZERO      2
#define FP_SUBNORMAL 3
#define FP_NORMAL    4
#define FP_ILOGB0    (-2147483647 - 1)
#define FP_ILOGBNAN  (-2147483647 - 1)
#define MATH_ERRNO     1
#define MATH_ERREXCEPT 2
#define math_errhandling MATH_ERRNO

#define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x)
#define isfinite(x)   __builtin_isfinite(x)
#define isinf(x)      __builtin_isinf_sign(x)
#define isnan(x)      __builtin_isnan(x)
#define isnormal(x)   __builtin_isnormal(x)
#define signbit(x)    __builtin_signbit(x)
#define isgreater(x, y)      __builtin_isgreater(x, y)
#define isgreaterequal(x, y) __builtin_isgreaterequal(x, y)
#define isless(x, y)         __builtin_isless(x, y)
#define islessequal(x, y)    __builtin_islessequal(x, y)
#define islessgreater(x, y)  __builtin_islessgreater(x, y)
#define isunordered(x, y)    __builtin_isunordered(x, y)

#define M_E        2.7182818284590452354
#define M_LOG2E    1.4426950408889634074
#define M_LOG10E   0.43429448190325182765
#define M_LN2      0.69314718055994530942
#define M_LN10     2.30258509299404568402
#define M_PI       3.14159265358979323846
#define M_PI_2     1.57079632679489661923
#define M_PI_4     0.78539816339744830962
#define M_1_PI     0.31830988618379067154
#define M_2_PI     0.63661977236758134308
#define M_2_SQRTPI 1.12837916709551257390
#define M_SQRT2    1.41421356237309504880
#define M_SQRT1_2  0.70710678118654752440

/* f(x) in double, float and long double */
#define _CIC_M1(n) double n(double); float n##f(float); long double n##l(long double);
/* f(x, y) */
#define _CIC_M2(n) double n(double, double); float n##f(float, float); \
	long double n##l(long double, long double);

_CIC_M1(acos) _CIC_M1(asin) _CIC_M1(atan) _CIC_M1(cos) _CIC_M1(sin) _CIC_M1(tan)
_CIC_M1(acosh) _CIC_M1(asinh) _CIC_M1(atanh) _CIC_M1(cosh) _CIC_M1(sinh) _CIC_M1(tanh)
_CIC_M1(exp) _CIC_M1(exp2) _CIC_M1(expm1) _CIC_M1(log) _CIC_M1(log10) _CIC_M1(log1p)
_CIC_M1(log2) _CIC_M1(logb) _CIC_M1(cbrt) _CIC_M1(fabs) _CIC_M1(sqrt) _CIC_M1(erf)
_CIC_M1(erfc) _CIC_M1(lgamma) _CIC_M1(tgamma) _CIC_M1(ceil) _CIC_M1(floor)
_CIC_M1(nearbyint) _CIC_M1(rint) _CIC_M1(round) _CIC_M1(trunc)
_CIC_M2(atan2) _CIC_M2(copysign) _CIC_M2(fdim) _CIC_M2(fmax) _CIC_M2(fmin) _CIC_M2(fmod)
_CIC_M2(hypot) _CIC_M2(nextafter) _CIC_M2(pow) _CIC_M2(remainder)

#undef _CIC_M1
#undef _CIC_M2

double fma(double, double, double);
float fmaf(float, float, float);
long double fmal(long double, long double, long double);
double frexp(double, int *);
float frexpf(float, int *);
long double frexpl(long double, int *);
double ldexp(double, int);
float ldexpf(float, int);
long double ldexpl(long double, int);
double modf(double, double *);
float modff(float, float *);
long double modfl(long double, long double *);
double scalbn(double, int);
float scalbnf(float, int);
long double scalbnl(long double, int);
double scalbln(double, long);
float scalblnf(float, long);
long double scalblnl(long double, long);
int ilogb(double);
int ilogbf(float);
int ilogbl(long double);
long lrint(double);
long lrintf(float);
long lrintl(long double);
long lround(double);
long lroundf(float);
long lroundl(long double);
long long llrint(double);
long long llrintf(float);
long long llrintl(long double);
long long llround(double);
long long llroundf(float);
long long llroundl(long double);
double remquo(double, double, int *);
float remquof(float, float, int *);
long double remquol(long double, long double, int *);
double nan(const char *);
float nanf(const char *);
long double nanl(const char *);
double nexttoward(double, long double);
float nexttowardf(float, long double);
long double nexttowardl(long double, long double);

#ifdef __cplusplus
}
#endif

#endif /* _MATH_H_INCLUDED */
