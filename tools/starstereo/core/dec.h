/*
 * DEC.H -- GCS's numbers: decimal64 (IEEE 754-2008 decimal, the General Decimal Arithmetic), done in software.
 * 16 significant digits, exponent to +-384 (down to 1e-398 with fewer digits), round half even. No floating point,
 * so every machine gives the same digits: an 8086, a 386 with no 387, Windows 11 (GCS 1, section 2.1).
 *
 * Correctly rounded, as Python's decimal module is in the same context (Context(prec=16, Emax=384, Emin=-383)):
 * + - * / sqrt exp ln log10 -- tested against it digit for digit (test/dectest.mjs). The trigonometry is in degrees
 * and is ours (Python has none): computed with more digits until its rounding is certain, so correctly rounded too.
 *
 * A value has no trailing zeros (1.50 is 1.5) and no negative zero: what a number IS, not how it was written.
 */
#ifndef DEC_H
#define DEC_H

#include "fixmath.h"

typedef struct { u32 hi, lo; short e; char neg, pad; } dec;   /* (-1)^neg * (hi*10^8 + lo) * 10^e */

enum { DEC_OK, DEC_OVERFLOW, DEC_DIVZERO, DEC_DOMAIN, DEC_BIG };   /* (BIG: a mod or div whose quotient has too many
                                                                      digits to say which whole number it is) */
/* ---- the special values (GCS 1, gcs-special-values): +-infinity and one quiet NaN, marked in the exponent (no
   finite number's exponent comes near). The standard's rules: a NaN in gives a NaN out, quietly; an operation that
   leaves the finite numbers still returns its code (OVERFLOW, DIVZERO, DOMAIN = IEEE's overflow, division by zero,
   invalid), but now also sets the result to +-inf or NaN, as the standard's default does. The caller decides whether
   the code is a flag to raise or (strict) an error. BIG is still only an error: no result is set. ---- */
#define DEC_E_INF  0x7FFF
#define DEC_E_NAN  0x7FFE
int  dec_isnan(const dec *a);
int  dec_isinf(const dec *a);                     /* either sign */
int  dec_isfinite(const dec *a);
void dec_inf(dec *r, int neg);
void dec_nan(dec *r);
int  dec_unordered(const dec *a, const dec *b);   /* 1: a NaN among them (every comparison but <> is false) */
#define DEC_TEXT 40                               /* room for any number as text (dec_text, dec_print) */

void dec_int(dec *r, long v);
int  dec_parse(const char *s, int *used, dec *r); /* 12  -0.5  1.25e-3  .5: *used the characters read (0: not a number) */
int  dec_is_zero(const dec *a);
int  dec_sign(const dec *a);                      /* -1 0 1 */
int  dec_cmp(const dec *a, const dec *b);         /* -1 0 1, exactly; a TOTAL order: -inf < finite < inf < nan (sort) */
void dec_neg(const dec *a, dec *r);
void dec_abs(const dec *a, dec *r);

int  dec_add(const dec *a, const dec *b, dec *r);
int  dec_sub(const dec *a, const dec *b, dec *r);
int  dec_mul(const dec *a, const dec *b, dec *r);
int  dec_div(const dec *a, const dec *b, dec *r);
int  dec_mod(const dec *a, const dec *b, dec *r); /* a - b*floor(a/b): the sign of b (-30 mod 360 is 330) */
int  dec_idiv(const dec *a, const dec *b, dec *r);/* floor(a/b) */
int  dec_pow(const dec *a, const dec *b, dec *r);

int  dec_sqrt(const dec *a, dec *r);
int  dec_exp(const dec *a, dec *r);
int  dec_ln(const dec *a, dec *r);
int  dec_log10(const dec *a, dec *r);
int  dec_sin(const dec *a, dec *r);               /* degrees, in and out */
int  dec_cos(const dec *a, dec *r);
int  dec_tan(const dec *a, dec *r);
int  dec_asin(const dec *a, dec *r);
int  dec_acos(const dec *a, dec *r);
int  dec_atan2(const dec *y, const dec *x, dec *r);   /* (-180, 180] */

int  dec_round(const dec *a, int n, dec *r);      /* to n decimals, half even (n < 0: to tens, hundreds ...) */
int  dec_floor(const dec *a, dec *r);
int  dec_ceil(const dec *a, dec *r);
int  dec_whole(const dec *a, long *v);            /* 1: a whole number that fits a long */

void dec_text(const dec *a, char *s);             /* the shortest form that reads back as the same number */
void dec_print(const dec *a, char *s);            /* up to 10 significant digits (print's) */
int  dec_fmt(const dec *a, int n, char *s, int size);   /* exactly n decimals (0..30); 0: no room */

void dec_from_fix(dec *r, s32 v, int shift, int decimals);   /* v / 2^shift, rounded to that many decimals */
int  dec_to_fix(const dec *a, int shift, s32 *v);           /* round(a * 2^shift); DEC_OVERFLOW past 32 bits */

#endif
