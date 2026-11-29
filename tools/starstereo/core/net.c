/*
 * NET.C -- the net through a canvas: the graticule (every 10 degrees, both
 * diameters included), the contours (marching squares over the counts), the
 * great circles, the poles and lines, the eigenvectors and the beta circle.
 * Moved here from the DOS edition's VIEW.C unchanged in what it draws and in
 * what order: the DOS pictures are byte-identical across the move (the
 * identity test holds 36 of them).
 */
#include <stdio.h>
#include <string.h>
#include "doc.h"
#ifndef FIELD_EDITION
#include "fault.h"
#endif

int proj = ST_EQUAL_AREA, show_data = 1, show_gc = -1, contour = 0, show_stats = 1;

void net_at(const canvas *c, s32 x, s32 y, int *sx, int *sy)
{
    *sx = c->cx + (int)mulsh(x, c->r, 30);
    *sy = c->cy - (int)mulsh(y, c->ry ? c->ry : c->r, 30);   /* (ry: a screen whose pixels aren't square) */
}
void net_dot(const canvas *c, const dvec *d, int *sx, int *sy)
{
    s32 x, y;
    st_project(d, proj, &x, &y);
    net_at(c, x, y, sx, sy);
}
int net_dir(const canvas *c, int sx, int sy, dvec *d)
{
    s32 x, y;
    if (c->r <= 0) return 0;
    x = divsh(sx - c->cx, c->r, 30); y = divsh(c->cy - sy, c->r, 30);
    if ((long)(sx - c->cx) * (sx - c->cx) + (long)(sy - c->cy) * (sy - c->cy) > (long)c->r * c->r) return 0;
    if (!st_inverse(x, y, proj, d)) return 0;
    st_lower(d);
    return 1;
}

/* a run of directions: the lower-hemisphere stretches only, as lines */
static void path(canvas *c, const dvec *v, int k, int col, int dash)
{
    int i, x0 = 0, y0 = 0, x1, y1, have = 0;
    dvec w;
    for (i = 0; i < k; i++) {
        if (v[i].u > (1L << 22)) { have = 0; continue; }
        w = v[i];
        if (w.u > 0) w.u = 0;          /* on the horizon, give or take a rounding: not the antipode */
        net_dot(c, &w, &x1, &y1);
        if (have) { if (dash) c->dline(c, x0, y0, x1, y1, col, 3 * c->u, 3 * c->u); else c->line(c, x0, y0, x1, y1, col); }
        x0 = x1; y0 = y1; have = 1;
    }
}

static void graticule(canvas *c)
{
    dvec pole, ax, pts[73];
    int k, s;
    /* every 10 degrees, up to and INCLUDING 90: the vertical N-S plane (the meridian of dip 90) and the E-W great
       circle (the parallel of 90) are the net's two diameters, drawn once each */
    for (k = 1; k <= 9; k++) {
        for (s = 0; s < (k < 9 ? 2 : 1); s++) {
            st_pole((s ? 270L : 90L) << 16, (long)(k * 10) << 16, &pole);
            st_gcircle(&pole, pts, MAXGC);
            path(c, pts, MAXGC, C_GRID, 0);
        }
    }
    for (k = 1; k <= 9; k++) {
        for (s = 0; s < (k < 9 ? 2 : 1); s++) {
            ax.e = 0; ax.n = s ? -FRAC_ONE : FRAC_ONE; ax.u = 0;
            st_scircle(&ax, (long)(k * 10) << 16, pts, 73);
            path(c, pts, 73, C_GRID, 0);
        }
    }
    c->circle(c, c->cx, c->cy, c->r, C_INK);
    {   int ry = c->ry ? c->ry : c->r;
        c->line(c, c->cx, c->cy - ry, c->cx, c->cy - ry - 6 * c->u, C_INK);
        c->text(c, c->cx - 3 * c->u, c->cy - ry - c->north_dy, "N", C_INK, c->tall);
    }
}

