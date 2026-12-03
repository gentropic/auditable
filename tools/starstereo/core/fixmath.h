/*
 * FIXMATH.H -- integer arithmetic for STAR30. No floating point anywhere:
 * the program runs on a 386SX with no coprocessor, and every machine gives
 * the same bits.
 *
 *   s32 "frac"   Q2.30: 1.0 = 1<<30, range (-2, 2). Direction cosines,
 *                tensor entries, sines and cosines.
 *   s32 "fixed"  Q16.16: 1.0 = 1<<16. Angles in DEGREES, counts, results.
 *
 * The 32x32->64 multiply and the 64/32 divide are two instructions on a
 * 386 (IMUL, IDIV); Watcom C reaches them through #pragma aux. A plain C
 * version (long long) exists only for the native test build.
 */
#ifndef FIXMATH_H
#define FIXMATH_H

#if defined(__WATCOMC__) && !defined(__386__)   /* 16-bit real mode (StarStereo 1.9): int is 16 bits there */
typedef long s32;
typedef unsigned long u32;
#else
typedef int s32;                 /* 32 bits on a 386 flat model, and on any host we test on */
typedef unsigned int u32;
#endif

#define FRAC_ONE   (1L << 30)
#define FIX_ONE    (1L << 16)
#define FIX(n)     ((s32)(n) << 16)          /* a whole number of degrees */

/* 64-bit accumulator, by hand: there is no 64-bit type in 1993 */
typedef struct { u32 lo; s32 hi; } acc64;

s32  mulsh(s32 a, s32 b, int sh);           /* (a*b) >> sh, the full product kept */
s32  divsh(s32 a, s32 b, int sh);           /* (a << sh) / b, saturating, toward zero */
void acc_zero(acc64 *a);
void acc_add(acc64 *a, s32 v);
s32  acc_div(const acc64 *a, s32 n);        /* the sum / n (it must fit 32 bits) */

s32  frac_sqrt(s32 x);                      /* Q2.30 -> Q2.30, x >= 0 */
u32  isqrt32(u32 x);                         /* floor(sqrt(x)) */

void cordic_rot(s32 deg, s32 *cosv, s32 *sinv);   /* Q16.16 deg -> Q2.30 cos, sin */
s32  cordic_atan2(s32 y, s32 x);                   /* Q2.30 y, x -> Q16.16 deg in (-180, 180] */
s32  frac_acos(s32 c);                             /* Q2.30 -> Q16.16 deg in [0, 180] */
s32  log2_frac(s32 x);                             /* Q2.30, x > 0 -> log2 x in Q16.16 */
s32  deg_norm(s32 deg);                            /* Q16.16 deg -> [0, 360) */
#ifndef FIELD_EDITION
s32  fix_exp2(s32 x);                           /* 2^x: Q16.16 in, Q16.16 out (x above -17, below 15:
                                                    past -17 its last shift would be 32 or more, which C leaves undefined) */
#endif

#endif
