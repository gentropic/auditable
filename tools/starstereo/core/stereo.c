/*
 * STEREO.C -- the STAR30 engine (see STEREO.H). Integer arithmetic only.
 */
#include <stdlib.h>
#include <string.h>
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

#ifndef FIELD_EDITION
int st_turned = 0, st_hold = 0;
dvec st_vc[3] = { { ONE, 0, 0 }, { 0, ONE, 0 }, { 0, 0, ONE } };
#define TURNED (st_turned && !st_hold)
void st_to_view(const dvec *w, dvec *v)
{
    dvec r;
    r.e = m30(w->e, st_vc[0].e) + m30(w->n, st_vc[1].e) + m30(w->u, st_vc[2].e);
    r.n = m30(w->e, st_vc[0].n) + m30(w->n, st_vc[1].n) + m30(w->u, st_vc[2].n);
    r.u = m30(w->e, st_vc[0].u) + m30(w->n, st_vc[1].u) + m30(w->u, st_vc[2].u);
    *v = r;
}
void st_from_view(const dvec *v, dvec *w)
{
    dvec r;
    r.e = st_dot(v, &st_vc[0]); r.n = st_dot(v, &st_vc[1]); r.u = st_dot(v, &st_vc[2]);
    *w = r;
}
void st_view_reset(void)
{
    st_turned = 0;
    st_vc[0].e = ONE; st_vc[0].n = 0; st_vc[0].u = 0;
    st_vc[1].e = 0; st_vc[1].n = ONE; st_vc[1].u = 0;
    st_vc[2].e = 0; st_vc[2].n = 0; st_vc[2].u = ONE;
}
void st_view_tidy(void)
{
    s32 k;
    st_unit(&st_vc[0]);
    k = st_dot(&st_vc[1], &st_vc[0]);                    /* North made square to East, then Up = East x North */
    st_vc[1].e -= m30(k, st_vc[0].e); st_vc[1].n -= m30(k, st_vc[0].n); st_vc[1].u -= m30(k, st_vc[0].u);
    st_unit(&st_vc[1]);
    st_cross(&st_vc[0], &st_vc[1], &st_vc[2]);
    st_unit(&st_vc[2]);
}
#else
#define TURNED 0
#endif

