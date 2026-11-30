/*
 * FIXMATH.C -- integer arithmetic for STAR30 (see FIXMATH.H).
 *
 * CORDIC works in DEGREES: the table below is atan(2^-i) in degrees, so no
 * angle is ever converted to radians on the way in. The angle register runs in
 * Q9.22 (a Q16.16 table would carry up to eight LSBs of rounding through the
 * sixteen steps). Sixteen steps leave at most 0.0018 degrees, and one
 * first-order step on the residue (sin z = z this close to 0) takes the result
 * to the last bit.
 */
#include <stdlib.h>
#include "fixmath.h"

#define CORDIC_N   16
static const s32 atan_deg[CORDIC_N] = {          /* atan(2^-i), degrees, Q9.22 */
    188743680L, 111421900L, 58872272L, 29884485L, 15000234L, 7507429L, 3754631L, 1877430L,
    938729L, 469366L, 234683L, 117342L, 58671L, 29335L, 14668L, 7334L
};
#define CORDIC_K   652032874L                    /* prod 1/sqrt(1+2^-2i), Q2.30 */
#define D2R_Q30    18740330L                     /* pi/180, Q2.30 */
#define R2D_Q22    240315917L                    /* 180/pi, Q9.22 */
#define DEG180     (180L << 16)
#define DEG90      (90L << 16)
#define DEG360     (360L << 16)

/* ---- the 64-bit operations: two instructions each on a 386 (an 8086 gets the compiler's 64-bit helpers) ---- */
#if defined(__WATCOMC__) && defined(__386__)
s32 mulsh_(s32 a, s32 b, int sh);
#pragma aux mulsh_ = \
    "imul edx"           \
    "shrd eax,edx,cl"    \
    __parm [__eax] [__edx] [__ecx] __value [__eax] __modify __exact [__eax __edx];

s32 divsh_(s32 a, s32 b, int sh);
#pragma aux divsh_ = \
    "cdq"                \
    "shld edx,eax,cl"    \
    "shl eax,cl"         \
    "idiv ebx"           \
    __parm [__eax] [__ebx] [__ecx] __value [__eax] __modify __exact [__eax __edx];

s32 accdiv_(u32 lo, s32 hi, s32 n);
#pragma aux accdiv_ = \
    "idiv ecx"           \
    __parm [__eax] [__edx] [__ecx] __value [__eax] __modify __exact [__eax __edx];

s32 mulsh(s32 a, s32 b, int sh) { return mulsh_(a, b, sh); }
static s32 divsh_raw(s32 a, s32 b, int sh) { return divsh_(a, b, sh); }
static s32 accdiv_raw(u32 lo, s32 hi, s32 n) { return accdiv_(lo, hi, n); }
#elif defined(__WATCOMC__)
/* 16-bit real mode (StarStereo 1.9): the product from four 16x16 MULs -- the compiler's general 64x64 helper is
   several times slower, and this is the counting's inner loop. Exactly (long long)a*b >> sh: the magnitude's 64-bit
   product, negated in two's complement when the signs differ, shifted arithmetically */
s32 mulsh(s32 a, s32 b, int sh)
{
    unsigned long ua = a < 0 ? 0UL - (unsigned long)a : (unsigned long)a, ub = b < 0 ? 0UL - (unsigned long)b : (unsigned long)b;
    unsigned long al = ua & 0xFFFFUL, ah = ua >> 16, bl = ub & 0xFFFFUL, bh = ub >> 16;
    unsigned long lo = al * bl, m1 = al * bh, m2 = ah * bl, hi = ah * bh, t;
    t = (lo >> 16) + (m1 & 0xFFFFUL) + (m2 & 0xFFFFUL);
    lo = (lo & 0xFFFFUL) | (t << 16);
    hi += (m1 >> 16) + (m2 >> 16) + (t >> 16);
    if ((a < 0) != (b < 0)) { lo = 0UL - lo; hi = ~hi + (lo == 0); }   /* -(hi:lo) */
    if (sh == 0) return (s32)lo;
    if (sh >= 32) return (s32)((long)hi >> (sh - 32));
    return (s32)((lo >> sh) | (hi << (32 - sh)));
}
static s32 divsh_raw(s32 a, s32 b, int sh) { return (s32)(((long long)a * ((long long)1 << sh)) / b); }
static s32 accdiv_raw(u32 lo, s32 hi, s32 n) { return (s32)((((long long)hi * 4294967296LL) + lo) / n); }
#else
/* the native test build: the same results, by the compiler's 64 bits -- and a tripwire. The 386's SHRD/SHLD take
   their count mod 32, so a shift of 32 or more is a different number in STAR30 and STAR93 than here (Lisle's
   intensity once shifted by 44: right natively, -2663 in Windows). The tests run this build; let them stop */