/* the rim as geometry, for canvases with no clip region (DXF, HP-GL, PostScript as drawn here): a contour piece
   is one counting cell long, so it is wholly inside the net (kept), wholly outside (dropped), or crosses the rim
   once -- cut there, found by bisection in net coordinates (Q2.30). Returns 0 to drop the piece */
static int inside(s32 x, s32 y) { return mulsh(x, x, 30) + mulsh(y, y, 30) <= FRAC_ONE; }
static int rim_clip(s32 *x0, s32 *y0, s32 *x1, s32 *y1)
{
    int in0 = inside(*x0, *y0), in1 = inside(*x1, *y1), k;
    s32 ax, ay, bx, by, mx, my;
    if (in0 && in1) return 1;
    if (!in0 && !in1) return 0;
    if (in0) { ax = *x0; ay = *y0; bx = *x1; by = *y1; } else { ax = *x1; ay = *y1; bx = *x0; by = *y0; }
    for (k = 0; k < 24; k++) {                           /* a is inside, b outside: halve until they meet */
        mx = ax + (bx - ax) / 2; my = ay + (by - ay) / 2;
        if (inside(mx, my)) { ax = mx; ay = my; } else { bx = mx; by = my; }
    }
    if (in0) { *x1 = ax; *y1 = ay; } else { *x0 = ax; *y0 = ay; }
    return 1;
}

/* marching squares over the counts: a level's crossings, interpolated in counts */
static void level(canvas *c, const long *grid, s32 thr, int col)
{
    s32 step = divsh(2, G - 1, 30), v[4], px[4], py[4], t, ex[4], ey[4];
    int i, j, k, m, e, sx0, sy0, sx1, sy1;
    long q[4];
    for (j = 0; j < G - 1; j++) for (i = 0; i < G - 1; i++) {
        q[0] = grid[j * G + i]; q[1] = grid[j * G + i + 1]; q[2] = grid[(j + 1) * G + i + 1]; q[3] = grid[(j + 1) * G + i];
        if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
        px[0] = -FRAC_ONE + i * step; py[0] = FRAC_ONE - j * step;
        px[1] = px[0] + step; py[1] = py[0];
        px[2] = px[1]; py[2] = py[0] - step;
        px[3] = px[0]; py[3] = py[2];
        m = 0;
        for (k = 0; k < 4; k++) { v[k] = (s32)(q[k] << 16); if (v[k] >= thr) m |= 1 << k; }
        if (m == 0 || m == 15) continue;
        e = 0;
        for (k = 0; k < 4; k++) {
            int a = k, b = (k + 1) & 3;
            if (((m >> a) & 1) == ((m >> b) & 1)) continue;
            t = divsh(thr - v[a], v[b] - v[a], 16);
            ex[e] = px[a] + mulsh(px[b] - px[a], t, 16);
            ey[e] = py[a] + mulsh(py[b] - py[a], t, 16);
            e++;
        }
        for (k = 0; k + 1 < e; k += 2) {
            if (!c->clip && !rim_clip(&ex[k], &ey[k], &ex[k + 1], &ey[k + 1])) continue;
            net_at(c, ex[k], ey[k], &sx0, &sy0); net_at(c, ex[k + 1], ey[k + 1], &sx1, &sy1);
            c->line(c, sx0, sy0, sx1, sy1, col);
        }
    }
}

/* contour level k (0..3) for a method, in counts Q16: Kamb 2 4 6 8 sigma ((L+3) sd), or 1 2 4 8 per cent */
s32 net_threshold(int method, int k)
{
#ifndef FIELD_EDITION
    if (method == 3) return k < 3 ? divsh((s32)(25 * (k + 1) * fault_nd), 100, 16) : (s32)((fault_nd << 16) - 32768);   /* 25 50 75 100 % */
#endif
    if (method == 1) return (s32)((2 * k + 2 + 3) * (long)divsh((s32)(3 * n), (s32)(n + 9), 16));
    return divsh((s32)((1L << k) * n), 100, 16);
}

