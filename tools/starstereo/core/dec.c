/* DEC.C -- decimal64 in software (DEC.H). Whole numbers of up to 160 digits in limbs of four (base 10000, so a
   limb's product fits 32 bits); a working value is such a number times a power of ten. Every result is worked out
   with digits to spare and rounded ONCE, half even: exactly when the operation is exact (+ - * and the reductions),
   with a "sticky" last digit standing for what was left over when not (/ sqrt), and for exp, ln and the angles
   with more and more digits until both ends of the error bound round to the same 16 (Ziv's way). */
#include <stdio.h>
#include <string.h>
#include "dec.h"

#define BASE 10000UL
#define BN_N 40                                   /* 160 digits */
typedef struct { int n; u32 d[BN_N]; } bn;        /* little-endian limbs; n 0 is zero; d[n-1] never 0 */
/* ---- the special values (DEC.H) ---- */
int dec_isnan(const dec *a) { return a->e == DEC_E_NAN; }
int dec_isinf(const dec *a) { return a->e == DEC_E_INF; }
int dec_isfinite(const dec *a) { return a->e != DEC_E_NAN && a->e != DEC_E_INF; }
void dec_inf(dec *r, int neg) { r->hi = r->lo = 0; r->e = DEC_E_INF; r->neg = (char)(neg ? 1 : 0); r->pad = 0; }
void dec_nan(dec *r) { r->hi = r->lo = 0; r->e = DEC_E_NAN; r->neg = 0; r->pad = 0; }
int dec_unordered(const dec *a, const dec *b) { return dec_isnan(a) || dec_isnan(b); }

typedef struct { int neg, e; bn c; } xd;          /* (-1)^neg * c * 10^e, any number of digits */

static int ovf;                                   /* a limb count past BN_N (can't happen at the precisions used) */

/* ---- whole numbers ---- */
static void bn_norm(bn *a) { while (a->n > 0 && !a->d[a->n - 1]) a->n--; }
static void bn_u(bn *a, u32 v) { a->n = 0; while (v) { a->d[a->n++] = v % BASE; v /= BASE; } }
static int ndig4(u32 v) { return v >= 1000 ? 4 : v >= 100 ? 3 : v >= 10 ? 2 : 1; }
static int bn_digits(const bn *a) { return a->n ? (a->n - 1) * 4 + ndig4(a->d[a->n - 1]) : 0; }
static int bn_cmp(const bn *a, const bn *b)
{
    int i;
    if (a->n != b->n) return a->n < b->n ? -1 : 1;
    for (i = a->n - 1; i >= 0; i--) if (a->d[i] != b->d[i]) return a->d[i] < b->d[i] ? -1 : 1;
    return 0;
}
static void bn_add(bn *r, const bn *a, const bn *b)
{
    int i, n = a->n > b->n ? a->n : b->n;
    u32 c = 0, s;
    for (i = 0; i < n; i++) {
        s = (i < a->n ? a->d[i] : 0) + (i < b->n ? b->d[i] : 0) + c;
        r->d[i] = s % BASE; c = s / BASE;
    }
    if (c) { if (n >= BN_N) { ovf = 1; n--; } r->d[n++] = c; }
    r->n = n;
}
static void bn_sub(bn *r, const bn *a, const bn *b)  /* a >= b */
{
    int i;
    s32 s, br = 0;
    for (i = 0; i < a->n; i++) {
        s = (s32)a->d[i] - (s32)(i < b->n ? b->d[i] : 0) - br;
        if (s < 0) { s += (s32)BASE; br = 1; } else br = 0;
        r->d[i] = (u32)s;
    }
    r->n = a->n;
    bn_norm(r);
}
static void bn_mul(bn *r, const bn *a, const bn *b)
{
    bn t;
    int i, j, k;
    u32 c, s;
    if (!a->n || !b->n) { r->n = 0; return; }
    t.n = a->n + b->n;
    if (t.n > BN_N) { ovf = 1; r->n = 0; return; }
    for (i = 0; i < t.n; i++) t.d[i] = 0;
    for (i = 0; i < a->n; i++) {
        c = 0;
        for (j = 0; j < b->n; j++) { s = t.d[i + j] + a->d[i] * b->d[j] + c; t.d[i + j] = s % BASE; c = s / BASE; }
        for (k = i + b->n; c; k++) { s = t.d[k] + c; t.d[k] = s % BASE; c = s / BASE; }
    }
    bn_norm(&t);
    *r = t;
}
static void bn_mul_small(bn *r, const bn *a, u32 m)  /* m <= 100000 */
{
    int i, n = a->n;
    u32 c = 0, s;
    for (i = 0; i < n; i++) { s = a->d[i] * m + c; r->d[i] = s % BASE; c = s / BASE; }
    while (c) { if (n >= BN_N) { ovf = 1; break; } r->d[n++] = c % BASE; c /= BASE; }
    r->n = n;
    bn_norm(r);
}
static u32 bn_div_small(bn *q, const bn *a, u32 d)  /* d <= 400000: the remainder */
{
    int i;
    u32 r = 0, s;
    q->n = a->n;
    for (i = a->n - 1; i >= 0; i--) { s = r * BASE + a->d[i]; q->d[i] = s / d; r = s % d; }
    bn_norm(q);
    return r;
}
static void bn_shl10(bn *r, const bn *a, int k)     /* a * 10^k */
{
    static const u32 p10[4] = { 1, 10, 100, 1000 };
    int i, l = k / 4;
    if (!a->n) { r->n = 0; return; }
    if (a->n + l + 1 > BN_N) { ovf = 1; r->n = 0; return; }
    for (i = a->n - 1; i >= 0; i--) r->d[i + l] = a->d[i];
    for (i = 0; i < l; i++) r->d[i] = 0;
    r->n = a->n + l;
    if (k % 4) bn_mul_small(r, r, p10[k % 4]);
}
static void bn_pow10(bn *r, int k) { bn one; bn_u(&one, 1); bn_shl10(r, &one, k); }
/* q = a / 10^k, cut (k > 0); 1 if a digit let go wasn't 0. The limbs are base 10000: k/4 of them let go and one small
   division for the rest -- not a long division by 10^k */
static int bn_shr10(bn *q, const bn *a, int k)
{
    static const u32 p10[4] = { 1, 10, 100, 1000 };
    int i, l = k / 4, m = k % 4, any = 0;
    if (l >= a->n) { any = a->n != 0; q->n = 0; return any; }
    for (i = 0; i < l; i++) if (a->d[i]) { any = 1; break; }
    q->n = a->n - l;
    for (i = 0; i < q->n; i++) q->d[i] = a->d[i + l];
    if (m && bn_div_small(q, q, p10[m])) any = 1;
    return any;
}