s32 mulsh(s32 a, s32 b, int sh) { if (sh < 0 || sh > 31) abort(); return (s32)(((long long)a * b) >> sh); }
static s32 divsh_raw(s32 a, s32 b, int sh) { if (sh < 0 || sh > 31) abort(); return (s32)(((long long)a * ((long long)1 << sh)) / b); }
static s32 accdiv_raw(u32 lo, s32 hi, s32 n) { return (s32)((((long long)hi * 4294967296LL) + lo) / n); }
#endif

static u32 uabs(s32 v) { return v < 0 ? (u32)0 - (u32)v : (u32)v; }

/* (a << sh) / b. A quotient that wouldn't fit is saturated: IDIV would
   otherwise raise a divide fault and end the program. */
s32 divsh(s32 a, s32 b, int sh)
{
    u32 ua = uabs(a), ub = uabs(b);
    int neg = (a < 0) != (b < 0);
    if (b == 0) return a == 0 ? 0 : (neg ? -0x7FFFFFFFL : 0x7FFFFFFFL);
    /* the quotient fits (|q| < 2^31) exactly when (|a| >> (31 - sh)) < |b| */
    if ((ua >> (31 - sh)) >= ub) return neg ? -0x7FFFFFFFL : 0x7FFFFFFFL;
    return divsh_raw(a, b, sh);
}

void acc_zero(acc64 *a) { a->lo = 0; a->hi = 0; }
void acc_add(acc64 *a, s32 v)
{
    u32 old = a->lo;
    a->lo += (u32)v;
    a->hi += (v < 0 ? -1 : 0) + (a->lo < old ? 1 : 0);
}
s32 acc_div(const acc64 *a, s32 n) { return n ? accdiv_raw(a->lo, a->hi, n) : 0; }

