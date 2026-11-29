/*
 * GEOM.C -- the geometry tools of the structural geologist's desk (the
 * angle between, the intersection, true and apparent dips, rakes, the
 * three-point problem, a cone through three points), rotations (about any
 * axis, untilting, levelling a plunging axis) and the reading of a fold from
 * its pi diagram (axis, cylindricity, limbs, interlimb angle, axial plane,
 * Fleuty's classes). Integer only, like the rest of the engine.
 */
#include "geom.h"
#include <stdlib.h>
#include "fixmath.h"

static s32 m30(s32 a, s32 b) { return mulsh(a, b, 30); }
static int tiny(const dvec *v) { return m30(v->e, v->e) + m30(v->n, v->n) + m30(v->u, v->u) < (FRAC_ONE >> 20); }
static void neg(dvec *v) { v->e = -v->e; v->n = -v->n; v->u = -v->u; }
static void lower(dvec *v) { if (v->u > 0 || (v->u == 0 && (v->n < 0 || (v->n == 0 && v->e < 0)))) neg(v); }

s32 geo_angle(const dvec *a, const dvec *b, int axial)
{
    s32 d = st_dot(a, b);
    if (axial && d < 0) d = -d;
    if (d > FRAC_ONE) d = FRAC_ONE;
    if (d < -FRAC_ONE) d = -FRAC_ONE;
    return frac_acos(d);
}

int geo_intersect(const dvec *p1, const dvec *p2, dvec *line)
{
    st_cross(p1, p2, line);
    if (tiny(line)) return 0;
    st_unit(line); lower(line);
    return 1;
}
int geo_plane2(const dvec *l1, const dvec *l2, dvec *pole) { return geo_intersect(l1, l2, pole); }   /* (the same cross) */

int geo_apparent(const dvec *pole, s32 trend, dvec *line)
{
    dvec q;
    s32 c, s;
    cordic_rot(trend, &c, &s);
    q.e = c; q.n = -s; q.u = 0;                          /* the section's pole: horizontal, square to the trend */
    return geo_intersect(pole, &q, line);
}

/* the plane's strike (right-hand rule) and dip lines */
static void strike_dip(s32 dd, s32 dip, dvec *s, dvec *d)
{
    st_line(deg_norm(dd - FIX(90)), 0, s);
    st_line(deg_norm(dd), dip, d);
}
void geo_rake_line(s32 dd, s32 dip, s32 rake, dvec *line)
{
    dvec s, d;
    s32 c, sn;
    strike_dip(dd, dip, &s, &d);
    cordic_rot(rake, &c, &sn);
    line->e = m30(c, s.e) + m30(sn, d.e);
    line->n = m30(c, s.n) + m30(sn, d.n);
    line->u = m30(c, s.u) + m30(sn, d.u);
    st_unit(line); lower(line);
}
s32 geo_line_rake(s32 dd, s32 dip, const dvec *line, s32 *off)
{
    dvec s, d, p;
    s32 x, y, r;
    strike_dip(dd, dip, &s, &d);
    x = st_dot(line, &s); y = st_dot(line, &d);
    if (y < 0 || (y == 0 && x < 0)) { x = -x; y = -y; }   /* (the line's downward end, toward the dip) */
    r = cordic_atan2(y, x);
    if (r < 0) r += FIX(180);
    if (off) { st_pole(dd, dip, &p); *off = FIX(90) - geo_angle(line, &p, 1); }
    return r;
}

int geo_three(const long p[3][3], dvec *pole)
{
    long a[3], b[3], m = 0;
    dvec u, v;
    int k, sh = 0;
    for (k = 0; k < 3; k++) {
        a[k] = p[1][k] - p[0][k]; b[k] = p[2][k] - p[0][k];
        if (labs(a[k]) > m) m = labs(a[k]);
        if (labs(b[k]) > m) m = labs(b[k]);
    }
    if (!m) return 0;
    while (m >= (1L << 29)) { m >>= 1; sh--; }           /* scaled to just under half of one: the cross can't overflow */
    while (m < (1L << 28)) { m <<= 1; sh++; }
#define SC(x) (sh >= 0 ? (s32)((x) << sh) : (s32)((x) >> -sh))
    u.e = SC(a[0]); u.n = SC(a[1]); u.u = SC(a[2]);
    v.e = SC(b[0]); v.n = SC(b[1]); v.u = SC(b[2]);
#undef SC
    return geo_intersect(&u, &v, pole);
}

int geo_cone3(const dvec *a, const dvec *b, const dvec *c, dvec *axis, s32 *half)
{
    dvec u, v;
    u.e = (b->e >> 1) - (a->e >> 1); u.n = (b->n >> 1) - (a->n >> 1); u.u = (b->u >> 1) - (a->u >> 1);
    v.e = (c->e >> 1) - (a->e >> 1); v.n = (c->n >> 1) - (a->n >> 1); v.u = (c->u >> 1) - (a->u >> 1);
    st_cross(&u, &v, axis);
    if (tiny(axis)) return 0;
    st_unit(axis);
    if (st_dot(axis, a) < 0) neg(axis);                  /* the axis on the points' side */
    *half = geo_angle(axis, a, 0);
    return 1;
}

