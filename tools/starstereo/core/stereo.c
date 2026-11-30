/*
 * STEREO.C -- the STAR30 engine (see STEREO.H). Integer arithmetic only.
 */
#include "stereo.h"

#define ONE      FRAC_ONE
#define DEG90    (90L << 16)
#define DEG180   (180L << 16)

static s32 sabs(s32 v) { return v < 0 ? -v : v; }
static s32 m30(s32 a, s32 b) { return mulsh(a, b, 30); }

/* ---- attitudes <-> directions ---- */

void st_line(s32 trend, s32 plunge, dvec *d)
{
    s32 ct, st, cp, sp;
    cordic_rot(trend, &ct, &st);
    cordic_rot(plunge, &cp, &sp);
    d->e = m30(cp, st);
    d->n = m30(cp, ct);
    d->u = -sp;
}

/* a plane dipping `dip` toward `dipdir` has its pole at trend dipdir+180, plunge 90-dip */
void st_pole(s32 dipdir, s32 dip, dvec *d) { st_line(dipdir + DEG180, DEG90 - dip, d); }

void st_lower(dvec *d) { if (d->u > 0) { d->e = -d->e; d->n = -d->n; d->u = -d->u; } }

s32 st_dot(const dvec *a, const dvec *b) { return m30(a->e, b->e) + m30(a->n, b->n) + m30(a->u, b->u); }

void st_cross(const dvec *a, const dvec *b, dvec *c)
{
    dvec r;
    r.e = m30(a->n, b->u) - m30(a->u, b->n);
    r.n = m30(a->u, b->e) - m30(a->e, b->u);
    r.u = m30(a->e, b->n) - m30(a->n, b->e);
    *c = r;
}

/* to unit length. A short vector (a cross product of near-parallel rows) is
   first shifted up, so the division keeps its bits. */
void st_unit(dvec *d)
{
    s32 m = sabs(d->e), len;
    if (sabs(d->n) > m) m = sabs(d->n);
    if (sabs(d->u) > m) m = sabs(d->u);
    if (m == 0) { d->e = 0; d->n = 0; d->u = -ONE; return; }
    while (m >= (1L << 29)) { d->e >>= 1; d->n >>= 1; d->u >>= 1; m >>= 1; }
    while (m < (1L << 28)) { d->e <<= 1; d->n <<= 1; d->u <<= 1; m <<= 1; }
    len = frac_sqrt(m30(d->e, d->e) + m30(d->n, d->n) + m30(d->u, d->u));
    d->e = divsh(d->e, len, 30);
    d->n = divsh(d->n, len, 30);
    d->u = divsh(d->u, len, 30);
}

void st_to_line(const dvec *d0, s32 *trend, s32 *plunge)
{
    dvec d = *d0;
    s32 h;
    st_lower(&d);
    h = frac_sqrt(m30(d.e, d.e) + m30(d.n, d.n));
    *trend = h ? deg_norm(cordic_atan2(d.e, d.n)) : 0;
    *plunge = cordic_atan2(-d.u, h);
}

void st_to_plane(const dvec *pole, s32 *dipdir, s32 *dip)
{
    s32 tr, pl;
    st_to_line(pole, &tr, &pl);
    *dipdir = deg_norm(tr + DEG180);
    *dip = DEG90 - pl;
}

/* ---- the net. Equal-area (bearing's x*sqrt(2/(1-z)), the primitive at sqrt 2)
   scaled to a primitive of 1 is x / sqrt(1-z); equal-angle is x / (1-z).
   No trigonometry: a square root and a division. ---- */

void st_project(const dvec *d0, int proj, s32 *x, s32 *y)
{
    dvec d = *d0;
    s32 half, f;
    st_lower(&d);
    half = ONE / 2 - d.u / 2;                        /* (1 - z) / 2, in [1/2, 1]: 1 - z itself reaches 2.0, */
                                                     /* which Q2.30 can't hold (a vertical line) */
    if (proj == ST_EQUAL_ANGLE) { *x = divsh(d.e, half, 29); *y = divsh(d.n, half, 29); return; }
    f = frac_sqrt(divsh(ONE / 2, half, 30));         /* 1/sqrt(1-z), in [0.707, 1] */
    *x = m30(d.e, f);
    *y = m30(d.n, f);
}