u32 isqrt32(u32 x)
{
    u32 r = 0, bit = 1UL << 30;
    while (bit > x) bit >>= 2;
    while (bit) {
        if (x >= r + bit) { x -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}

/* sqrt in Q2.30 by Newton's method from above: y <- (y + x/y) / 2 falls
   monotonically to floor(sqrt(x)); it stops when it stops falling. */
s32 frac_sqrt(s32 x)
{
    s32 y, z;
    if (x <= 0) return 0;
    y = x > FRAC_ONE ? x : FRAC_ONE;
    for (;;) {
        z = (s32)(((u32)y + (u32)divsh(x, y, 30)) >> 1);
        if (z >= y) return y;
        y = z;
    }
}

s32 deg_norm(s32 d)
{
    d %= DEG360;
    return d < 0 ? d + DEG360 : d;
}

void cordic_rot(s32 deg, s32 *cosv, s32 *sinv)
{
    s32 x = CORDIC_K, y = 0, z, t, zr, c, s;
    int i, flip = 0;
    z = deg_norm(deg);
    if (z > DEG180) z -= DEG360;                   /* (-180, 180] */
    if (z > DEG90) { z -= DEG180; flip = 1; }      /* CORDIC converges within +-99.9 degrees */
    else if (z < -DEG90) { z += DEG180; flip = 1; }
    z <<= 6;                                       /* Q16.16 -> Q9.22 */
    for (i = 0; i < CORDIC_N; i++) {
        t = x;
        if (z >= 0) { x -= y >> i; y += t >> i; z -= atan_deg[i]; }
        else        { x += y >> i; y -= t >> i; z += atan_deg[i]; }
    }
    zr = mulsh(z, D2R_Q30, 22);                    /* the residue, radians, Q2.30 */
    c = x - mulsh(y, zr, 30);
    s = y + mulsh(x, zr, 30);
    if (flip) { c = -c; s = -s; }
    *cosv = c; *sinv = s;
}

s32 cordic_atan2(s32 y, s32 x)
{
    s32 z = 0, t, add = 0;
    int i;
    if (x == 0 && y == 0) return 0;
    if (x < 0) { x = -x; y = -y; add = DEG180; }   /* now in the right half-plane */
    /* scale so the larger is in [2^27, 2^28): headroom for CORDIC's growth (x1.65), and precision */
    while (uabs(x) >= (1UL << 28) || uabs(y) >= (1UL << 28)) { x >>= 1; y >>= 1; }
    while (uabs(x) < (1UL << 27) && uabs(y) < (1UL << 27)) { x <<= 1; y <<= 1; }
    for (i = 0; i < CORDIC_N; i++) {
        t = x;
        if (y > 0) { x += y >> i; y -= t >> i; z += atan_deg[i]; }
        else       { x -= y >> i; y += t >> i; z -= atan_deg[i]; }
    }
    z += mulsh(divsh(y, x, 30), R2D_Q22, 30);      /* the residue: atan(y/x) = y/x this close to 0 */
    z = ((z + 32) >> 6) + add;                     /* Q9.22 -> Q16.16 */
    if (z > DEG180) z -= DEG360;
    if (z <= -DEG180) z += DEG360;
    return z;
}

s32 frac_acos(s32 c)
{
    if (c >= FRAC_ONE) return 0;
    if (c <= -FRAC_ONE) return DEG180;
    return cordic_atan2(frac_sqrt(FRAC_ONE - mulsh(c, c, 30)), c);
}

/* log2 by repeated squaring: normalise to [1, 2), and each squaring that
   passes 2 is one more bit of the fraction. Works in Q4.28 for headroom. */
s32 log2_frac(s32 x)
{
    u32 y = (u32)x;
    int m = 31, i;
    s32 r;
    if (x <= 0) return -0x7FFFFFFFL;
    while (!(y & (1UL << m))) m--;                 /* the top bit */
    r = (s32)(m - 30) << 16;                       /* the whole part */
    y = m >= 28 ? y >> (m - 28) : y << (28 - m);   /* [1, 2) in Q4.28 */
    for (i = 15; i >= 0; i--) {
        y = (u32)mulsh((s32)y, (s32)y, 28);
        if (y >= (2UL << 28)) { y >>= 1; r += 1L << i; }
    }
    return r;
}

#ifndef FIELD_EDITION
/* 2^f for f in [0, 1): the product of 2^(2^-i) over f's bits, Q2.30 */
static const s32 POW2[16] = {
    1518500250L, 1276901417L, 1170923762L, 1121280436L, 1097253708L, 1085434106L, 1079572136L, 1076653033L,
    1075196443L, 1074468888L, 1074105294L, 1073923544L, 1073832680L, 1073787251L, 1073764537L, 1073753181L };
s32 fix_exp2(s32 x)
{
    s32 r = FRAC_ONE, ip;
    int i;
    if (x >= FIX(15)) return 0x7FFFFFFFL;
    ip = x >> 16;                                        /* (floor, for negatives too) */
    for (i = 0; i < 16; i++) if (x & (1L << (15 - i))) r = mulsh(r, POW2[i], 30);
    /* r: 2^frac in Q2.30, in [1, 2); to Q16.16, scaled by 2^ip */
    ip += 16 - 30;
    return ip >= 0 ? r << ip : r >> -ip;
}

#endif