/* the active dataset on the net, as asked: contours (by method: the counts must be current), great circles in gcol,
   poles in pcol and lines in lcol, the eigenvectors. In this order -- the DOS pictures depend on it */
void net_data(canvas *c, int method, int gc, int gcol, int points, int pcol, int lcol, int stats)
{
    int i, x, y, k, u = c->u;
    dvec pts[MAXGC];
    static const char *nm[3] = { "1", "2", "3" };
    if (n && method) {
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        if (c->clip) c->clip(c, c->cx, c->cy, c->r);     /* the rim's nodes reach a little past it (no clip: cut as geometry) */
        for (k = 0; k < 4; k++) level(c, counts, net_threshold(method, k), lc[k]);
        if (c->clip) c->clip(c, 0, 0, 0);
    }
    if (gc)
        for (i = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i])) { st_gcircle(&rows[i].d, pts, MAXGC); path(c, pts, MAXGC, gcol, 0); }
    if (points)
        for (i = 0; i < nrows; i++) {
            if (!data_valid(&rows[i])) continue;
            net_dot(c, &rows[i].d, &x, &y);
            if (rows[i].kind == 0) c->fill(c, x - (c->mini ? 0 : u), y - (c->mini ? 0 : u), x + u, y + u, pcol);
            else c->circle(c, x, y, c->mini ? 1 : 2 * u, lcol);
            if (rows[i].flags & ROW_SEL) c->circle(c, x, y, c->mini ? 3 : 5 * u, C_HI);   /* selected: ringed */
        }
    if (n > 1 && stats) {
        analyse();
        if (E.shape != ST_UNIFORM) {
            if (E.shape == ST_GIRDLE) { st_gcircle(&E.vec[2], pts, MAXGC); path(c, pts, MAXGC, C_AXIS, 1); }
            for (k = 0; k < 3; k++) {
                net_dot(c, &E.vec[k], &x, &y);
                c->rect(c, x - 3 * u, y - 3 * u, x + 3 * u, y + 3 * u, C_AXIS);
                c->text(c, x + 5 * u, y - 9 * u, nm[k], C_AXIS, 0);
            }
        }
    }
}

#ifndef FIELD_EDITION
/* ---- faults on the net (FAULT.H): the hanging wall's movement as an arrow at the slip line's point (Angelier's
   convention, as wuffle's @gcu/stereonet draws it): a MAP arrow along the slip's horizontal part, 7 degrees long --
   outward for a normal component, inward for a reverse one, along the rim one way or the other for strike-slip.
   Where it would leave the lower hemisphere it ENDS at the point instead. And the P and T axes ---- */
int show_faults = 1;                     /* with no layers (STARSTER): what net_faults shows */
int show_tend = 0;                       /* the stress's tendency contoured beneath: 0 off, 1 slip, 2 dilation */
/* a point k degrees along the arrow and w to its right (Q16.16), about the line tr0/pl0 (cpl: cos of the plunge, at
   least 0.15); hr, ht: the arrow's radial (outward) and clockwise parts (Q2.30) */