/* Rodrigues: v cos t + (k x v) sin t + k (k . v)(1 - cos t) */
void geo_rotate(const dvec *v, const dvec *axis, s32 angle, dvec *out)
{
    dvec k = *axis, kv;
    s32 c, s, kd, w;
    st_unit(&k);
    cordic_rot(angle, &c, &s);
    st_cross(&k, v, &kv);
    kd = st_dot(&k, v);
    w = m30(kd, FRAC_ONE - c);
    out->e = m30(v->e, c) + m30(kv.e, s) + m30(k.e, w);
    out->n = m30(v->n, c) + m30(kv.n, s) + m30(k.n, w);
    out->u = m30(v->u, c) + m30(kv.u, s) + m30(k.u, w);
    st_unit(out);
}

/* the turn (about `axis`, by +a or -a) that brings `probe` to where `want` says: vertical (1) or horizontal (0) */
static s32 which(const dvec *axis, s32 a, const dvec *probe, int vertical)
{
    dvec t1, t2;
    s32 u1, u2;
    geo_rotate(probe, axis, a, &t1); geo_rotate(probe, axis, -a, &t2);
    u1 = t1.u < 0 ? -t1.u : t1.u; u2 = t2.u < 0 ? -t2.u : t2.u;
    return vertical ? (u1 >= u2 ? a : -a) : (u1 <= u2 ? a : -a);
}
void geo_untilt(const dvec *v, s32 dd, s32 dip, dvec *out)
{
    dvec s, d, p;
    strike_dip(dd, dip, &s, &d);
    st_pole(dd, dip, &p);
    geo_rotate(v, &s, which(&s, dip, &p, 1), out);
}
void geo_level(const dvec *v, const dvec *axis, dvec *out)
{
    dvec r;
    s32 tr, pl;
    st_to_line(axis, &tr, &pl);
    st_line(deg_norm(tr + FIX(90)), 0, &r);
    geo_rotate(v, &r, which(&r, pl, axis, 0), out);
}

/* ---- folds ---- */
int geo_hinge_surface(const dvec *axes, long n, dvec *pole, s32 *spread)
{
    s32 T[6];
    st_eigen E;
    if (n < 3) return 0;
    st_tensor(axes, n, T);
    if (!st_eigen3(T, &E)) return 0;
    *pole = E.vec[2]; lower(pole);
    *spread = FIX(90) - frac_acos(frac_sqrt(E.val[2] < 0 ? 0 : E.val[2]));
    return 1;
}
int geo_fold_of(const dvec *poles, long n, geo_fold *f)
{
    s32 T[6], sp, tr, pl, add, adip, rake;
    st_eigen E;
    acc64 s[2][3];
    dvec b, m, bis;
    long i;
    int k;
    if (n < 3) return 0;
    st_tensor(poles, n, T);
    if (!st_eigen3(T, &E)) return 0;
    f->axis = E.vec[2]; lower(&f->axis);
    sp = frac_sqrt(E.val[2] < 0 ? 0 : E.val[2]);          /* rms sine of the distance from the girdle */
    f->spread = FIX(90) - frac_acos(sp);
    b = E.vec[0]; m = E.vec[1];
    for (k = 0; k < 2; k++) { acc_zero(&s[k][0]); acc_zero(&s[k][1]); acc_zero(&s[k][2]); f->nlimb[k] = 0; }
    for (i = 0; i < n; i++) {                            /* each pole toward the bisector, then by side */
        dvec o = poles[i];
        if (st_dot(&o, &b) < 0) neg(&o);
        k = st_dot(&o, &m) >= 0 ? 0 : 1;
        acc_add(&s[k][0], o.e); acc_add(&s[k][1], o.n); acc_add(&s[k][2], o.u);
        f->nlimb[k]++;
    }
    for (k = 0; k < 2; k++) {
        if (!f->nlimb[k]) { f->limb[k] = b; continue; }
        f->limb[k].e = acc_div(&s[k][0], f->nlimb[k]); f->limb[k].n = acc_div(&s[k][1], f->nlimb[k]); f->limb[k].u = acc_div(&s[k][2], f->nlimb[k]);
        st_unit(&f->limb[k]);
    }
    f->interlimb = FIX(180) - geo_angle(&f->limb[0], &f->limb[1], 0);
    bis.e = (f->limb[0].e >> 1) + (f->limb[1].e >> 1); bis.n = (f->limb[0].n >> 1) + (f->limb[1].n >> 1); bis.u = (f->limb[0].u >> 1) + (f->limb[1].u >> 1);
    st_unit(&bis);
    if (!geo_intersect(&f->axis, &bis, &f->axial)) f->axial = m;
    for (k = 0; k < 2; k++) lower(&f->limb[k]);
    /* Fleuty (1964): tightness by the interlimb angle; attitude by the hinge's plunge and the axial plane's dip */
    f->tightness = f->interlimb >= FIX(120) ? "gentle" : f->interlimb >= FIX(70) ? "open" : f->interlimb >= FIX(30) ? "close" : f->interlimb >= FIX(5) ? "tight" : "isoclinal";
    st_to_line(&f->axis, &tr, &pl);
    st_to_plane(&f->axial, &add, &adip);
    rake = geo_line_rake(add, adip, &f->axis, 0);
    if (rake > FIX(90)) rake = FIX(180) - rake;          /* the hinge's pitch in the axial plane */
    if (adip >= FIX(80)) f->attitude = pl < FIX(10) ? "upright horizontal" : pl >= FIX(80) ? "vertical" : "upright plunging";
    else if (adip < FIX(10)) f->attitude = "recumbent";
    else f->attitude = pl < FIX(10) ? "inclined horizontal" : rake >= FIX(80) ? "reclined" : "inclined plunging";
    return 1;
}