/* a point of the net back to a direction (bearing's inverse, and its rim
   extension: a little past the primitive, the upper hemisphere). r^2 is kept
   as r^2/2 until it is known to fit. */
int st_inverse(s32 x, s32 y, int proj, dvec *d)
{
    s32 h, r2, s;
    if (sabs(x) > (9L << 27) || sabs(y) > (9L << 27)) return 0;   /* |x|, |y| > 1.125: off the net */
    h = mulsh(x, x, 31) + mulsh(y, y, 31);                         /* r^2 / 2 */
    if (h >= (3L << 28)) return 0;                                 /* r^2 >= 1.5 */
    r2 = 2 * h;
    if (proj == ST_EQUAL_ANGLE) {
        s = ONE / 2 + h;                                           /* (1 + r^2) / 2: past the rim 1 + r^2 passes 2.0 */
        d->e = divsh(x, s, 30);                                    /* 2x / (1 + r^2) */
        d->n = divsh(y, s, 30);
        d->u = divsh(h - ONE / 2, s, 30);                          /* (r^2 - 1) / (1 + r^2) */
        return 1;
    }
    s = 2 * frac_sqrt(ONE / 2 - r2 / 4);                           /* sqrt(2 - r^2) */
    d->e = m30(x, s);
    d->n = m30(y, s);
    d->u = r2 - ONE;
    return 1;
}

/* two unit vectors at right angles to a: the horizontal one first (its
   strike), then a x that; for a vertical a, East and North */
static void basis(const dvec *a, dvec *e1, dvec *e2)
{
    e1->e = a->n; e1->n = -a->e; e1->u = 0;
    if (sabs(e1->e) < 64 && sabs(e1->n) < 64) { e1->e = ONE; e1->n = 0; }
    st_unit(e1);
    st_cross(a, e1, e2);
    st_unit(e2);
}

int st_gcircle(const dvec *pole0, dvec *out, int n)
{
    dvec pole = *pole0, e1, e2;
    s32 c, s;
    int k;
    st_unit(&pole);
    basis(&pole, &e1, &e2);
    if (e2.u > 0) { e2.e = -e2.e; e2.n = -e2.n; e2.u = -e2.u; }   /* the half below the horizon */
    for (k = 0; k < n; k++) {
        cordic_rot(n > 1 ? (s32)((DEG180 / (n - 1)) * k) : 0, &c, &s);
        out[k].e = m30(c, e1.e) + m30(s, e2.e);
        out[k].n = m30(c, e1.n) + m30(s, e2.n);
        out[k].u = m30(c, e1.u) + m30(s, e2.u);
    }
    return n;
}

int st_scircle(const dvec *axis0, s32 half, dvec *out, int n)
{
    dvec a = *axis0, e1, e2;
    s32 ca, sa, c, s;
    int k;
    st_unit(&a);
    basis(&a, &e1, &e2);
    cordic_rot(half, &ca, &sa);
    for (k = 0; k < n; k++) {
        cordic_rot(n > 1 ? (s32)(((360L << 16) / (n - 1)) * k) : 0, &c, &s);
        out[k].e = m30(ca, a.e) + m30(sa, m30(c, e1.e) + m30(s, e2.e));
        out[k].n = m30(ca, a.n) + m30(sa, m30(c, e1.n) + m30(s, e2.n));
        out[k].u = m30(ca, a.u) + m30(sa, m30(c, e1.u) + m30(s, e2.u));
    }
    return n;
}

/* ---- the orientation tensor: sums in 64 bits (a field season is 100 000
   products), then divided by n ---- */