/* q = a / b, rm = a mod b (Knuth's algorithm D, in base 10000); b not zero */
static void bn_divmod(bn *q, bn *rm, const bn *a, const bn *b)
{
    bn u, v;
    int n = b->n, m, i, j;
    u32 f, qh, rh;
    if (bn_cmp(a, b) < 0) { if (rm) *rm = *a; q->n = 0; return; }
    if (n == 1) { u32 r = bn_div_small(q, a, b->d[0]); if (rm) bn_u(rm, r); return; }
    f = BASE / (b->d[n - 1] + 1);
    bn_mul_small(&u, a, f); bn_mul_small(&v, b, f);
    if (u.n == a->n) { if (u.n >= BN_N) { ovf = 1; q->n = 0; return; } u.d[u.n++] = 0; }
    m = u.n - n - 1;
    q->n = m + 1;
    for (j = m; j >= 0; j--) {
        u32 top = u.d[j + n] * BASE + u.d[j + n - 1];
        s32 br, s, carry;
        qh = top / v.d[n - 1]; rh = top % v.d[n - 1];
        while (qh >= BASE || qh * v.d[n - 2] > rh * BASE + u.d[j + n - 2]) { qh--; rh += v.d[n - 1]; if (rh >= BASE) break; }
        br = 0; carry = 0;
        for (i = 0; i < n; i++) {
            u32 p = qh * v.d[i] + (u32)carry;
            carry = (s32)(p / BASE);
            s = (s32)u.d[i + j] - (s32)(p % BASE) - br;
            if (s < 0) { s += (s32)BASE; br = 1; } else br = 0;
            u.d[i + j] = (u32)s;
        }
        s = (s32)u.d[j + n] - carry - br;
        if (s < 0) {                                  /* one too many: added back */
            u32 c = 0, t;
            u.d[j + n] = (u32)(s + (s32)BASE);
            qh--;
            for (i = 0; i < n; i++) { t = u.d[i + j] + v.d[i] + c; u.d[i + j] = t % BASE; c = t / BASE; }
            u.d[j + n] = (u.d[j + n] + c) % BASE;
        } else u.d[j + n] = (u32)s;
        q->d[j] = qh;
    }
    bn_norm(q);
    if (rm) { u.n = n; bn_norm(&u); bn_div_small(rm, &u, f); }
}
static u32 sqrt_u32(u32 n)                        /* floor(sqrt(n)), bit by bit (DEC.C needs nothing else) */
{
    u32 r = 0, b = 1UL << 30;
    while (b > n) b >>= 2;
    while (b) { if (n >= r + b) { n -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}
/* floor(sqrt(a)): Newton's, from above. Begun at (isqrt(t) + 1) * 10^(s/2), t a's first 8 or 9 digits and s (even)
   the rest: a < (t + 1) 10^s, so sqrt(a) < sqrt(t + 1) 10^(s/2) <= the start -- from above, as it must be -- and a
   few parts in ten thousand off, two turns from the end (10^(digits/2) was some six) */
static void bn_isqrt(bn *r, const bn *a)
{
    bn x, y, t;
    int D, s;
    if (!a->n) { r->n = 0; return; }
    D = bn_digits(a);
    s = D > 9 ? D - 9 : 0;
    if (s & 1) s++;
    bn_shr10(&t, a, s > 0 ? s : 0);
    {   u32 tv = 0; int i;
        for (i = t.n - 1; i >= 0; i--) tv = tv * BASE + t.d[i];   /* (9 digits at most: a u32) */
        bn_u(&x, sqrt_u32(tv) + 1);
        if (s) bn_shl10(&x, &x, s / 2); }
    for (;;) {
        bn_divmod(&t, 0, a, &x);
        bn_add(&y, &x, &t);
        bn_div_small(&y, &y, 2);
        if (bn_cmp(&y, &x) >= 0) break;
        x = y;
    }
    *r = x;
}

/* ---- working values ---- */
static int xz(const xd *x) { return !x->c.n; }
static int xadj(const xd *x) { return x->e + bn_digits(&x->c) - 1; }   /* the exponent of its first digit */
static void xint(xd *x, long v) { x->neg = v < 0; x->e = 0; bn_u(&x->c, (u32)(v < 0 ? -v : v)); }
/* drop the last k digits, half even (k > 0) */
/* k digits off x, rounded half even. Every working result passes here (xround), so it is the time of the angles,
   exp and ln: the limbs are base 10000, so a division by 10^k is k/4 limbs let go and one small division for the
   rest, and which way to round is read from the digits let go -- not a long division (it was half of a script's
   time). xdrop_long is the plain way, kept for k 0 and as the reference the fast one is tested against */
static void xdrop_long(xd *x, int k)
{
    bn p, q, r, h;
    int c;
    bn_pow10(&p, k);
    bn_divmod(&q, &r, &x->c, &p);
    bn_div_small(&h, &p, 2);                          /* half a unit of the last digit kept */
    c = bn_cmp(&r, &h);
    if (c > 0 || (c == 0 && q.n && (q.d[0] & 1))) { bn one; bn_u(&one, 1); bn_add(&q, &q, &one); }
    x->c = q; x->e += k;
    if (!q.n) x->neg = 0;
}
static void xdrop(xd *x, int k)
{
    static const u32 p10[4] = { 1, 10, 100, 1000 };
    bn q;
    int l, m, i, c, low = 0;
    u32 rs = 0;
    if (k > bn_digits(&x->c)) { x->c.n = 0; x->e += k; x->neg = 0; return; }   /* (under a tenth of the unit kept: 0) */
    if (k <= 0) { xdrop_long(x, k); return; }
    l = k / 4; m = k % 4;
    q.n = x->c.n - l;                                 /* the limbs kept, then the last 0..3 digits off them */
    for (i = 0; i < q.n; i++) q.d[i] = x->c.d[i + l];
    if (m) rs = bn_div_small(&q, &q, p10[m]);
    if (m) {                                          /* what was let go: rs then the l limbs under it; half is p/2 then zeros */
        for (i = 0; i < l; i++) if (x->c.d[i]) { low = 1; break; }
        c = rs != p10[m] / 2 ? (rs > p10[m] / 2 ? 1 : -1) : low;
    } else {                                          /* the l limbs let go; half is 5000 then zeros */
        u32 top = x->c.d[l - 1];
        for (i = 0; i < l - 1; i++) if (x->c.d[i]) { low = 1; break; }
        c = top != 5000 ? (top > 5000 ? 1 : -1) : low;
    }
    if (c > 0 || (c == 0 && q.n && (q.d[0] & 1))) { bn one; bn_u(&one, 1); bn_add(&q, &q, &one); }
    x->c = q; x->e += k;
    if (!q.n) x->neg = 0;
}
static void xround(xd *x, int P) { int d = bn_digits(&x->c); if (d > P) xdrop(x, d - P); }
static void xstrip(xd *x)                         /* no trailing zeros */
{
    bn q;
    if (!x->c.n) { x->e = 0; x->neg = 0; return; }
    while (x->c.d[0] == 0) { int i; for (i = 1; i < x->c.n; i++) x->c.d[i - 1] = x->c.d[i]; x->c.n--; x->e += 4; }
    while (bn_div_small(&q, &x->c, 10) == 0) { x->c = q; x->e++; }
}
static int xcmpabs(const xd *a, const xd *b)
{
    int aa, ab;
    bn s;
    if (xz(a) || xz(b)) return xz(a) ? (xz(b) ? 0 : -1) : 1;
    aa = xadj(a); ab = xadj(b);
    if (aa != ab) return aa < ab ? -1 : 1;
    if (a->e > b->e) { bn_shl10(&s, &a->c, a->e - b->e); return bn_cmp(&s, &b->c); }
    bn_shl10(&s, &b->c, b->e - a->e);
    return bn_cmp(&a->c, &s);
}
static int xcmp(const xd *a, const xd *b)
{
    int sa = xz(a) ? 0 : a->neg ? -1 : 1, sb = xz(b) ? 0 : b->neg ? -1 : 1;
    if (sa != sb) return sa < sb ? -1 : 1;
    return sa >= 0 ? xcmpabs(a, b) : -xcmpabs(a, b);
}
/* a + b: exact when their exponents are near; else the smaller is cut to P+4 digits below the larger's first, with
   a sticky digit for what was cut (enough for one rounding to P digits) */
static void xadd(xd *r, const xd *a0, const xd *b0, int P)
{
    xd a = *a0, b = *b0;
    int top, E, c;
    xd *op[2];
    int i;
    if (xz(&a)) { *r = b; return; }
    if (xz(&b)) { *r = a; return; }
    top = xadj(&a) > xadj(&b) ? xadj(&a) : xadj(&b);
    E = a.e < b.e ? a.e : b.e;
    if (E < top - P - 4) E = top - P - 4;
    op[0] = &a; op[1] = &b;
    for (i = 0; i < 2; i++) {
        xd *o = op[i];
        if (o->e > E) { bn_shl10(&o->c, &o->c, o->e - E); o->e = E; }
        else if (o->e < E) {
            bn q;
            int sticky;
            if (E + 1 - o->e > bn_digits(&o->c)) { q.n = 0; sticky = o->c.n != 0; }   /* (all of it below: only the sticky digit) */
            else sticky = bn_shr10(&q, &o->c, E + 1 - o->e);
            bn_mul_small(&q, &q, 10);
            if (sticky) { bn one; bn_u(&one, 1); bn_add(&q, &q, &one); }
            o->c = q; o->e = E;
        }
    }
    r->e = E;
    if (a.neg == b.neg) { bn_add(&r->c, &a.c, &b.c); r->neg = a.neg; return; }
    c = bn_cmp(&a.c, &b.c);
    if (c == 0) { r->c.n = 0; r->neg = 0; r->e = 0; return; }
    if (c > 0) { bn_sub(&r->c, &a.c, &b.c); r->neg = a.neg; }
    else { bn_sub(&r->c, &b.c, &a.c); r->neg = b.neg; }
}
static void xsub(xd *r, const xd *a, const xd *b, int P) { xd nb = *b; nb.neg = !nb.neg; xadd(r, a, &nb, P); }
static void xmul(xd *r, const xd *a, const xd *b)
{
    bn_mul(&r->c, &a->c, &b->c);
    r->neg = r->c.n ? a->neg != b->neg : 0;
    r->e = a->e + b->e;
}
/* a / b to P+2 digits, a sticky digit when it doesn't come out */
static void xdiv(xd *r, const xd *a, const xd *b0, int P)
{
    bn num, rm;
    int k;
    xd bb = *b0, *b = &bb;                            /* (r may be b) */
    if (xz(a)) { *r = *a; return; }
    k = P + 3 + bn_digits(&b->c) - bn_digits(&a->c);
    if (k < 0) k = 0;
    bn_shl10(&num, &a->c, k);
    bn_divmod(&r->c, &rm, &num, &b->c);
    r->e = a->e - b->e - k;
    if (rm.n) { bn one; bn_u(&one, 1); bn_mul_small(&r->c, &r->c, 10); bn_add(&r->c, &r->c, &one); r->e--; }
    r->neg = a->neg != b->neg;
}
/* rounded to W: what the series work in */
static void xmulr(xd *r, const xd *a, const xd *b, int W) { xmul(r, a, b); xround(r, W); }
static void xdivr(xd *r, const xd *a, const xd *b, int W) { xdiv(r, a, b, W); xround(r, W); }
static void xaddr(xd *r, const xd *a, const xd *b, int W) { xadd(r, a, b, W); xround(r, W); }
static void xsubr(xd *r, const xd *a, const xd *b, int W) { xsub(r, a, b, W); xround(r, W); }
static void xdivi(xd *r, const xd *a, long n, int W) { xd t; xint(&t, n); xdivr(r, a, &t, W); }
/* the square root of a >= 0, to P+2 digits and a sticky one */
static void xsqrt(xd *r, const xd *a, int P)
{
    bn s, sq, c;
    int k, e;
    if (xz(a)) { *r = *a; return; }
    k = 2 * (P + 3) - bn_digits(&a->c);
    if (k < 0) k = 0;
    if ((a->e - k) & 1) k++;
    bn_shl10(&c, &a->c, k);
    bn_isqrt(&s, &c);
    bn_mul(&sq, &s, &s);
    e = (a->e - k) / 2;
    if ((a->e - k) < 0 && ((a->e - k) & 1)) e--;      /* (k chose an even power) */
    r->neg = 0;
    if (bn_cmp(&sq, &c) != 0) { bn one; bn_u(&one, 1); bn_mul_small(&s, &s, 10); bn_add(&s, &s, &one); e--; }
    r->c = s; r->e = e;
}

/* ---- to and from the 16 digits ---- */
static void xof(xd *x, const dec *a)
{
    bn h;
    bn_u(&h, a->hi); bn_mul_small(&h, &h, 10000); bn_mul_small(&h, &h, 10000);
    bn_u(&x->c, a->lo); bn_add(&x->c, &x->c, &h);
    x->e = a->e; x->neg = a->neg;
}
/* the one rounding: to 16 digits, or fewer below 1e-383 (no digit under 1e-398); DEC_OVERFLOW past 9.99..e384 */
static int fin(const xd *x0, dec *r)
{
    xd x = *x0;
    int d, drop;
    bn q;
    u32 lo;
    r->hi = r->lo = 0; r->e = 0; r->neg = 0; r->pad = 0;
    if (ovf) { ovf = 0; dec_inf(r, x.neg); return DEC_OVERFLOW; }
    if (xz(&x)) return DEC_OK;
    d = bn_digits(&x.c);
    drop = d - 16;
    if (-398 - x.e > drop) drop = -398 - x.e;
    if (drop > 0) xdrop(&x, drop);
    if (xz(&x)) return DEC_OK;
    xstrip(&x);
    if (xadj(&x) > 384) { dec_inf(r, x.neg); return DEC_OVERFLOW; }   /* (the standard's default: +-inf) */
    lo = bn_div_small(&q, &x.c, 10000);
    lo += bn_div_small(&q, &q, 10000) * 10000;
    r->lo = lo;
    r->hi = q.n > 1 ? q.d[1] * BASE + q.d[0] : q.n ? q.d[0] : 0;
    r->e = (short)x.e; r->neg = (char)x.neg;
    return DEC_OK;
}

void dec_int(dec *r, long v) { xd x; xint(&x, v); fin(&x, r); }
static int f_is_zero(const dec *a) { return !a->hi && !a->lo; }
static int f_sign(const dec *a) { return dec_is_zero(a) ? 0 : a->neg ? -1 : 1; }
static int f_cmp(const dec *a, const dec *b) { xd x, y; xof(&x, a); xof(&y, b); return xcmp(&x, &y); }
static void f_neg(const dec *a, dec *r) { *r = *a; if (!dec_is_zero(a)) r->neg = (char)!a->neg; }
void dec_abs(const dec *a, dec *r) { *r = *a; r->neg = 0; }

static int f_add(const dec *a, const dec *b, dec *r) { xd x, y, z; xof(&x, a); xof(&y, b); xadd(&z, &x, &y, 18); return fin(&z, r); }
static int f_sub(const dec *a, const dec *b, dec *r) { xd x, y, z; xof(&x, a); xof(&y, b); xsub(&z, &x, &y, 18); return fin(&z, r); }
static int f_mul(const dec *a, const dec *b, dec *r) { xd x, y, z; xof(&x, a); xof(&y, b); xmul(&z, &x, &y); return fin(&z, r); }
static int f_div(const dec *a, const dec *b, dec *r)
{
    xd x, y, z;
    if (dec_is_zero(b)) return DEC_DIVZERO;
    xof(&x, a); xof(&y, b); xdiv(&z, &x, &y, 18);
    return fin(&z, r);
}
/* floor(a/b) exactly, as a working value; DEC_BIG when it would have more than 34 digits */
static int xfloordiv(xd *q, const xd *a, const xd *b)
{
    bn num, den, rm;
    int k;
    if (xz(a)) { *q = *a; return DEC_OK; }
    if (xadj(a) - xadj(b) > 34) return DEC_BIG;
    num = a->c; den = b->c;
    k = a->e - b->e;
    if (k >= 0) bn_shl10(&num, &num, k); else bn_shl10(&den, &den, -k);
    bn_divmod(&q->c, &rm, &num, &den);
    q->e = 0; q->neg = a->neg != b->neg;
    if (q->neg && rm.n) { bn one; bn_u(&one, 1); bn_add(&q->c, &q->c, &one); }
    if (!q->c.n) q->neg = 0;
    return DEC_OK;
}
static int f_idiv(const dec *a, const dec *b, dec *r)
{
    xd x, y, q;
    int s;
    if (dec_is_zero(b)) return DEC_DIVZERO;
    xof(&x, a); xof(&y, b);
    if ((s = xfloordiv(&q, &x, &y)) != DEC_OK) return s;
    return fin(&q, r);
}
static int f_mod(const dec *a, const dec *b, dec *r)
{
    xd x, y, q, p, m;
    int s;
    if (dec_is_zero(b)) return DEC_DIVZERO;
    xof(&x, a); xof(&y, b);
    if ((s = xfloordiv(&q, &x, &y)) != DEC_OK) return s;
    xmul(&p, &y, &q);
    xsub(&m, &x, &p, 60);
    return fin(&m, r);
}

/* the value an error code stands for: OVERFLOW and DIVZERO +-inf (the sign given), DOMAIN NaN; BIG none */
static int spec_of(int code, int neg, dec *r)
{
    if (code == DEC_OVERFLOW || code == DEC_DIVZERO) dec_inf(r, neg);
    else if (code == DEC_DOMAIN) dec_nan(r);
    return code;
}

/* ---- the functions: worked to W digits, W rising until the answer's rounding is sure ---- */
typedef int (*xfun)(xd *r, const xd *a, const xd *b, int W);   /* 0, or 1: r is exact (no error bound) */
static int ziv(xfun f, const dec *a, const dec *b, dec *out)
{
    static const int Ws[4] = { 26, 36, 48, 58 };
    xd x, y, r, u, lo, hi;
    dec dl, dh;
    int i, ex, s1, s2;
    xof(&x, a);
    if (b) xof(&y, b); else xint(&y, 0);
    for (i = 0; i < 4; i++) {
        ex = f(&r, &x, &y, Ws[i]);
        if (ex < 0) return spec_of(-ex, x.neg, out);   /* (an error: -DEC_..., and the value the standard gives) */
        if (ex || xz(&r)) return fin(&r, out);
        bn_u(&u.c, 1); u.neg = 0; u.e = xadj(&r) - Ws[i] + 4;   /* the bound: within 10^4 units of the last digit */
        xsub(&lo, &r, &u, Ws[i] + 6); xadd(&hi, &r, &u, Ws[i] + 6);
        s1 = fin(&lo, &dl); s2 = fin(&hi, &dh);
        if (s1 == DEC_OK && s2 == DEC_OK && dl.hi == dh.hi && dl.lo == dh.lo && dl.e == dh.e && dl.neg == dh.neg) { *out = dl; return DEC_OK; }
        if (s1 == DEC_OVERFLOW && s2 == DEC_OVERFLOW) { dec_inf(out, r.neg); return DEC_OVERFLOW; }
    }
    return fin(&r, out);
}

static int c_sqrt(xd *r, const xd *a, const xd *b, int W) { (void)b; xsqrt(r, a, W); xround(r, W + 2); return 0; }
static int f_sqrt(const dec *a, dec *r)
{
    xd x, z;
    if (a->neg && !dec_is_zero(a)) return DEC_DOMAIN;
    xof(&x, a); xsqrt(&z, &x, 18);                    /* (correctly rounded as it is: the sticky digit) */
    (void)c_sqrt;
    return fin(&z, r);
}

/* e^a, |a| < 1000: halved until small, the series, squared back */
static void xexp(xd *r, const xd *a, int W)
{
    xd y = *a, sum, term, t, lim;
    int k = 0, i, w = W + 12;
    xint(&lim, 15625); lim.e = -6;                    /* 0.015625 */
    xround(&y, w);
    while (xcmpabs(&y, &lim) >= 0) { xint(&t, 5); xmul(&y, &y, &t); y.e--; xround(&y, w); k++; }
    xint(&sum, 1); xint(&term, 1);
    for (i = 1; i < 200; i++) {
        xmulr(&t, &term, &y, w); xdivi(&term, &t, i, w);
        if (xz(&term) || xadj(&term) < xadj(&sum) - w - 2) break;
        xaddr(&sum, &sum, &term, w);
    }
    while (k--) xmulr(&sum, &sum, &sum, w);
    *r = sum; xround(r, W);
}
static int c_exp(xd *r, const xd *a, const xd *b, int W)
{
    xd big;
    (void)b;
    if (xz(a)) { xint(r, 1); return 1; }
    xint(&big, a->neg ? 930 : 890);                   /* (e^890 is past 1e384; e^-930 under the last subnormal) */
    if (xcmpabs(a, &big) > 0) { if (a->neg) { r->c.n = 0; r->e = 0; r->neg = 0; return 1; } return -DEC_OVERFLOW; }
    xexp(r, a, W);
    return 0;
}
static int f_exp(const dec *a, dec *r) { return ziv(c_exp, a, 0, r); }

/* ln of m in [0.1, 10): square roots until it is within 1% of 1 (none when it is already: m - 1 then exact, so no
   digits are lost to cancellation), then 2 atanh((m-1)/(m+1)) */
static void xln_m(xd *r, const xd *m, int W)
{
    xd x = *m, z, z2, p, s, t, one, lim;
    int i, k = 0, w = W + 10;
    xint(&one, 1);
    xint(&lim, 1); lim.e = -2;
    for (;;) { xsub(&t, &x, &one, 80); if (xcmpabs(&t, &lim) < 0) break; xsqrt(&x, &x, w); xround(&x, w); k++; }
    xround(&t, w); xaddr(&s, &x, &one, w); xdivr(&z, &t, &s, w);
    xmulr(&z2, &z, &z, w);
    s = z; p = z;
    for (i = 3; i < 400; i += 2) {
        xmulr(&p, &p, &z2, w); xdivi(&t, &p, i, w);
        if (xz(&t) || xadj(&t) < xadj(&s) - w - 2) break;
        xaddr(&s, &s, &t, w);
    }
    xint(&t, 2L << k);                                /* 2 * 2^k */
    xmulr(r, &s, &t, W + 4);
}
static xd ln10c; static int ln10w = 0;
static void xln10(xd *r, int W)
{
    if (ln10w < W) { xd ten; xint(&ten, 10); xln_m(&ln10c, &ten, W + 8); ln10w = W; }
    *r = ln10c; xround(r, W + 4);
}
static void xln(xd *r, const xd *a, int W)        /* a > 0 */
{
    xd m = *a, l, t, E;
    int adj = xadj(a);
    if (adj == -1) adj = 0;                           /* (0.1 to 1 as it is: near 1, no ln 10 to cancel against) */
    m.e -= adj; m.neg = 0;                            /* in [0.1, 10) */
    xln_m(r, &m, W + 4);
    if (adj) { xln10(&l, W + 6); xint(&E, adj); xmul(&t, &l, &E); xaddr(r, r, &t, W + 4); }
}
static int c_ln(xd *r, const xd *a, const xd *b, int W)
{
    xd one;
    (void)b;
    if (xz(a) || a->neg) return -DEC_DOMAIN;
    xint(&one, 1);
    if (!xcmp(a, &one)) { r->c.n = 0; r->e = 0; r->neg = 0; return 1; }
    xln(r, a, W);
    return 0;
}
static int f_ln(const dec *a, dec *r) { return ziv(c_ln, a, 0, r); }
static int c_log10(xd *r, const xd *a, const xd *b, int W)
{
    xd t, l;
    (void)b;
    if (xz(a) || a->neg) return -DEC_DOMAIN;
    t = *a; xstrip(&t);
    if (t.c.n == 1 && t.c.d[0] == 1) { xint(r, t.e); return 1; }   /* a power of ten: exactly */
    xln(&t, a, W + 4); xln10(&l, W + 4); xdivr(r, &t, &l, W + 4);
    return 0;
}
static int f_log10(const dec *a, dec *r) { return ziv(c_log10, a, 0, r); }

/* a ^ b: a whole b by squaring (exactly while it fits), any other by e^(b ln a) */
static int c_pow(xd *r, const xd *a, const xd *b, int W)
{
    xd t, bb = *b;
    long n = 0;
    int whole, w = W + 8;
    xstrip(&bb);
    whole = xz(&bb) || bb.e >= 0;
    if (xz(&bb)) { xint(r, 1); return 1; }
    if (xz(a)) { if (bb.neg) return -DEC_DIVZERO; r->c.n = 0; r->e = 0; r->neg = 0; return 1; }
    /* the size first: 10^385 and past is an overflow, under 10^-420 nothing */
    {   xd l, p, lim;
        xd aa = *a; aa.neg = 0;
        xln(&l, &aa, 12); xln10(&lim, 12); xdivr(&l, &l, &lim, 12);   /* log10|a| */
        xmulr(&p, &l, b, 12);
        xint(&lim, 386);
        if (!p.neg && xcmpabs(&p, &lim) > 0) return -DEC_OVERFLOW;
        xint(&lim, 420);
        if (p.neg && xcmpabs(&p, &lim) > 0) { r->c.n = 0; r->e = 0; r->neg = 0; return 1; }
    }
    if (whole && xadj(&bb) < 7) {
        xd base = *a, acc;
        int i, exact = 1;
        for (i = bb.c.n - 1; i >= 0; i--) n = n * (long)BASE + (long)bb.c.d[i];
        for (i = 0; i < bb.e; i++) n *= 10;
        xint(&acc, 1);
        while (n) {
            if (n & 1) { xmul(&acc, &acc, &base); if (bn_digits(&acc.c) > w) { exact = 0; xround(&acc, w); } }
            n >>= 1;
            if (n) { xmul(&base, &base, &base); if (bn_digits(&base.c) > w) { exact = 0; xround(&base, w); } }
        }
        if (bb.neg) { xd one; xint(&one, 1); xdivr(&acc, &one, &acc, w); exact = 0; }
        *r = acc; xround(r, W);
        return exact && bn_digits(&r->c) <= 16;
    }
    if (a->neg) return whole ? -DEC_BIG : -DEC_DOMAIN;
    xln(&t, a, w); xmulr(&t, &t, b, w);
    xexp(r, &t, W);
    return 0;
}
static int f_pow(const dec *a, const dec *b, dec *r) { return ziv(c_pow, a, b, r); }

/* ---- the angles, in degrees ---- */
static xd pic; static int piw = 0;
static void xatan_small(xd *r, const xd *z, int w) /* |z| small: the series */
{
    xd z2, p, s, t;
    int i;
    xmulr(&z2, z, z, w);
    s = *z; p = *z;
    for (i = 3; i < 2000; i += 2) {
        xmulr(&p, &p, &z2, w); xdivi(&t, &p, i, w);
        if (xz(&t) || xadj(&t) < xadj(&s) - w - 2) break;
        if (i & 2) xsubr(&s, &s, &t, w); else xaddr(&s, &s, &t, w);
    }
    *r = s;
}
static void xpi(xd *r, int W)                     /* Machin: 16 atan(1/5) - 4 atan(1/239) */
{
    if (piw < W) {
        xd a, b, one, t;
        int w = W + 10;
        xint(&one, 1);
        xdivi(&t, &one, 5, w); xatan_small(&a, &t, w);
        xdivi(&t, &one, 239, w); xatan_small(&b, &t, w);
        xint(&t, 16); xmulr(&a, &a, &t, w);
        xint(&t, 4); xmulr(&b, &b, &t, w);
        xsubr(&pic, &a, &b, w);
        piw = W;
    }
    *r = pic; xround(r, W + 6);
}
static void xrad(xd *r, const xd *deg, int w)     /* degrees to radians */
{
    xd p;
    xpi(&p, w);
    xmulr(r, deg, &p, w); xdivi(r, r, 180, w);
}
static void xdeg(xd *r, const xd *rad, int w)
{
    xd p, t;
    xpi(&p, w);
    xint(&t, 180); xmulr(r, rad, &t, w); xdivr(r, r, &p, w);
}
/* sin (cos: 1) of t radians, |t| <= pi/4 */
static void xsincos(xd *r, const xd *t, int which, int w)
{
    xd t2, term, s, q;
    int i, minus = 1;
    xmulr(&t2, t, t, w);
    if (which) { xint(&s, 1); xint(&term, 1); i = 1; } else { s = *t; term = *t; i = 2; }
    for (; i < 2000; i += 2, minus = !minus) {        /* the terms alternate, the first after s subtracted */
        xmulr(&term, &term, &t2, w);
        xint(&q, (long)i * (i + 1)); xdivr(&term, &term, &q, w);
        if (xz(&term) || xadj(&term) < xadj(&s) - w - 2) break;
        if (minus) xsubr(&s, &s, &term, w); else xaddr(&s, &s, &term, w);
    }
    *r = s;
}
/* |a| mod 360, exactly: [0, 360) */
static void xmod360(xd *r, const xd *a)
{
    xd x = *a, d, q, p;
    x.neg = 0;
    if (x.e >= 0) {                                   /* a whole number: (c mod 360)(10^e mod 360) mod 360 */
        bn t;
        u32 m = bn_div_small(&t, &x.c, 360), pw = 1;
        int i;
        for (i = 0; i < x.e && i < 1000; i++) pw = pw * 10 % 360;
        xint(r, (long)(m * pw % 360));
        return;
    }
    xint(&d, 360);
    if (xcmp(&x, &d) < 0) { *r = x; return; }
    xfloordiv(&q, &x, &d);
    xmul(&p, &q, &d);
    xsub(r, &x, &p, 80);
}
/* the reduction both sines and cosines use: a in degrees to r in [0, 45], with which function and sign */
static void xreduce(const xd *a, int cosine, xd *r, int *useCos, int *neg)
{
    xd x, t;
    int sg = 0;
    xmod360(&x, a);
    if (!cosine && a->neg) sg = 1;                    /* sin(-x) = -sin(x); cos(-x) = cos(x) */
    if (cosine) { xint(&t, 90); xadd(&x, &x, &t, 80); xint(&t, 360); if (xcmp(&x, &t) >= 0) xsub(&x, &x, &t, 80); }   /* cos x = sin(x + 90) */
    xint(&t, 180);
    if (xcmp(&x, &t) >= 0) { xsub(&x, &x, &t, 80); sg = !sg; }
    xint(&t, 90);
    if (xcmp(&x, &t) > 0) { xint(&t, 180); xsub(&x, &t, &x, 80); }
    xint(&t, 45);
    *useCos = 0;
    if (xcmp(&x, &t) > 0) { xint(&t, 90); xsub(&x, &t, &x, 80); *useCos = 1; }
    *r = x; *neg = sg;
}
static int c_sin(xd *r, const xd *a, const xd *b, int W)
{
    xd x, t;
    int uc, ng, w = W + 6;
    xreduce(a, b->c.n != 0, &x, &uc, &ng);
    if (xz(&x) && !uc) { r->c.n = 0; r->e = 0; r->neg = 0; return 1; }
    xrad(&t, &x, w);
    xsincos(r, &t, uc, w);
    r->neg = ng; xround(r, W);
    return 0;
}
static int f_sin(const dec *a, dec *r) { return ziv(c_sin, a, 0, r); }
static int f_cos(const dec *a, dec *r) { dec one; dec_int(&one, 1); return ziv(c_sin, a, &one, r); }
static int c_tan(xd *r, const xd *a, const xd *b, int W)
{
    xd s, c, z;
    int e;
    (void)b;
    xint(&z, 0);
    if ((e = c_sin(&s, a, &z, W + 4)) < 0) return e;
    if (e && xz(&s)) { r->c.n = 0; r->e = 0; r->neg = 0; return 1; }
    xint(&z, 1);
    if ((e = c_sin(&c, a, &z, W + 4)) < 0) return e;
    if (xz(&c)) return -DEC_DOMAIN;                   /* tan 90 */
    xdivr(r, &s, &c, W);
    return 0;
}
static int f_tan(const dec *a, dec *r) { return ziv(c_tan, a, 0, r); }

/* atan2(y, x) in degrees, (-180, 180] */
static int c_atan2(xd *r, const xd *y, const xd *x, int W)
{
    xd ay = *y, ax = *x, z, t, one, s;
    int swap, k = 0, w = W + 8;
    if (xz(y) && xz(x)) return -DEC_DOMAIN;
    if (xz(y)) { xint(r, x->neg ? 180 : 0); return 1; }
    if (xz(x)) { xint(r, y->neg ? -90 : 90); return 1; }
    ay.neg = ax.neg = 0;
    swap = xcmpabs(&ay, &ax) > 0;
    if (swap) xdivr(&z, &ax, &ay, w); else xdivr(&z, &ay, &ax, w);   /* z in (0, 1] */
    xint(&one, 1);
    xint(&t, 1); t.e = -1;                            /* 0.1 */
    while (xcmp(&z, &t) > 0) {                        /* atan z = 2 atan(z / (1 + sqrt(1 + z^2))) */
        xmulr(&s, &z, &z, w); xaddr(&s, &s, &one, w); xsqrt(&s, &s, w); xround(&s, w);
        xaddr(&s, &s, &one, w); xdivr(&z, &z, &s, w); k++;
    }
    xatan_small(&s, &z, w);
    while (k--) xaddr(&s, &s, &s, w);
    xdeg(&s, &s, w);
    if (swap) { xint(&t, 90); xsubr(&s, &t, &s, w); }
    if (x->neg) { xint(&t, 180); xsubr(&s, &t, &s, w); }
    s.neg = y->neg;
    *r = s; xround(r, W);
    return 0;
}
static int f_atan2(const dec *y, const dec *x, dec *r) { return ziv(c_atan2, y, x, r); }
/* asin a = atan2(a, sqrt(1 - a^2)), acos a = atan2(sqrt(1 - a^2), a): 1 - a^2 is exact */
static int c_asin(xd *r, const xd *a, const xd *b, int W)
{
    xd s, one, sq;
    xint(&one, 1);
    if (xcmpabs(a, &one) > 0) return -DEC_DOMAIN;
    xmul(&sq, a, a); xsub(&s, &one, &sq, 80);
    xsqrt(&s, &s, W + 8); xround(&s, W + 8);
    return b->c.n ? c_atan2(r, &s, a, W) : c_atan2(r, a, &s, W);
}
static int f_asin(const dec *a, dec *r) { return ziv(c_asin, a, 0, r); }
static int f_acos(const dec *a, dec *r) { dec one; dec_int(&one, 1); return ziv(c_asin, a, &one, r); }

/* ---- rounding to a place ---- */
static int xquant(const dec *a, int n, int mode, xd *x)   /* to 10^-n: mode 0 half even, 1 floor, 2 ceiling */
{
    int k;
    xof(x, a);
    k = -n - x->e;
    if (k <= 0 || xz(x)) return DEC_OK;
    if (k > 40) { int up = mode == 1 ? x->neg : mode == 2 ? !x->neg : 0; x->neg = up && mode == 1; x->e = -n; bn_u(&x->c, up ? 1 : 0); if (!x->c.n) x->neg = 0; return DEC_OK; }
    if (mode == 0) { xdrop(x, k); return DEC_OK; }
    {   bn q;
        int cut = bn_shr10(&q, &x->c, k);
        if (cut && ((mode == 1 && x->neg) || (mode == 2 && !x->neg))) { bn one; bn_u(&one, 1); bn_add(&q, &q, &one); }
        x->c = q; x->e += k;
        if (!q.n) x->neg = 0; }
    return DEC_OK;
}
static int f_round(const dec *a, int n, dec *r) { xd x; xquant(a, n, 0, &x); return fin(&x, r); }
static int f_floor(const dec *a, dec *r) { xd x; xquant(a, 0, 1, &x); return fin(&x, r); }
static int f_ceil(const dec *a, dec *r) { xd x; xquant(a, 0, 2, &x); return fin(&x, r); }
static int f_whole(const dec *a, long *v)
{
    xd x;
    u32 n = 0;
    int i;
    xof(&x, a);
    xstrip(&x);
    if (x.e < 0 || xadj(&x) > 9) return 0;
    for (i = x.c.n - 1; i >= 0; i--) { if (n > 429496UL) return 0; n = n * BASE + x.c.d[i]; }
    for (i = 0; i < x.e; i++) { if (n > 214748364UL) return 0; n *= 10; }
    if (n > 2147483647UL) return 0;                   /* (|v| < 2^31: a long on every machine) */
    *v = x.neg ? -(long)n : (long)n;
    return 1;
}

/* ---- reading ---- */
static int f_parse(const char *s, int *used, dec *r)
{
    const char *p = s;
    xd x;
    int nd = 0, frac = 0, seen = 0, sticky = 0, neg = 0;
    long ex = 0;
    x.neg = 0; x.e = 0; x.c.n = 0;
    *used = 0;
    if (*p == '-' || *p == '+') { neg = *p == '-'; p++; }
    for (;; p++) {
        if (*p >= '0' && *p <= '9') {
            seen = 1;
            if (nd < 40) { if (nd || *p != '0') { bn_mul_small(&x.c, &x.c, 10); if (*p != '0') { bn d; bn_u(&d, (u32)(*p - '0')); bn_add(&x.c, &x.c, &d); } nd++; } if (frac) x.e--; }
            else { if (*p != '0') sticky = 1; if (!frac) x.e++; }
        } else if (*p == '.' && !frac) frac = 1;
        else break;
    }
    if (!seen) return DEC_OK;
    if ((*p == 'e' || *p == 'E') && ((p[1] >= '0' && p[1] <= '9') || ((p[1] == '-' || p[1] == '+') && p[2] >= '0' && p[2] <= '9'))) {
        int en = 0;
        p++;
        if (*p == '-' || *p == '+') { en = *p == '-'; p++; }
        while (*p >= '0' && *p <= '9') { if (ex < 100000) ex = ex * 10 + (*p - '0'); p++; }
        x.e += (int)(en ? -ex : ex);
    }
    *used = (int)(p - s);
    if (sticky) { bn one; bn_u(&one, 1); bn_mul_small(&x.c, &x.c, 10); bn_add(&x.c, &x.c, &one); x.e--; }
    x.neg = neg && x.c.n;
    if (x.c.n && x.e < -500) { r->hi = r->lo = 0; r->e = 0; r->neg = 0; return DEC_OK; }
    if (x.c.n && xadj(&x) > 384 + 1) { dec_inf(r, x.neg); return DEC_OVERFLOW; }
    return fin(&x, r);
}

/* ---- writing ---- */
static int digs(const dec *a, char *d)            /* the coefficient's digits; their count */
{
    char t[24];
    int n, i;
    if (a->hi) { sprintf(t, "%lu%08lu", (unsigned long)a->hi, (unsigned long)a->lo); }
    else sprintf(t, "%lu", (unsigned long)a->lo);
    n = (int)strlen(t);
    for (i = 0; i <= n; i++) d[i] = t[i];
    return n;
}
static void layout(const dec *a, char *s)         /* plain from 1e-6 up to 1e15, else d.ddde-7 */
{
    char d[24];
    int n, adj, i;
    if (dec_is_zero(a)) { strcpy(s, "0"); return; }
    n = digs(a, d);
    adj = a->e + n - 1;
    if (a->neg) *s++ = '-';
    if (adj >= -6 && adj < 15) {
        if (a->e >= 0) { strcpy(s, d); s += n; for (i = 0; i < a->e; i++) *s++ = '0'; *s = 0; }
        else if (adj >= 0) { for (i = 0; i <= adj; i++) *s++ = d[i]; *s++ = '.'; strcpy(s, d + adj + 1); }
        else { *s++ = '0'; *s++ = '.'; for (i = -1; i > adj; i--) *s++ = '0'; strcpy(s, d); }
        return;
    }
    *s++ = d[0];
    if (n > 1) { *s++ = '.'; strcpy(s, d + 1); s += n - 1; }
    sprintf(s, "e%d", adj);
}
static void f_text(const dec *a, char *s) { layout(a, s); }
static void f_print(const dec *a, char *s)
{
    xd x;
    dec b;
    xof(&x, a); xround(&x, 10);
    if (fin(&x, &b) != DEC_OK) b = *a;               /* (9.9999999999e384 rounding up: shown as it is) */
    layout(&b, s);
}
static int f_fmt(const dec *a, int n, char *s, int size)
{
    xd x;
    char d[24], *o = s;
    int nd, i, need, ip;
    dec b;
    if (n < 0) n = 0;
    if (n > 30) n = 30;
    xquant(a, n, 0, &x);
    xstrip(&x);
    fin(&x, &b);                                      /* (no digit lost: quantizing keeps 16 at most... or a zero) */
    nd = dec_is_zero(&b) ? 0 : digs(&b, d);
    ip = nd ? b.e + nd : 0;                           /* digits before the point */
    need = (ip > 0 ? ip : 1) + (n ? n + 1 : 0) + 2;
    if (need > size) return 0;
    if (b.neg && nd) *o++ = '-';
    if (ip <= 0) *o++ = '0';
    for (i = 0; i < ip; i++) *o++ = i < nd ? d[i] : '0';
    if (n) {
        *o++ = '.';
        for (i = 0; i < n; i++) { int k = ip + i; *o++ = k >= 0 && k < nd ? d[k] : '0'; }
    }
    *o = 0;
    return 1;
}

/* ---- the engine's fixed point ---- */
void dec_from_fix(dec *r, s32 v, int shift, int decimals)
{
    xd x, p;
    dec t;
    long two = 1L << (shift > 30 ? 30 : shift);
    xint(&x, (long)v);
    xint(&p, two);
    xdiv(&x, &x, &p, 30);
    fin(&x, &t);
    dec_round(&t, decimals, r);
}
static int f_to_fix(const dec *a, int shift, s32 *v)
{
    xd x, p;
    dec t;
    long w;
    xof(&x, a);
    xint(&p, 1L << shift);
    xmul(&x, &x, &p);
    fin(&x, &t);
    dec_round(&t, 0, &t);
    if (!dec_whole(&t, &w)) return DEC_OVERFLOW;
    *v = (s32)w;
    return DEC_OK;
}

/* ---- the public functions: the special values first, by the standard's rules (Python's decimal, traps off, is
   the oracle: test/dectest.mjs), then the finite work above. A NaN in gives a NaN out with no flag; an invalid
   operation gives a NaN and DEC_DOMAIN; a division of a non-zero by zero +-inf and DEC_DIVZERO; an overflow +-inf
   and DEC_OVERFLOW ---- */
static int qnan(dec *r) { dec_nan(r); return DEC_OK; }   /* a NaN in: a NaN out, quietly */
static int bad(dec *r) { dec_nan(r); return DEC_DOMAIN; }  /* invalid: a NaN, flagged */
static int oki(dec *r, int neg) { dec_inf(r, neg); return DEC_OK; }   /* +-inf, exactly so: no flag */
static int okz(dec *r) { dec_int(r, 0); return DEC_OK; }
static int rank(const dec *a) { return dec_isnan(a) ? 3 : dec_isinf(a) ? (a->neg ? -2 : 2) : 0; }
static int whole_num(const dec *b) { dec f; return dec_isfinite(b) && f_floor(b, &f) == DEC_OK && f_cmp(&f, b) == 0; }
static int odd_whole(const dec *b)                       /* b a whole odd number */
{
    dec h, two;
    if (!whole_num(b)) return 0;
    dec_int(&two, 2);
    if (f_mod(b, &two, &h) != DEC_OK) return 0;
    return !f_is_zero(&h);
}

int dec_is_zero(const dec *a) { return dec_isfinite(a) && f_is_zero(a); }
int dec_sign(const dec *a) { return dec_isnan(a) ? 0 : dec_isinf(a) ? (a->neg ? -1 : 1) : f_sign(a); }
int dec_cmp(const dec *a, const dec *b)                  /* total: -inf < finite < inf < nan (equal among themselves) */
{
    int ra = rank(a), rb = rank(b);
    if (ra || rb) return ra == rb ? 0 : ra < rb ? -1 : 1;
    return f_cmp(a, b);
}
void dec_neg(const dec *a, dec *r)
{
    if (dec_isnan(a)) { dec_nan(r); return; }
    if (dec_isinf(a)) { dec_inf(r, !a->neg); return; }
    f_neg(a, r);
}

int dec_add(const dec *a, const dec *b, dec *r)
{
    if (dec_isnan(a) || dec_isnan(b)) return qnan(r);
    if (dec_isinf(a) && dec_isinf(b)) return a->neg == b->neg ? oki(r, a->neg) : bad(r);   /* inf - inf */
    if (dec_isinf(a)) return oki(r, a->neg);
    if (dec_isinf(b)) return oki(r, b->neg);
    return f_add(a, b, r);
}
int dec_sub(const dec *a, const dec *b, dec *r)
{
    if (!dec_isfinite(a) || !dec_isfinite(b)) { dec nb; dec_neg(b, &nb); return dec_add(a, &nb, r); }
    return f_sub(a, b, r);
}
int dec_mul(const dec *a, const dec *b, dec *r)
{
    if (dec_isnan(a) || dec_isnan(b)) return qnan(r);
    if (dec_isinf(a) || dec_isinf(b)) {
        if (dec_is_zero(a) || dec_is_zero(b)) return bad(r);   /* 0 x inf */
        return oki(r, a->neg != b->neg);
    }
    return f_mul(a, b, r);
}
int dec_div(const dec *a, const dec *b, dec *r)
{
    if (dec_isnan(a) || dec_isnan(b)) return qnan(r);
    if (dec_isinf(a)) return dec_isinf(b) ? bad(r) : oki(r, a->neg != b->neg);   /* inf / inf; inf / x */
    if (dec_isinf(b)) return okz(r);                                             /* x / inf */
    if (dec_is_zero(b)) {
        if (dec_is_zero(a)) return bad(r);                                         /* 0 / 0 */
        dec_inf(r, a->neg != b->neg); return DEC_DIVZERO;
    }
    return f_div(a, b, r);
}
/* floor division and its remainder (the sign of b), with infinities as a float's // and % have them */
int dec_idiv(const dec *a, const dec *b, dec *r)
{
    if (dec_isnan(a) || dec_isnan(b)) return qnan(r);
    if (dec_isinf(a)) return bad(r);
    if (dec_isinf(b)) { if (dec_is_zero(a) || a->neg == b->neg) return okz(r); dec_int(r, -1); return DEC_OK; }
    if (dec_is_zero(b)) { if (dec_is_zero(a)) return bad(r); dec_inf(r, a->neg != b->neg); return DEC_DIVZERO; }
    return f_idiv(a, b, r);
}
int dec_mod(const dec *a, const dec *b, dec *r)
{
    if (dec_isnan(a) || dec_isnan(b)) return qnan(r);
    if (dec_isinf(a) || dec_is_zero(b)) return bad(r);                           /* inf mod x; x mod 0 */
    if (dec_isinf(b)) { if (dec_is_zero(a) || a->neg == b->neg) { *r = *a; return DEC_OK; } return oki(r, b->neg); }
    return f_mod(a, b, r);
}
int dec_sqrt(const dec *a, dec *r)
{
    if (dec_isnan(a)) return qnan(r);
    if (dec_isinf(a)) return a->neg ? bad(r) : oki(r, 0);
    if (a->neg && !dec_is_zero(a)) return bad(r);
    return f_sqrt(a, r);
}
int dec_exp(const dec *a, dec *r)
{
    if (dec_isnan(a)) return qnan(r);
    if (dec_isinf(a)) return a->neg ? okz(r) : oki(r, 0);
    return f_exp(a, r);
}
static int logs(const dec *a, dec *r, int ten)
{
    if (dec_isnan(a)) return qnan(r);
    if (dec_isinf(a)) return a->neg ? bad(r) : oki(r, 0);
    if (dec_is_zero(a)) return oki(r, 1);                    /* ln 0 = -inf, exactly (no flag: the oracle's) */
    if (a->neg) return bad(r);
    return ten ? f_log10(a, r) : f_ln(a, r);
}
int dec_ln(const dec *a, dec *r) { return logs(a, r, 0); }
int dec_log10(const dec *a, dec *r) { return logs(a, r, 1); }
int dec_pow(const dec *a, const dec *b, dec *r)
{
    if (dec_isnan(a) || dec_isnan(b)) return qnan(r);
    if (dec_is_zero(b)) { if (dec_is_zero(a)) return bad(r); dec_int(r, 1); return DEC_OK; }   /* 0^0; x^0 */
    if (dec_isinf(a)) {
        if (dec_isinf(b)) return a->neg ? bad(r) : b->neg ? okz(r) : oki(r, 0);
        if (a->neg && !whole_num(b)) return bad(r);
        return b->neg ? okz(r) : oki(r, a->neg && odd_whole(b));
    }
    if (dec_isinf(b)) {
        dec one, aa; int c;
        if (a->neg) return bad(r);                           /* (a negative to an infinite power) */
        if (dec_is_zero(a)) return b->neg ? oki(r, 0) : okz(r);
        dec_int(&one, 1); dec_abs(a, &aa); c = f_cmp(&aa, &one);
        if (c == 0) { dec_int(r, 1); return DEC_OK; }
        return (c < 0) == !b->neg ? okz(r) : oki(r, 0);       /* |a| < 1: +inf -> 0; |a| > 1: +inf -> inf */
    }
    if (dec_is_zero(a)) return b->neg ? oki(r, 0) : okz(r);  /* 0^-n = inf, as the oracle (no flag) */
    if (a->neg && !whole_num(b)) return bad(r);              /* (before any size: invalid however large) */
    if (a->neg && whole_num(b)) {                            /* a negative base to a whole power: |a|^b, the sign by
                                                                b's parity -- an overflow included, and a power too
                                                                big to count exactly (whole past 16 digits: even) */
        dec aa; int s;
        dec_abs(a, &aa);
        s = f_pow(&aa, b, r);
        if (odd_whole(b)) dec_neg(r, r);
        return s;
    }
    return f_pow(a, b, r);
}
static int trig1(int (*f)(const dec *, dec *), const dec *a, dec *r)
{
    if (dec_isnan(a)) return qnan(r);
    if (dec_isinf(a)) return bad(r);
    return f(a, r);
}
int dec_sin(const dec *a, dec *r) { return trig1(f_sin, a, r); }
int dec_cos(const dec *a, dec *r) { return trig1(f_cos, a, r); }
int dec_tan(const dec *a, dec *r) { return trig1(f_tan, a, r); }   /* (tan 90: a NaN, flagged) */
int dec_asin(const dec *a, dec *r) { return trig1(f_asin, a, r); }
int dec_acos(const dec *a, dec *r) { return trig1(f_acos, a, r); }
int dec_atan2(const dec *y, const dec *x, dec *r)        /* infinities as IEEE's atan2, in (-180, 180] */
{
    int deg;
    if (dec_isnan(y) || dec_isnan(x)) return qnan(r);
    if (dec_isinf(y)) { deg = dec_isinf(x) ? (x->neg ? 135 : 45) : 90; dec_int(r, y->neg ? -deg : deg); return DEC_OK; }
    if (dec_isinf(x)) { dec_int(r, x->neg ? 180 : 0); return DEC_OK; }
    return f_atan2(y, x, r);
}
int dec_round(const dec *a, int n, dec *r) { if (!dec_isfinite(a)) { *r = *a; return DEC_OK; } return f_round(a, n, r); }
int dec_floor(const dec *a, dec *r) { if (!dec_isfinite(a)) { *r = *a; return DEC_OK; } return f_floor(a, r); }
int dec_ceil(const dec *a, dec *r) { if (!dec_isfinite(a)) { *r = *a; return DEC_OK; } return f_ceil(a, r); }
int dec_whole(const dec *a, long *v) { return dec_isfinite(a) && f_whole(a, v); }

static const char *spec_text(const dec *a) { return dec_isnan(a) ? "nan" : a->neg ? "-inf" : "inf"; }
void dec_text(const dec *a, char *s) { if (!dec_isfinite(a)) { strcpy(s, spec_text(a)); return; } f_text(a, s); }
void dec_print(const dec *a, char *s) { if (!dec_isfinite(a)) { strcpy(s, spec_text(a)); return; } f_print(a, s); }
int dec_fmt(const dec *a, int n, char *s, int size)
{
    if (!dec_isfinite(a)) { if ((int)strlen(spec_text(a)) >= size) return 0; strcpy(s, spec_text(a)); return 1; }
    return f_fmt(a, n, s, size);
}
/* the words: inf, infinity, nan, in any case, a sign before inf; whole words only (not "info", "nancy") */
int dec_parse(const char *s, int *used, dec *r)
{
    static const char *const W[3] = { "infinity", "inf", "nan" };
    int k, i = 0, neg = 0, n;
    char c;
    if (s[i] == '+' || s[i] == '-') { neg = s[i] == '-'; i++; }
    for (k = 0; k < 3; k++) {
        for (n = 0; W[k][n] && (s[i + n] | 32) == W[k][n]; n++) ;
        if (W[k][n]) continue;
        c = s[i + n];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.') continue;
        if (k == 2) { if (i) break; dec_nan(r); } else dec_inf(r, neg);   /* (no sign on nan) */
        *used = i + n;
        return DEC_OK;
    }
    return f_parse(s, used, r);
}
int dec_to_fix(const dec *a, int shift, s32 *v)
{
    if (dec_isnan(a)) return DEC_DOMAIN;
    if (dec_isinf(a)) return DEC_OVERFLOW;
    return f_to_fix(a, shift, v);
}
