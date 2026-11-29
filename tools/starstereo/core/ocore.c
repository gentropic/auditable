/*
 * OCORE.C -- oriented drill core. A plane cut by the core shows as an ellipse
 * on its surface; what the geologist measures there:
 *
 *   alpha  the angle between the plane and the core axis, 0..90 (90: the plane
 *          square across the core)
 *   beta   round the core, clockwise looking downhole, from the reference line
 *          (the bottom of the hole -- the orientation mark -- or its top) to
 *          the downhole end of the ellipse's long axis, 0..360
 *   gamma  for a line on the plane: from that same end of the long axis,
 *          clockwise as seen from the downhole side, -180..180
 *
 * In the hole's own frame: h along the hole, downhole; b the bottom line, the
 * steepest way down square to h (for a vertical hole there is none, and North
 * stands in); c = h x b, so that b, c turn clockwise looking along h. The
 * long axis's downhole end then points d = cos(beta) b + sin(beta) c, and the
 * pole is
 *
 *   n = sin(alpha) h - cos(alpha) d
 *
 * Checked against structr (Stephan, R): hole 225/45, alpha 60, beta 320 gives
 * 025.0/70.0; alpha 45, beta 220 gives 329.4/28.0. The convention is
 * Holcombe's and Dips'. Integer only, like the rest of the engine.
 */
#include "ocore.h"

static void axpy(s32 a, const dvec *x, s32 b, const dvec *y, dvec *o)   /* a x + b y, Q2.30 */
{
    o->e = mulsh(a, x->e, 30) + mulsh(b, y->e, 30);
    o->n = mulsh(a, x->n, 30) + mulsh(b, y->n, 30);
    o->u = mulsh(a, x->u, 30) + mulsh(b, y->u, 30);
}

/* the hole's frame: h, b, c */
static void frame(s32 azi, s32 plunge, int ref, dvec *h, dvec *b, dvec *c)
{
    dvec down;
    s32 k;
    st_line(deg_norm(azi), plunge, h);                   /* (an upward hole: plunge negative, u > 0) */
    down.e = 0; down.n = 0; down.u = -FRAC_ONE;
    k = st_dot(&down, h);
    axpy(FRAC_ONE, &down, -k, h, b);                     /* down, less its part along the hole */
    if (mulsh(b->e, b->e, 30) + mulsh(b->n, b->n, 30) + mulsh(b->u, b->u, 30) < (FRAC_ONE >> 16)) {
        dvec north;                                      /* vertical: North, square to the hole */
        north.e = 0; north.n = FRAC_ONE; north.u = 0;
        k = st_dot(&north, h);
        axpy(FRAC_ONE, &north, -k, h, b);
    }
    st_unit(b);
    if (ref == OC_TOP) { b->e = -b->e; b->n = -b->n; b->u = -b->u; }
    st_cross(h, b, c);
    st_unit(c);
}

static int in_range(s32 alpha, s32 beta)
{
    return alpha >= 0 && alpha <= FIX(90) && beta >= 0 && beta <= FIX(360);
}

/* the pole, before the hemisphere is chosen: it leans downhole (n . h = sin alpha) */
static void pole_of(s32 azi, s32 plunge, s32 alpha, s32 beta, int ref, dvec *h, dvec *n, dvec *d)
{
    dvec b, c;
    s32 ca, sa, cb, sb;
    frame(azi, plunge, ref, h, &b, &c);
    cordic_rot(beta, &cb, &sb);
    axpy(cb, &b, sb, &c, d);
    cordic_rot(alpha, &ca, &sa);
    axpy(sa, h, -ca, d, n);
    st_unit(n);
}

int oc_plane(s32 azi, s32 plunge, s32 alpha, s32 beta, int ref, dvec *pole)
{
    dvec h, d;
    if (!in_range(alpha, beta)) return 0;
    pole_of(azi, plunge, alpha, beta, ref, &h, pole, &d);
    st_lower(pole);
    return 1;
}

int oc_line(s32 azi, s32 plunge, s32 alpha, s32 beta, s32 gamma, int ref, dvec *line)
{
    dvec h, n, d, L0, m, w;
    s32 k, cg, sg;
    if (!in_range(alpha, beta) || gamma < -FIX(360) || gamma > FIX(360)) return 0;
    pole_of(azi, plunge, alpha, beta, ref, &h, &n, &d);
    k = st_dot(&h, &n);                                  /* the long axis, downhole end: h in the plane */
    axpy(FRAC_ONE, &h, -k, &n, &L0);
    if (mulsh(L0.e, L0.e, 30) + mulsh(L0.n, L0.n, 30) + mulsh(L0.u, L0.u, 30) < (FRAC_ONE >> 16)) L0 = d;   /* (alpha 90: a circle; beta's line) */
    st_unit(&L0);
    m.e = -n.e; m.n = -n.n; m.u = -n.u;                  /* seen from downhole: turning about -n */
    st_cross(&m, &L0, &w);
    cordic_rot(gamma, &cg, &sg);
    axpy(cg, &L0, sg, &w, line);
    st_unit(line);
    st_lower(line);
    return 1;
}