static void arrow_pt(s32 tr0, s32 pl0, s32 cpl, s32 hr, s32 ht, s32 k, s32 w, dvec *d)
{
    s32 rad = mulsh(hr, k, 30) - mulsh(ht, w, 30), tan = mulsh(ht, k, 30) + mulsh(hr, w, 30), pl = pl0 - rad;
    if (pl < 0) pl = 0;
    if (pl > FIX(90)) pl = FIX(90);
    st_line(tr0 + divsh(tan, cpl, 30), pl, d);
}
static void slip_arrow(canvas *c, const fault_t *f, int col)
{
    s32 tr0, pl0, hr, ht, cpl, spl, k0, len = FIX(7), at = mulsh(FIX(7), 590558003L, 30), side = FIX(2) + FIX(2) / 5;
    dvec pts[5], head[3];
    int i;
    if ((f->slip.e < 0 ? -f->slip.e : f->slip.e) + (f->slip.n < 0 ? -f->slip.n : f->slip.n) < (1L << 20)) return;   /* vertical: no way */
    st_to_line(&f->line, &tr0, &pl0);
    cordic_rot(cordic_atan2(f->slip.e, f->slip.n) - tr0, &hr, &ht);
    cordic_rot(pl0, &cpl, &spl);
    if (cpl < 161061274L) cpl = 161061274L;              /* (cos >= 0.15: near the centre a degree of trend is short) */
    k0 = pl0 - mulsh(hr, len, 30) < 0 ? -len : 0;
    for (i = 0; i < 5; i++) arrow_pt(tr0, pl0, cpl, hr, ht, k0 + len / 4 * i, 0, &pts[i]);
    path(c, pts, 5, col, 0);
    arrow_pt(tr0, pl0, cpl, hr, ht, k0 + at, side, &head[0]);   /* the head: 0.55 of the way, 2.4 degrees either side */
    head[1] = pts[4];
    arrow_pt(tr0, pl0, cpl, hr, ht, k0 + at, -side, &head[2]);
    path(c, head, 3, col, 0);
}
void net_faults(canvas *c, int flags, int col)
{
    fault_cols fc;
    fault_t f;
    dvec p, t, b;
    long i;
    int x, y, u = c->u;
    if (!flags || !fault_find_cols(&fc)) return;
    for (i = 0; i < nrows; i++) {
        if (!fault_of(&rows[i], &fc, &f)) continue;
        if (flags & 1) {                                 /* the slip line's point (the measurement), ringed as lines are */
            net_dot(c, &f.line, &x, &y); c->circle(c, x, y, c->mini ? 1 : 2 * u, col);
        }
        if (f.sense == FS_NONE) continue;                /* (a line without a sense: no arrow, no axes) */
        if (flags & 1) slip_arrow(c, &f, col);
        if (flags & 2) {
            fault_pt(&f, &p, &t, &b);
            net_dot(c, &p, &x, &y); c->fill(c, x - 2 * u, y - 2 * u, x + 2 * u, y + 2 * u, C_INK);  /* P: a black square (red would read as poles) */
            net_dot(c, &t, &x, &y); c->circle(c, x, y, 3 * u, C_C2);                                  /* T: a blue ring */
        }
    }
}
#endif

#ifndef FIELD_EDITION
/* ---- the Mohr diagram (in the net's place: the screens, the prints, the exports): the stress held, normalised -- s3
   at 0, s1 at 1, s2 at phi along the normal stress; shear stress up, at the same scale. Its three circles, each shown
   layer's planes inside them in the layer's colour, and -- with magnitudes given -- Byerlee's friction line, 0.6,
   moved by the pore pressure: what lies above it would slip ---- */