void st_project(const dvec *d0, int proj, s32 *x, s32 *y)
{
    dvec d = *d0;
    s32 half, f;
#ifndef FIELD_EDITION
    if (TURNED) st_to_view(d0, &d);
#endif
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
#ifdef FIELD_EDITION
int st_inverse(s32 x, s32 y, int proj, dvec *d)      /* (no turned view in 1.9: no wrapper) */
#else
static int inverse_(s32 x, s32 y, int proj, dvec *d)
#endif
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
#ifndef FIELD_EDITION
int st_inverse(s32 x, s32 y, int proj, dvec *d)
{
    if (!inverse_(x, y, proj, d)) return 0;
    if (TURNED) st_from_view(d, d);                      /* (a point of the turned net: the direction of the world there) */
    return 1;
}
#endif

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
#ifndef FIELD_EDITION
    if (TURNED) st_to_view(&pole, &pole);                /* (the half below the turned view's horizon: made there) */
#endif
    basis(&pole, &e1, &e2);
    if (e2.u > 0) { e2.e = -e2.e; e2.n = -e2.n; e2.u = -e2.u; }   /* the half below the horizon */
    for (k = 0; k < n; k++) {
        cordic_rot(n > 1 ? (s32)((DEG180 / (n - 1)) * k) : 0, &c, &s);
        out[k].e = m30(c, e1.e) + m30(s, e2.e);
        out[k].n = m30(c, e1.n) + m30(s, e2.n);
        out[k].u = m30(c, e1.u) + m30(s, e2.u);
#ifndef FIELD_EDITION
        if (TURNED) st_from_view(&out[k], &out[k]);      /* (back to the world: st_project turns it again) */
#endif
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

#ifndef FIELD_EDITION
/* ---- the bins (STEREO.H): a cube map -- a face by a direction's largest component, its other two over that one cut
   into k x k cells -- each direction in it twice, as d and as -d (the data are axial: near the rim a node's
   neighbours are across the net; with both ends in, near is just near). Only the index and which end are kept: the
   dot is always taken with d itself, as the rows always have, so every term summed is the same term. A node visits
   the cells whose centre is within its cut-off angle plus the cell's own radius (padded: the arithmetic's error is
   far smaller than the pad), and of a direction's two ends counts only the one on its side (dot > 0: the end d;
   dot < 0: -d; dot 0 counts nothing in any of the counts once the cut-off is above 0). The sums are of integers, so
   their order can't change them: the counts are the same counts ---- */
long st_bins_min = 4096;                                  /* (fewer: the plain loop is as quick) */
#define BIN_PAD (1L << 14)                                /* 2^-16 */
#define BIN_MINCOS (ONE / 8)                              /* a cut-off wider than ~83 degrees: every cell anyway */
static struct {
    const dvec *d;
    long n, ncell, *start, *ent, *vis;                    /* ent: index << 1 | (1: the end -d); vis: a node's cells */
    int k;
    dvec *cc;                                             /* each cell's centre */
    s32 *cr, *sr;                                         /* the cos and sin of its radius, padded outward */
} B;

static long bin_of(const dvec *v, int neg, int k)
{
    s32 e = neg ? -v->e : v->e, nn = neg ? -v->n : v->n, u = neg ? -v->u : v->u;
    s32 ae = sabs(e), an = sabs(nn), au = sabs(u), big, p, q;
    long face, ci, cj;
    if (ae >= an && ae >= au) { face = e < 0; big = ae; p = nn; q = u; }
    else if (an >= au) { face = 2 + (nn < 0); big = an; p = e; q = u; }
    else { face = 4 + (u < 0); big = au; p = e; q = nn; }
    p = divsh(p, big, 30); q = divsh(q, big, 30);         /* (within -1..1: big is the largest) */
    ci = (((long)(p >> 10) + (1L << 20)) * k) >> 21; if (ci > k - 1) ci = k - 1; if (ci < 0) ci = 0;
    cj = (((long)(q >> 10) + (1L << 20)) * k) >> 21; if (cj > k - 1) cj = k - 1; if (cj < 0) cj = 0;
    return (face * k + ci) * k + cj;
}
static void bin_dir(int face, s32 p, s32 q, dvec *v)       /* the direction at (p, q) on a face: bin_of's inverse */
{
    s32 one = (face & 1) ? -ONE : ONE;
    if (face < 2) { v->e = one; v->n = p; v->u = q; }
    else if (face < 4) { v->n = one; v->e = p; v->u = q; }
    else { v->u = one; v->e = p; v->n = q; }
    st_unit(v);
}
void st_bins_free(void)
{
    free(B.start); free(B.ent); free(B.vis); free(B.cc); free(B.cr); free(B.sr);
    memset(&B, 0, sizeof B);
}
int st_bins_build(const dvec *d, long n)
{
    long i, c;
    int k, f, a, b, ng;
    st_bins_free();
    if (n <= 0 || n < st_bins_min || n > (1L << 29)) return 0;
    k = n >= 2000000L ? 64 : n >= 200000L ? 32 : 16;      /* (more data: smaller cells pay) */
    B.k = k; B.ncell = 6L * k * k;
    B.start = (long *)calloc((size_t)B.ncell + 1, sizeof(long));
    B.ent = (long *)malloc((size_t)(2 * n) * sizeof(long));
    B.vis = (long *)malloc((size_t)B.ncell * sizeof(long));
    B.cc = (dvec *)malloc((size_t)B.ncell * sizeof(dvec));
    B.cr = (s32 *)malloc((size_t)B.ncell * sizeof(s32)); B.sr = (s32 *)malloc((size_t)B.ncell * sizeof(s32));
    if (!B.start || !B.ent || !B.vis || !B.cc || !B.cr || !B.sr) { st_bins_free(); return 0; }
    for (i = 0; i < n; i++) for (ng = 0; ng < 2; ng++) B.start[bin_of(&d[i], ng, k) + 1]++;   /* a counting sort */
    for (c = 0; c < B.ncell; c++) B.start[c + 1] += B.start[c];
    for (c = 0; c < B.ncell; c++) B.vis[c] = B.start[c];
    for (i = 0; i < n; i++) for (ng = 0; ng < 2; ng++) B.ent[B.vis[bin_of(&d[i], ng, k)]++] = i << 1 | ng;
    for (f = 0; f < 6; f++) for (a = 0; a < k; a++) for (b = 0; b < k; b++) {   /* each cell: its centre, its radius */
        s32 w = (ONE / k) * 2, p0 = -ONE + a * w, q0 = -ONE + b * w, cmin = ONE, t;
        dvec cen, cor;
        int z;
        c = ((long)f * k + a) * k + b;
        bin_dir(f, p0 + w / 2, q0 + w / 2, &cen);
        for (z = 0; z < 4; z++) {                          /* (the farthest point of a cell from its centre: a corner) */
            bin_dir(f, (z & 1) ? p0 + w : p0, (z & 2) ? q0 + w : q0, &cor);
            if ((t = st_dot(&cen, &cor)) < cmin) cmin = t;
        }
        B.cc[c] = cen;
        B.cr[c] = cmin - BIN_PAD;
        t = frac_sqrt(ONE - m30(B.cr[c], B.cr[c])) + BIN_PAD;
        B.sr[c] = t > ONE ? ONE : t;
    }
    B.d = d; B.n = n;
    return 1;
}
/* the cells holding every direction within angle acos(c) of node (c > 0), into vis -- B.ncell longs, the caller's own
   (st_bins_scratch: counts may run on several threads at once, each with its own): how many; -1: no bins for these
   data, or a cut-off too wide to be worth them -- visit every direction */
static long bin_cells(const dvec *d, long n, const dvec *node, s32 c, long *vis)
{
    s32 s, thr;
    long m = 0, cl;
    if (!vis || B.d != d || B.n != n || c < BIN_MINCOS) return -1;
    s = frac_sqrt(ONE - m30(c, c)) + BIN_PAD; if (s > ONE) s = ONE;
    c -= BIN_PAD;
    for (cl = 0; cl < B.ncell; cl++) {
        if (B.start[cl] == B.start[cl + 1]) continue;
        thr = m30(c, B.cr[cl]) - m30(s, B.sr[cl]) - BIN_PAD;   /* cos(the cut-off + the cell's radius), padded */
        if (st_dot(node, &B.cc[cl]) >= thr) vis[m++] = cl;
    }
    return m;
}
/* each direction a node's cells hold, the end on the node's side: its index, and the dot (as the plain loop takes it) */
#define BIN_EACH(node, mm, dot) \
    for (bv = 0; bv < nv; bv++) for (be = B.start[vis[bv]]; be < B.start[vis[bv] + 1]; be++) \
        if ((mm = B.ent[be] >> 1), (dot = st_dot(node, &d[mm])), ((B.ent[be] & 1) ? dot >= 0 : dot <= 0)) continue; else
long *st_bins_scratch(void) { return B.ncell ? (long *)malloc((size_t)B.ncell * sizeof(long)) : 0; }

/* the count at one node, any direction (a grid's node, or the lattice's: LATTICE.C): the directions within the cone,
   each by its weight q (Q16.16, scaled by the caller so the weights total n: the sum to the nearest whole) or, q null,
   one each -- so Kamb's expected count and sigma stand */
long st_count_cone(const dvec *d, const s32 *q, long n, const dvec *node, s32 cosc, long *vis)
{
    long m, nv = bin_cells(d, n, node, cosc, vis), bv, be;
    s32 dot;
    if (!q) {
        long c = 0;
        if (nv >= 0) { BIN_EACH(node, m, dot) if (sabs(dot) >= cosc) c++; }
        else for (m = 0; m < n; m++) if (sabs(st_dot(node, &d[m])) >= cosc) c++;
        return c;
    } else {
        acc64 c;
        acc_zero(&c);
        acc_add(&c, 32768L);                                       /* (to the nearest) */
        if (nv >= 0) { BIN_EACH(node, m, dot) if (sabs(dot) >= cosc) acc_add(&c, q[m]); }
        else for (m = 0; m < n; m++) if (sabs(st_dot(node, &d[m])) >= cosc) acc_add(&c, q[m]);
        return acc_div(&c, 65536L);
    }
}
/* the exponential kernels (modified Kamb, kernel density) at one node: the sum over the data of exp(-f (1 - |cos|)),
   each times its weight (q, Q16.16, if any) -- in 1/256ths of a count (a smooth sum is not a whole number). A term
   under 2^-17 is left out (it can't move a 256th), which is also what keeps a large dataset quick: with f large only
   the nearby data count. f is Q16.16 shifted right fsh places (f * 2^fsh the real one): a large dataset's modified
   Kamb (n / 4.5 past 32 767) needs room Q16.16 hasn't -- with fsh 0 the arithmetic is what it always was */
#define LOG2E_Q30 1549082005L                           /* log2(e), Q2.30 */
long st_count_exp(const dvec *d, const s32 *q, long n, const dvec *node, s32 f, int fsh, long *vis)
{
    s32 cut, xlim, xx, t, w, dot;
    long m, nv, bv, be;
    acc64 c;
    /* the cut-off: a term is left out once t >= 17, that is once 1 - |cos| >= 17 ln 2 / f -- so nothing with |cos|
       below 1 - 17 ln 2 / f counts (17 ln 2 = 11.78350, Q16.16 rounded up: the cut-off a little wider, never narrower) */
    cut = fsh ? ONE - divsh(772248L, f, 30 - fsh) : f > FIX(12) ? ONE - divsh(772248L, f, 30) : 0;
    xlim = fsh ? divsh(FIX(12), f, 30 - fsh) : ONE + 1;   /* (1 - |cos| past 12 / f: t past 17, left out before it could overflow) */
    acc_zero(&c);
    acc_add(&c, 128);                                          /* (to the nearest 256th) */
    nv = bin_cells(d, n, node, cut, vis);
    if (nv >= 0) {
        BIN_EACH(node, m, dot) {
            if ((xx = ONE - sabs(dot)) >= xlim) continue;
            t = mulsh(mulsh(f, xx, 30 - fsh), LOG2E_Q30, 30);
            if (t >= FIX(17)) continue;
            w = fix_exp2(-t);
            if (q) w = mulsh(w, q[m], 16);
            acc_add(&c, w);
        }
    } else for (m = 0; m < n; m++) {
        if ((xx = ONE - sabs(st_dot(node, &d[m]))) >= xlim) continue;
        t = mulsh(mulsh(f, xx, 30 - fsh), LOG2E_Q30, 30);       /* f (1 - |cos|) log2 e, Q16.16 */
        if (t >= FIX(17)) continue;
        w = fix_exp2(-t);
        if (q) w = mulsh(w, q[m], 16);
        acc_add(&c, w);
    }
    return acc_div(&c, 256);
}

/* a g x g grid over the net, row j: each node's direction, or 0 where the grid has none (past the net's rim) --
   bearing's densityGrid nodes, and its mask (off past max(1.02, (1 + 1.5 step)^2)) */
int st_grid_node(int proj, int g, int i, int j, dvec *node)
{
    s32 step = divsh(2, g - 1, 30), x = -ONE + i * step, y = ONE - j * step, h, lim, limh;
    lim = ONE + step + step / 2;
    limh = mulsh(lim, lim, 31);                                    /* (1 + 1.5 step)^2 / 2 */
    if (limh < ONE / 2 + ONE / 100) limh = ONE / 2 + ONE / 100;    /* 1.02 / 2 */
    if (sabs(x) > (9L << 27) || sabs(y) > (9L << 27)) return 0;
    h = mulsh(x, x, 31) + mulsh(y, y, 31);
    if (h > limh) return 0;
    return st_inverse(x, y, proj, node);
}
/* counts in a cone round each node of row j of the grid. One row at a time (a season of 100 000 takes a while on a
   386: the caller can show progress); -1 where the grid has no node */
void st_counts_row(const dvec *d, long n, int proj, int g, s32 cosc, int j, long *row)
{
    long *vis = st_bins_scratch();
    dvec node;
    int i;
    for (i = 0; i < g; i++) row[i] = st_grid_node(proj, g, i, j, &node) ? st_count_cone(d, 0, n, &node, cosc, vis) : -1;
    free(vis);
}
/* the same row, each direction counted by its weight q */
void st_counts_row_w(const dvec *d, const s32 *q, long n, int proj, int g, s32 cosc, int j, long *row)
{
    long *vis = st_bins_scratch();
    dvec node;
    int i;
    for (i = 0; i < g; i++) row[i] = st_grid_node(proj, g, i, j, &node) ? st_count_cone(d, q, n, &node, cosc, vis) : -1;
    free(vis);
}
/* the exponential kernels, a row */
void st_counts_row_exp(const dvec *d, const s32 *q, long n, int proj, int g, s32 f, int fsh, int j, long *row)
{
    long *vis = st_bins_scratch();
    dvec node;
    int i;
    for (i = 0; i < g; i++) row[i] = st_grid_node(proj, g, i, j, &node) ? st_count_exp(d, q, n, &node, f, fsh, vis) : -1;
    free(vis);
}
#endif
#ifdef FIELD_EDITION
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