void st_tensor(const dvec *d, long n, s32 T[6])
{
    acc64 a[6];
    long i;
    int k;
    for (k = 0; k < 6; k++) acc_zero(&a[k]);
    for (i = 0; i < n; i++) {
        acc_add(&a[0], m30(d[i].e, d[i].e)); acc_add(&a[1], m30(d[i].e, d[i].n)); acc_add(&a[2], m30(d[i].e, d[i].u));
        acc_add(&a[3], m30(d[i].n, d[i].n)); acc_add(&a[4], m30(d[i].n, d[i].u)); acc_add(&a[5], m30(d[i].u, d[i].u));
    }
    for (k = 0; k < 6; k++) T[k] = acc_div(&a[k], (s32)n);
}

/* B x (B symmetric, packed like T) */
static void symv(const s32 B[6], const dvec *x, dvec *y)
{
    y->e = m30(B[0], x->e) + m30(B[1], x->n) + m30(B[2], x->u);
    y->n = m30(B[1], x->e) + m30(B[3], x->n) + m30(B[4], x->u);
    y->u = m30(B[2], x->e) + m30(B[4], x->n) + m30(B[5], x->u);
}

/* the eigenvector of B for the eigenvalue lam: the longest cross product of
   two rows of B - lam I (they are all at right angles to it) */
static void eigvec(const s32 B[6], s32 lam, dvec *v)
{
    dvec r0, r1, r2, c[3];
    s32 best = -1, m;
    int k, pick = 0;
    r0.e = B[0] - lam; r0.n = B[1];       r0.u = B[2];
    r1.e = B[1];       r1.n = B[3] - lam; r1.u = B[4];
    r2.e = B[2];       r2.n = B[4];       r2.u = B[5] - lam;
    st_cross(&r0, &r1, &c[0]); st_cross(&r0, &r2, &c[1]); st_cross(&r1, &r2, &c[2]);
    for (k = 0; k < 3; k++) {
        m = sabs(c[k].e); if (sabs(c[k].n) > m) m = sabs(c[k].n); if (sabs(c[k].u) > m) m = sabs(c[k].u);
        if (m > best) { best = m; pick = k; }
    }
    *v = c[pick];
    st_unit(v);
}

/*
 * Smith (1961): the eigenvalues of a symmetric 3x3 in closed form.
 *   q = tr/3,  B = T - qI,  p = sqrt(tr(B^2)/6),  r = det(B) / (2 p^3)
 *   phi = acos(r)/3;  l1 = q + 2p cos phi,  l3 = q + 2p cos(phi + 120),  l2 = 3q - l1 - l3
 * B is shifted up by a power of two first (its entries to [1/4, 1/2)), so a
 * tight cluster keeps its bits; det(B) / p^3 doesn't care about the scale.
 *
 * The axes: the eigenvalue standing furthest from the other two gives the
 * best-conditioned axis (from rows of B - lI); the other two lie in the plane
 * at right angles to it, found by one exact 2x2 rotation there. So a girdle
 * (S1 ~ S2) still has a sharp S3, and a cluster (S2 ~ S3) a sharp S1.
 */