int show_mohr = 0;
static void mohr_xy(const canvas *c, s32 sn, s32 tau, int *x, int *y)   /* (sn, tau) Q2.30 -> the canvas */
{
    *x = c->cx - c->r + (int)mulsh(sn, 2L * c->r, 30);
    *y = c->cy + c->r / 2 - (int)mulsh(tau, 2L * c->r, 30);
}
static void mohr_arc(canvas *c, s32 mid, s32 rad, int col)   /* the upper half of a circle on the normal stress axis */
{
    int k, x0 = 0, y0 = 0, x1, y1;
    s32 cs, sn;
    for (k = 0; k <= 48; k++) {
        cordic_rot((s32)(((180L << 16) / 48) * k), &cs, &sn);
        mohr_xy(c, mid + mulsh(rad, cs, 30), mulsh(rad, sn, 30), &x1, &y1);
        if (k) c->line(c, x0, y0, x1, y1, col);
        x0 = x1; y0 = y1;
    }
}
static void mohr_planes(canvas *c, int col)                /* the active dataset's planes, at their (sn, tau) */
{
    long i;
    s32 sn, tau;
    int x, y, u = c->u;
    for (i = 0; i < nrows; i++) {
        if (rows[i].kind != 0 || !data_valid(&rows[i])) continue;
        fault_on_plane(&fault_last, &rows[i].d, &sn, &tau);
        mohr_xy(c, sn, tau, &x, &y);
        c->fill(c, x - (c->mini ? 0 : u), y - (c->mini ? 0 : u), x + u, y + u, col);
    }
}
static void mohr_draw(canvas *c)
{
    const s32 ONE30 = 1L << 30, ph = fault_last.phi << 14;
    int u = c->u, x0, y0, x1, y1, i, keep = active;
    char t[48];
    mohr_xy(c, 0, 0, &x0, &y0); mohr_xy(c, ONE30, 0, &x1, &y1);
    if (!fault_have) { c->text(c, x0, c->cy - c->lh, "No stress held: Stress inversion first.", C_DIM, 0); return; }
    c->line(c, x0, y0, x1 + 8 * u, y0, C_INK);                  /* the axes */
    c->line(c, x0, y0, x0, y0 - c->r - 8 * u, C_INK);
    for (i = 0; i <= 4; i++) { int tx, ty; mohr_xy(c, ONE30 / 4 * i, 0, &tx, &ty); c->line(c, tx, ty, tx, ty + 4 * u, C_INK); }
    mohr_xy(c, ph, 0, &x1, &y1);
    c->text(c, x0 - 6 * u, y0 + 6 * u, "s3", C_INK, 0);
    c->text(c, x1 - 6 * u, y0 + 6 * u, "s2", C_INK, 0);
    mohr_xy(c, ONE30, 0, &x1, &y1);
    c->text(c, x1 - 6 * u, y0 + 6 * u, "s1", C_INK, 0);
    c->text(c, c->cx - 40 * u, y0 + 6 * u + c->lh, "normal stress", C_DIM, 0);
    c->text(c, x0 + 6 * u, y0 - c->r - 8 * u, "shear stress", C_DIM, 0);
    mohr_arc(c, ONE30 / 2, ONE30 / 2, C_INK);                  /* s3-s1, s3-s2, s2-s1 */
    mohr_arc(c, ph / 2, ph / 2, C_INK);
    mohr_arc(c, ph + (ONE30 - ph) / 2, (ONE30 - ph) / 2, C_INK);
    if (fault_mags) {                                           /* Byerlee: tau = 0.6 (sn + (s3 - pf)/(s1 - s3)), normalised */
        s32 a = divsh(fault_s3mag - fault_pf, fault_s1mag - fault_s3mag, 30), mu = 644245094L;   /* (0.6, Q2.30) */
        s32 sa = 0, sb = ONE30, ta = mulsh(mu, a, 30), tb = mulsh(mu, ONE30 + a, 30);
        if (ta < 0) { sa = -a; ta = 0; }                        /* (from where it crosses the axis) */
        if (tb > ONE30 / 2) { sb = divsh(ONE30 / 2, mu, 30) - a; tb = ONE30 / 2; }
        if (sa < sb && ta <= ONE30 / 2) {
            mohr_xy(c, sa, ta, &x0, &y0); mohr_xy(c, sb, tb, &x1, &y1);
            c->dline(c, x0, y0, x1, y1, C_C4, 4 * u, 3 * u);
            c->text(c, x1 - 70 * u, y1 - c->lh - 2 * u, "friction 0.6", C_C4, 0);
        }
    }
    if (nlayers) {                                              /* each shown layer's planes, in its colour */
        for (i = 0; i < nlayers; i++) if (layers[i].visible) { doc_select(layers[i].ds); mohr_planes(c, layers[i].pcol); }
        doc_select(keep);
    } else mohr_planes(c, C_POLE);
    {   char f[16], a1[16], a3[16];
        fdec(f, fault_last.phi, 16, 2);
        if (fault_mags) {                                   /* (the sizes given: the effective ones, the pore pressure off) */
            fdec(a1, fault_s1mag - fault_pf, 16, 2); fdec(a3, fault_s3mag - fault_pf, 16, 2);
            for (i = 0; i < 2; i++) {                       /* (80, not 80.00; 2.5, not 2.50) */
                char *q = i ? a3 : a1, *e = q + strlen(q);
                if (strchr(q, '.')) { while (e[-1] == '0') *--e = 0; if (e[-1] == '.') *--e = 0; }
            }
            sprintf(t, "Mohr: s1 %s, s3 %s (effective), phi %s", a1, a3, f);
        } else sprintf(t, "Mohr: s1 1, s3 0 (no sizes given), phi %s", f);
        c->text(c, c->cx - c->r, c->cy - c->r - c->lh, t, C_INK, 0); }
}
#endif
#ifdef FIELD_EDITION
#define MOHR_ON 0                                        /* (no Mohr diagram in the Field Edition) */
#else
#define MOHR_ON show_mohr
#endif