int st_eigen3(const s32 T[6], st_eigen *E)
{
    s32 B[6], q, m, pp, p, p3, det, r, phi, c1, s1, c3, s3, l[3], gap12, gap23;
    s32 A, Bc, C, th, ct, stt;
    dvec iso, a, w, big, small, Ba;
    int k, sh = 0;

    q = (T[0] + T[3] + T[5]) / 3;
    B[0] = T[0] - q; B[1] = T[1]; B[2] = T[2]; B[3] = T[3] - q; B[4] = T[4]; B[5] = T[5] - q;
    m = 0;
    for (k = 0; k < 6; k++) if (sabs(B[k]) > m) m = sabs(B[k]);
    if (m < 16) {                                   /* T = I/3: no preferred orientation */
        E->val[0] = E->val[1] = E->val[2] = q;
        E->vec[0].e = 0; E->vec[0].n = 0; E->vec[0].u = -ONE;
        E->vec[1].e = 0; E->vec[1].n = ONE; E->vec[1].u = 0;
        E->vec[2].e = ONE; E->vec[2].n = 0; E->vec[2].u = 0;
        E->shape = ST_UNIFORM;
        return 0;
    }
    while (m < (1L << 28)) { m <<= 1; sh++; }
    while (m >= (1L << 29)) { m >>= 1; sh--; }
    for (k = 0; k < 6; k++) B[k] = sh >= 0 ? B[k] << sh : B[k] >> -sh;

    pp = (m30(B[0], B[0]) + m30(B[3], B[3]) + m30(B[5], B[5])) / 6
       + (m30(B[1], B[1]) + m30(B[2], B[2]) + m30(B[4], B[4])) / 3;
    p = frac_sqrt(pp);
    det = m30(B[0], m30(B[3], B[5]) - m30(B[4], B[4]))
        - m30(B[1], m30(B[1], B[5]) - m30(B[4], B[2]))
        + m30(B[2], m30(B[1], B[4]) - m30(B[3], B[2]));
    p3 = m30(m30(p, p), p);
    r = divsh(det, 2 * p3, 30);
    if (r > ONE) r = ONE;
    if (r < -ONE) r = -ONE;
    phi = frac_acos(r) / 3;
    cordic_rot(phi, &c1, &s1);
    cordic_rot(phi + (120L << 16), &c3, &s3);
    l[0] = m30(2 * p, c1);                          /* B's eigenvalues, still scaled */
    l[2] = m30(2 * p, c3);
    l[1] = -l[0] - l[2];

    /* the axes, in the scaled B (same vectors) */
    gap12 = l[0] - l[1]; gap23 = l[1] - l[2];
    eigvec(B, gap12 >= gap23 ? l[0] : l[2], &iso);
    a = iso;                                        /* a, w: the plane at right angles */
    if (sabs(iso.u) <= sabs(iso.e) && sabs(iso.u) <= sabs(iso.n)) { a.e = iso.n; a.n = -iso.e; a.u = 0; }
    else if (sabs(iso.e) <= sabs(iso.n)) { a.e = 0; a.n = iso.u; a.u = -iso.n; }
    else { a.e = iso.u; a.n = 0; a.u = -iso.e; }
    st_unit(&a);
    st_cross(&iso, &a, &w);
    st_unit(&w);
    symv(B, &a, &Ba); A = st_dot(&a, &Ba); Bc = st_dot(&w, &Ba);
    symv(B, &w, &Ba); C = st_dot(&w, &Ba);
    th = cordic_atan2(2 * Bc, A - C) / 2;           /* the 2x2's larger axis */
    cordic_rot(th, &ct, &stt);
    big.e = m30(ct, a.e) + m30(stt, w.e); big.n = m30(ct, a.n) + m30(stt, w.n); big.u = m30(ct, a.u) + m30(stt, w.u);
    small.e = m30(ct, w.e) - m30(stt, a.e); small.n = m30(ct, w.n) - m30(stt, a.n); small.u = m30(ct, w.u) - m30(stt, a.u);
    st_unit(&big); st_unit(&small);
    if (gap12 >= gap23) { E->vec[0] = iso; E->vec[1] = big; E->vec[2] = small; }
    else { E->vec[0] = big; E->vec[1] = small; E->vec[2] = iso; }
    for (k = 0; k < 3; k++) {
        st_lower(&E->vec[k]);
        E->val[k] = q + (sh >= 0 ? (sh ? (l[k] + (1L << (sh - 1))) >> sh : l[k]) : l[k] << -sh);
    }
    E->shape = gap12 >= gap23 ? ST_CLUSTER : ST_GIRDLE;
    return 1;
}

/* Woodcock (1977): K = ln(S1/S2) / ln(S2/S3). Clusters above 1, girdles below.
   *inf is set when S2 = S3 (K infinite); S3 <= 0 gives K = 0. */
s32 st_woodcock(const st_eigen *E, int *inf)
{
    s32 a, b;
    *inf = 0;
    if (E->val[2] <= 0) return 0;
    a = log2_frac(E->val[0]) - log2_frac(E->val[1]);
    b = log2_frac(E->val[1]) - log2_frac(E->val[2]);
    if (b <= 0) { *inf = 1; return 0x7FFFFFFFL; }
    return divsh(a, b, 16);
}