/* the net: the graticule, then the document's layers -- or, with none (the DOS edition), the one dataset as the
   settings say */
void net_draw(canvas *c)
{
    if (!nlayers && n && contour && cdirty) data_count(contour, proj, 0, 0);
#ifndef FIELD_EDITION
    if (show_mohr) { mohr_draw(c); return; }             /* (the Mohr diagram in the net's place) */
#endif
    graticule(c);
#ifndef FIELD_EDITION
    if (show_tend && fault_have) {                       /* the stress's tendency over every plane, beneath the data */
        static long tgrid[G * G];
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        int k;
        fault_tendency_grid(show_tend, proj, tgrid);
        if (c->clip) c->clip(c, c->cx, c->cy, c->r);
        for (k = 0; k < 4; k++) level(c, tgrid, (s32)((200L * (k + 1)) << 16), lc[k]);   /* 0.2 0.4 0.6 0.8 */
        if (c->clip) c->clip(c, 0, 0, 0);
    }
#endif
    if (nlayers) doc_draw_layers(c);
    else net_data(c, HAVE_COUNTS ? contour : 0, show_gc > 0, C_GC, show_data, C_POLE, C_LINE, show_stats);
#ifndef FIELD_EDITION
    if (!nlayers) net_faults(c, show_faults, C_INK);
    {
        int i, x, y, u = c->u;
        dvec pts[73];
        for (i = 0; i < novl; i++) {
            const overlay *o = &ovl[i];
            if (o->kind == OV_PLANE) { st_gcircle(&o->d, pts, MAXGC); path(c, pts, MAXGC, o->col, o->dash); }
            else if (o->kind == OV_SMALL) { st_scircle(&o->d, o->half, pts, 73); path(c, pts, 73, o->col, o->dash); }
            else if (o->kind == OV_ELLIPSE) {
                int k, s;
                dvec ax3;
                s32 ca, sa, cb, sb, ta, tb, cc, ss;
                st_cross(&o->d, &o->d2, &ax3);
                cordic_rot(o->half, &ca, &sa); cordic_rot(o->half2, &cb, &sb);
                ta = divsh(sa, ca, 30); tb = divsh(sb, cb, 30);   /* tangents of the semi-angles, Q2.30 (below 60 deg) */
                for (s = 0; s < 2; s++) {                         /* the cone, and its antipode: what crosses the
                                                                     primitive comes back on the far side */
                    for (k = 0; k < 73; k++) {
                        cordic_rot((s32)(((360L << 16) / 72) * k), &cc, &ss);
                        pts[k].e = o->d.e + mulsh(mulsh(ta, cc, 30), o->d2.e, 30) + mulsh(mulsh(tb, ss, 30), ax3.e, 30);
                        pts[k].n = o->d.n + mulsh(mulsh(ta, cc, 30), o->d2.n, 30) + mulsh(mulsh(tb, ss, 30), ax3.n, 30);
                        pts[k].u = o->d.u + mulsh(mulsh(ta, cc, 30), o->d2.u, 30) + mulsh(mulsh(tb, ss, 30), ax3.u, 30);
                        if (s) { pts[k].e = -pts[k].e; pts[k].n = -pts[k].n; pts[k].u = -pts[k].u; }
                        st_unit(&pts[k]);
                    }
                    path(c, pts, 73, o->col, o->dash);
                }
            }
            else {
                dvec w = o->d;
                st_lower(&w);
                net_dot(c, &w, &x, &y);
                c->rect(c, x - 3 * u, y - 3 * u, x + 3 * u, y + 3 * u, o->col);
                c->line(c, x - 4 * u, y, x + 4 * u, y, o->col); c->line(c, x, y - 4 * u, x, y + 4 * u, o->col);
                if (o->label[0]) c->text(c, x + 6 * u, y + 2 * u, o->label, o->col, 0);
            }
        }
    }
#endif
}