void st_mean(const dvec *d, long n, dvec *mean, s32 *rbar)
{
    acc64 se, sn, su;
    long i;
    dvec v;
    acc_zero(&se); acc_zero(&sn); acc_zero(&su);
    for (i = 0; i < n; i++) {
        v = d[i]; st_lower(&v);
        acc_add(&se, v.e); acc_add(&sn, v.n); acc_add(&su, v.u);
    }
    mean->e = acc_div(&se, (s32)n); mean->n = acc_div(&sn, (s32)n); mean->u = acc_div(&su, (s32)n);
    *rbar = frac_sqrt(m30(mean->e, mean->e) + m30(mean->n, mean->n) + m30(mean->u, mean->u));
    st_unit(mean);
}

/* ---- density ---- */

/* Kamb (1959), the cone at 3 sigma: cos = n / (n + 9). Then E = 9n/(n+9) and
   sd = 3n/(n+9) = E/3, so (count - E) / sd = count / sd - 3. */
s32 st_kamb_cos(long n) { return divsh((s32)n, (s32)(n + 9), 30); }
s32 st_kamb_sigma(long count, long n)
{
    s32 sd = divsh((s32)(3 * n), (s32)(n + 9), 16);               /* Q16.16, below 3 */
    return divsh((s32)count, sd, 16) - (3L << 16);                /* saturates past 32767 sigma */
}
/* a cone holding pct% of the hemisphere (pct Q16.16): its cap is 1 - cos */
s32 st_percent_cos(s32 pct) { return ONE - divsh(pct, 100L << 16, 30); }

/* counts in a cone round each node of a g x g grid over the net -- bearing's
   densityGrid nodes, and its mask (off past max(1.02, (1 + 1.5 step)^2)).
   One row at a time (a season of 100 000 takes a while on a 386: the caller
   can show progress). */
void st_counts_row(const dvec *d, long n, int proj, int g, s32 cosc, int j, long *row)
{
    s32 step = divsh(2, g - 1, 30), x, y, h, lim, limh, dot;
    dvec node;
    int i;
    long m, c;
    lim = ONE + step + step / 2;
    limh = mulsh(lim, lim, 31);                                    /* (1 + 1.5 step)^2 / 2 */
    if (limh < ONE / 2 + ONE / 100) limh = ONE / 2 + ONE / 100;    /* 1.02 / 2 */
    y = ONE - j * step;
    for (i = 0; i < g; i++) {
        x = -ONE + i * step;
        row[i] = -1;
        if (sabs(x) > (9L << 27) || sabs(y) > (9L << 27)) continue;
        h = mulsh(x, x, 31) + mulsh(y, y, 31);
        if (h > limh) continue;
        if (!st_inverse(x, y, proj, &node)) continue;
        c = 0;
#if defined(__WATCOMC__) && !defined(__386__)
        /* an 8086: most points are nowhere near the cone's edge, and three 16x16 IMULs on the directions cut to Q2.14
           settle them; only a dot within the error's margin (6 units of 2^-14 at most; margin 2^-11) takes the exact
           32-bit test -- so the counts are exactly the 386's */
        {   int ne = (int)(node.e >> 16), nn = (int)(node.n >> 16), nu = (int)(node.u >> 16);
            long c28 = cosc >> 2, M = 1L << 17, d16;
            for (m = 0; m < n; m++) {
                d16 = (long)ne * (int)(d[m].e >> 16) + (long)nn * (int)(d[m].n >> 16) + (long)nu * (int)(d[m].u >> 16);
                if (d16 < 0) d16 = -d16;
                if (d16 >= c28 + M) { c++; continue; }
                if (d16 < c28 - M) continue;
                dot = st_dot(&node, &d[m]);
                if (sabs(dot) >= cosc) c++;
            }
        }
#else
        for (m = 0; m < n; m++) {
            dot = st_dot(&node, &d[m]);
            if (sabs(dot) >= cosc) c++;
        }
#endif
        row[i] = c;
    }
}

#ifndef FIELD_EDITION
/* the same row, each direction counted by its weight q (Q16.16, scaled by the caller so the weights total n): the
   count is the sum of the weights in the cone, to the nearest whole -- so Kamb's expected count and sigma stand */