#ifndef FIELD_EDITION
overlay ovl[MAXOV];
int novl;
void ov_clear(void) { novl = 0; }
int ov_add(int kind, const dvec *d, s32 half, int col, int dash, const char *label)
{
    overlay *o;
    if (novl >= MAXOV) return 0;
    o = &ovl[novl++];
    o->kind = (char)kind; o->col = (char)col; o->dash = (char)dash; o->d = *d; o->half = half;
    strncpy(o->label, label ? label : "", sizeof o->label - 1); o->label[sizeof o->label - 1] = 0;
    return 1;
}
int ov_ellipse(const dvec *d, const dvec *d2, s32 a, s32 b, int col, int dash)
{
    overlay *o;
    if (novl >= MAXOV) return 0;
    o = &ovl[novl++];
    o->kind = OV_ELLIPSE; o->col = (char)col; o->dash = (char)dash; o->d = *d; o->d2 = *d2; o->label[0] = 0;
    o->half = a > FIX(60) ? FIX(60) : a; o->half2 = b > FIX(60) ? FIX(60) : b;   /* (a cone wider than 60: drawn at 60) */
    return 1;
}
long ov_blind(s32 azi, s32 plunge, s32 alpha)
{
    dvec h, a;
    long i, k = 0;
    s32 lim;
    st_line(deg_norm(azi), plunge, &h);
    a = h; a.e = -a.e; a.n = -a.n; a.u = -a.u;
    ov_add(OV_PLANE, &h, 0, C_DIM, 1, "");
    ov_add(OV_SMALL, &h, FIX(90) - alpha, C_DIM, 0, "");
    ov_add(OV_SMALL, &a, FIX(90) - alpha, C_DIM, 0, "");
    ov_add(OV_LINE, &h, 0, C_DIM, 0, "hole");
    cordic_rot(FIX(90) - alpha, &lim, &azi);             /* |pole . h| below cos(90 - alpha): inside */
    for (i = 0; i < nrows; i++) {
        s32 d;
        if (rows[i].kind || !data_valid(&rows[i])) continue;
        d = st_dot(&rows[i].d, &h);
        if (d < 0) d = -d;
        if (d < lim) k++;
    }
    return k;
}
#endif

/* ---- the panel and the figure (both editions' Windows / export side; the DOS screen keeps its own panel) ---- */
static const char *shape_name(void) { return E.shape == ST_GIRDLE ? "girdle" : E.shape == ST_CLUSTER ? "cluster" : "uniform"; }

void net_panel(canvas *c, int x, int y, const char *name, const char *hint)
{
    int lh = c->lh, u = c->u, k;
    char s[120], t1[16], t2[16];
    static const char *nm[3] = { "S1", "S2", "S3" };
    c->text(c, x, y, name, C_INK, 0);
    if (changed) c->text(c, x + (c->twidth ? c->twidth(c, name) : c->cw * (int)strlen(name)), y, "*", C_POLE, 0);
    y += lh;
    sprintf(s, "%ld plane%s, %ld line%s", nplanes, nplanes == 1 ? "" : "s", nlines, nlines == 1 ? "" : "s");
    c->text(c, x, y, s, C_INK, 0); y += lh;
    c->text(c, x, y, proj ? "equal-angle (Wulff)" : "equal-area (Schmidt)", C_DIM, 0); y += lh;
    c->text(c, x, y, "lower hemisphere", C_DIM, 0); y += lh + 8 * u;
    if (n > 1 && show_stats) {
        analyse();
        c->text(c, x, y, akind ? "of the lines:" : "of the poles:", C_DIM, 0); y += lh;
        for (k = 0; k < 3; k++) {
            fdec(t1, E.val[k], 30, 4); fatt(t2, &E.vec[k], 0);
            sprintf(s, "%s  %s   %s", nm[k], t1, t2);
            c->text(c, x, y, s, C_INK, 0); y += lh;
        }
        if (Kinf) strcpy(t1, "inf"); else fdec(t1, K, 16, 2);
        sprintf(s, "K  %s   %s", t1, shape_name()); c->text(c, x, y, s, C_INK, 0); y += lh;
        if (E.shape == ST_GIRDLE) { fatt(t1, &E.vec[2], 0); sprintf(s, "beta axis %s", t1); c->text(c, x, y, s, C_AXIS, 0); y += lh; }
        fatt(t1, &mean, akind == 0); fdec(t2, rbar, 30, 3);
        sprintf(s, "mean %s   R %s", t1, t2); c->text(c, x, y, s, C_INK, 0); y += lh;
    }
    if (contour && n && !MOHR_ON) {                   /* (the contours' and tendency's keys: of the net, not the Mohr diagram) */
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        y += 8 * u;
        c->text(c, x, y, contour == 1 ? "Kamb, 3 sigma cone" : contour == 3 ? "Right dihedra" : "1% counting", C_INK, 0); y += lh;
        for (k = 0; k < 4; k++) {
            c->fill(c, x, y + lh / 2 - 2 * u, x + 16 * u, y + lh / 2 + u, lc[k]);
            if (contour == 1) sprintf(s, "%d sigma", 2 * k + 2); else if (contour == 3) sprintf(s, "%d %% compression", 25 * k + 25); else sprintf(s, "%d %%", 1 << k);
            c->text(c, x + 22 * u, y, s, C_INK, 0); y += lh;
        }
    }
#ifndef FIELD_EDITION
    if (show_tend && fault_have && (show_tend == 2 || fault_mags) && !show_mohr) {   /* (the tendency's own block: it shares the colours) */
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        y += 8 * u;
        c->text(c, x, y, show_tend == 1 ? "Slip tendency (of its most)" : "Dilation tendency", C_INK, 0); y += lh;
        for (k = 0; k < 4; k++) {
            c->fill(c, x, y + lh / 2 - 2 * u, x + 16 * u, y + lh / 2 + u, lc[k]);
            sprintf(s, "0.%d", 2 * k + 2);
            c->text(c, x + 22 * u, y, s, C_INK, 0); y += lh;
        }
    }
#endif
    if (!nrows && hint) { y += 8 * u; c->text(c, x, y, hint, C_DIM, 0); }
}

void net_figure(canvas *c, int x, int y, int w, int h, const char *name, const char *hint)
{
    int u = c->u, pw = 230 * u, nw, r;
    if (w < 2 * pw) pw = w / 3;
    nw = w - pw;
    r = (nw < h ? nw : h) / 2 - 30 * u;
    if (r < 20 * u) r = 20 * u;
    c->cx = x + nw / 2; c->cy = y + h / 2 + 6 * u; c->r = r; c->ry = 0;
    c->north_dy = c->lh + 6 * u;
    net_draw(c);
    net_panel(c, x + nw + 6 * u, y + 16 * u, name, hint);
}