void st_counts_row_w(const dvec *d, const s32 *q, long n, int proj, int g, s32 cosc, int j, long *row)
{
    s32 step = divsh(2, g - 1, 30), x, y, h, lim, limh;
    dvec node;
    int i;
    long m;
    acc64 c;
    lim = ONE + step + step / 2;
    limh = mulsh(lim, lim, 31);
    if (limh < ONE / 2 + ONE / 100) limh = ONE / 2 + ONE / 100;
    y = ONE - j * step;
    for (i = 0; i < g; i++) {
        x = -ONE + i * step;
        row[i] = -1;
        if (sabs(x) > (9L << 27) || sabs(y) > (9L << 27)) continue;
        h = mulsh(x, x, 31) + mulsh(y, y, 31);
        if (h > limh) continue;
        if (!st_inverse(x, y, proj, &node)) continue;
        acc_zero(&c);
        acc_add(&c, 32768L);                                       /* (to the nearest) */
        for (m = 0; m < n; m++) if (sabs(st_dot(&node, &d[m])) >= cosc) acc_add(&c, q[m]);
        row[i] = acc_div(&c, 65536L);
    }
}
#endif
#ifndef FIELD_EDITION
/* the exponential kernels (modified Kamb, kernel density): at each node the sum over the data of exp(-f (1 - |cos|)),
   each times its weight (q, Q16.16, if any) -- in 1/256ths of a count (a smooth sum is not a whole number). A term
   under 2^-17 is left out (it can't move a 256th), which is also what keeps a large dataset quick: with f large only
   the nearby data count */
#define LOG2E_Q30 1549082005L                           /* log2(e), Q2.30 */
void st_counts_row_exp(const dvec *d, const s32 *q, long n, int proj, int g, s32 f, int j, long *row)
{
    s32 step = divsh(2, g - 1, 30), x, y, h, lim, limh, t, w;
    dvec node;
    int i;
    long m;
    acc64 c;
    lim = ONE + step + step / 2;
    limh = mulsh(lim, lim, 31);
    if (limh < ONE / 2 + ONE / 100) limh = ONE / 2 + ONE / 100;
    y = ONE - j * step;
    for (i = 0; i < g; i++) {
        x = -ONE + i * step;
        row[i] = -1;
        if (sabs(x) > (9L << 27) || sabs(y) > (9L << 27)) continue;
        h = mulsh(x, x, 31) + mulsh(y, y, 31);
        if (h > limh) continue;
        if (!st_inverse(x, y, proj, &node)) continue;
        acc_zero(&c);
        acc_add(&c, 128);                                          /* (to the nearest 256th) */
        for (m = 0; m < n; m++) {
            t = mulsh(mulsh(f, ONE - sabs(st_dot(&node, &d[m])), 30), LOG2E_Q30, 30);   /* f (1 - |cos|) log2 e, Q16.16 */
            if (t >= FIX(17)) continue;
            w = fix_exp2(-t);
            if (q) w = mulsh(w, q[m], 16);
            acc_add(&c, w);
        }
        row[i] = acc_div(&c, 256);
    }
}
#endif
void st_counts(const dvec *d, long n, int proj, int g, s32 cosc, long *counts)
{
    int j;
    for (j = 0; j < g; j++) st_counts_row(d, n, proj, g, cosc, j, counts + (long)j * g);
}

int st_parse_deg(const char *s, s32 *out)
{
    const char *p = s;
    long whole = 0, frac = 0, scale = 1;
    int neg = 0, digits = 0;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '-' || *p == '+') { neg = *p == '-'; p++; }
    while (*p >= '0' && *p <= '9') { if (whole < 100000L) whole = whole * 10 + (*p - '0'); p++; digits++; }
    if (*p == '.' || *p == ',') {
        p++;
        while (*p >= '0' && *p <= '9') { if (scale < 10000L) { frac = frac * 10 + (*p - '0'); scale *= 10; } p++; digits++; }
    }
    if (!digits) return 0;
    *out = (s32)((whole << 16) + (frac * 65536L + scale / 2) / scale);
    if (neg) *out = -*out;
    return (int)(p - s);
}
