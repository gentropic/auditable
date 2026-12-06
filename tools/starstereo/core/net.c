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
#include <stdlib.h>
#include "doc.h"
#include "lattice.h"
#ifndef FIELD_EDITION
#include "fault.h"
#ifndef FIELD_EDITION
#include "kin.h"
#include "geom.h"
#include "rose.h"
#include "unc.h"
#include "result.h"
#endif
#endif

int proj = ST_EQUAL_AREA, show_data = 1, show_gc = -1, contour = 0, show_stats = 1;
int net_quick = 0, net_turning = 0;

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
#ifndef FIELD_EDITION
    long qx0 = 0, qy0 = 0, qx1, qy1;
    int inview = 0, h0 = st_hold;
#endif
    dvec w;
    for (i = 0; i < k; i++) {
#ifndef FIELD_EDITION
        if (st_turned && !h0) {        /* the view turned: above or below ITS horizon -- the point kept in the view's
                                          frame and projected so (back to the world and turned again, a point on the
                                          horizon could come out a hair above it, and st_project would draw its
                                          antipode: a line across the net) */
            st_to_view(&v[i], &w);
            if (w.u > (1L << 22)) { have = 0; continue; }
            if (w.u > 0) w.u = 0;
            inview = 1;
        } else
#endif
        {
            if (v[i].u > (1L << 22)) { have = 0; continue; }
            w = v[i];
            if (w.u > 0) w.u = 0;      /* on the horizon, give or take a rounding: not the antipode */
        }
#ifndef FIELD_EDITION
        if (inview) st_hold = 1;
        if (c->lineq && !dash) {       /* a smooth canvas: the points unrounded, in 16ths of a pixel, so a curve is a curve */
            s32 px, py;
            st_project(&w, proj, &px, &py);
            st_hold = h0;
            qx1 = ((long)c->cx << 4) + mulsh(px, c->r << 4, 30);
            qy1 = ((long)c->cy << 4) - mulsh(py, (c->ry ? c->ry : c->r) << 4, 30);
            if (have) c->lineq(c, qx0, qy0, qx1, qy1, col);
            qx0 = qx1; qy0 = qy1; have = 1;
            continue;
        }
#endif
        net_dot(c, &w, &x1, &y1);
#ifndef FIELD_EDITION
        st_hold = h0;
#endif
        if (have) { if (dash) c->dline(c, x0, y0, x1, y1, col, 3 * c->u, 3 * c->u); else c->line(c, x0, y0, x1, y1, col); }
        x0 = x1; y0 = y1; have = 1;
    }
}

static void graticule(canvas *c)
{
    dvec pole, ax, pts[73];
    int k, s;
    /* the world's net: its meridians and small circles turn with the view, as the data does (wuffle's way), each cut
       at the view's horizon by path -- so a turned net still shows where north, the horizon and the world's great
       circles are. (The meridians are whole great circles and the small circles go all the way round, about N and
       about S: the parts a turn brings into view are there to be drawn) */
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
#ifndef FIELD_EDITION
    if (st_turned) return;                               /* (turned, the top isn't north: the net's text says where it is) */
#endif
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
static void level(canvas *c, const long *grid, s32 thr, int col, int frac)   /* (frac: the grid's fraction bits) */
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
        for (k = 0; k < 4; k++) { v[k] = (s32)(q[k] << (16 - frac)); if (v[k] >= thr) m |= 1 << k; }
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

#ifndef FIELD_EDITION
int cnt_lattice = LAT_DEFAULT;
int cnt_custom = 0, cnt_fill = 0;                        /* the levels typed (else each method's own), and filled bands */
s32 cnt_lv[4];                                           /* ... in the method's units, Q16.16 */
#endif
#ifndef FIELD_EDITION
/* the part of each grid cell at or above thr, filled: the square's corners that are in, and the points where its edges
   cross the level (a saddle -- two opposite corners in -- as its two corners apart). Drawn for each level in turn, low
   to high, so each band shows the colour of the level it reached. A point past the rim is brought in to it */
static void band_poly(canvas *c, s32 *px, s32 *py, int k, int col)
{
    int xy[16], i;
    for (i = 0; i < k; i++) {
        s32 x = px[i], y = py[i], r2 = mulsh(x, x, 30) + mulsh(y, y, 30);
        if (r2 > FRAC_ONE) { s32 r = frac_sqrt(r2); x = divsh(x, r, 30); y = divsh(y, r, 30); }
        net_at(c, x, y, &xy[2 * i], &xy[2 * i + 1]);
    }
    c->poly(c, xy, k, col);
}
static void band(canvas *c, const long *grid, s32 thr, int col, int frac)
{
    s32 step = divsh(2, G - 1, 30), v[4], cx[4], cy[4], px[8], py[8], t;
    int i, j, k, m, e;
    long q[4];
    for (j = 0; j < G - 1; j++) for (i = 0; i < G - 1; i++) {
        q[0] = grid[j * G + i]; q[1] = grid[j * G + i + 1]; q[2] = grid[(j + 1) * G + i + 1]; q[3] = grid[(j + 1) * G + i];
        if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
        cx[0] = -FRAC_ONE + i * step; cy[0] = FRAC_ONE - j * step;
        cx[1] = cx[0] + step; cy[1] = cy[0]; cx[2] = cx[1]; cy[2] = cy[0] - step; cx[3] = cx[0]; cy[3] = cy[2];
        m = 0;
        for (k = 0; k < 4; k++) { v[k] = (s32)(q[k] << (16 - frac)); if (v[k] >= thr) m |= 1 << k; }
        if (!m) continue;
        if (m == 5 || m == 10) {                         /* a saddle: each corner in, alone */
            for (k = 0; k < 4; k++) if (m >> k & 1) {
                int a = (k + 3) & 3, b = (k + 1) & 3;
                px[0] = cx[k]; py[0] = cy[k];
                t = divsh(thr - v[k], v[b] - v[k], 16); px[1] = cx[k] + mulsh(cx[b] - cx[k], t, 16); py[1] = cy[k] + mulsh(cy[b] - cy[k], t, 16);
                t = divsh(thr - v[k], v[a] - v[k], 16); px[2] = cx[k] + mulsh(cx[a] - cx[k], t, 16); py[2] = cy[k] + mulsh(cy[a] - cy[k], t, 16);
                band_poly(c, px, py, 3, col);
            }
            continue;
        }
        e = 0;
        for (k = 0; k < 4; k++) {                        /* round the square: the corners in, the crossings between */
            int b = (k + 1) & 3;
            if (m >> k & 1) { px[e] = cx[k]; py[e] = cy[k]; e++; }
            if ((m >> k & 1) != (m >> b & 1)) {
                t = divsh(thr - v[k], v[b] - v[k], 16);
                px[e] = cx[k] + mulsh(cx[b] - cx[k], t, 16); py[e] = cy[k] + mulsh(cy[b] - cy[k], t, 16); e++;
            }
        }
        if (e >= 3) band_poly(c, px, py, e, col);
    }
}

/* the lattice's counts (cnt_grid: LATTICE.H), each node where this projection puts it -- the counts the same in any --
   then each triangle's part of a level: its crossing (two edges, the level met along each, linearly), or its band
   filled (the corners in and the crossings between, as the square's but three corners: no saddles to settle). A
   crossing is found from the edge's lower-numbered end, so the two triangles that share it agree to the last bit and
   a line has no seams; on a smooth canvas it goes in 16ths of a pixel */
static void lat_cross(const s32 *px, const s32 *py, const s32 *v, const long *a, int i, int j, s32 thr, s32 *x, s32 *y)
{
    s32 t;
    if (a[i] > a[j]) { int k = i; i = j; j = k; }
    t = divsh(thr - v[i], v[j] - v[i], 16);
    *x = px[a[i]] + mulsh(px[a[j]] - px[a[i]], t, 16);
    *y = py[a[i]] + mulsh(py[a[j]] - py[a[i]], t, 16);
}
/* a level's segments, chained: each lies across a triangle from one of its edges to another, and an edge inside the
   lattice is crossed by the two triangles that share it -- so the segments meeting at an edge are the line's
   neighbours there. Their ends sorted by edge, each line is walked from one end to the other (from the rim, where it
   meets it; a closed loop from anywhere): its pieces drawn one after another, end to end, which a figure file writes
   as one path (EXPORT.C) */
typedef struct { long key; long seg; } lat_end;
static int lat_cmp(const void *p, const void *q)
{
    const lat_end *a = (const lat_end *)p, *b = (const lat_end *)q;
    return a->key < b->key ? -1 : a->key > b->key ? 1 : a->seg < b->seg ? -1 : a->seg > b->seg;
}
static void lat_seg(canvas *c, s32 x0, s32 y0, s32 x1, s32 y1, int col)
{
    if (c->lineq) {
        long ry = (c->ry ? c->ry : c->r) << 4;
        c->lineq(c, ((long)c->cx << 4) + mulsh(x0, c->r << 4, 30), ((long)c->cy << 4) - mulsh(y0, ry, 30),
            ((long)c->cx << 4) + mulsh(x1, c->r << 4, 30), ((long)c->cy << 4) - mulsh(y1, ry, 30), col);
    } else {
        int sx0, sy0, sx1, sy1;
        net_at(c, x0, y0, &sx0, &sy0); net_at(c, x1, y1, &sx1, &sy1);
        c->line(c, sx0, sy0, sx1, sy1, col);
    }
}
/* a level's segments, ns of them (each two ends, Q2.30, and the edge each end lies on), drawn as their lines: the
   lines that meet the rim (or the horizon: an end alone on its edge) walked from that end, then the loops */
static void lat_walk(canvas *c, long ns, const s32 *sx, const s32 *sy, const long *skey, lat_end *ends, char *done, int col)
{
    long k, at, s;
    int j;
    for (k = 0; k < 2 * ns; k++) { ends[k].key = skey[k]; ends[k].seg = k; }
    qsort(ends, (size_t)(2 * ns), sizeof *ends, lat_cmp);
    for (k = 0; k < ns; k++) done[k] = 0;
    for (j = 0; j < 2; j++)
        for (k = 0; k < 2 * ns; k++) {
            long end = ends[k].seg, prevkey;
            int alone = (k == 0 || ends[k - 1].key != ends[k].key) && (k + 1 == 2 * ns || ends[k + 1].key != ends[k].key);
            if (done[end / 2] || (j == 0 && !alone)) continue;
            at = end;                                    /* walk: in at this end, out at the segment's other */
            for (;;) {
                long out = at ^ 1, lo = 0, hi = 2 * ns - 1, mid, nb = -1;
                s = at / 2;
                done[s] = 1;
                lat_seg(c, sx[at], sy[at], sx[out], sy[out], col);
                prevkey = skey[out];
                while (lo < hi) { mid = (lo + hi) / 2; if (ends[mid].key < prevkey) lo = mid + 1; else hi = mid; }   /* (the first end on that edge) */
                for (; lo < 2 * ns && ends[lo].key == prevkey; lo++) if (!done[ends[lo].seg / 2]) { nb = ends[lo].seg; break; }
                if (nb < 0) break;
                at = nb;
            }
        }
}
static void lat_draw(canvas *c, int method, int fill)
{
    static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
    long nn = lat_build(cnt_grid), nt = lat_ntri(), i, a[3], ns;
    const long *T = lat_tris();
    s32 *px = (s32 *)malloc((size_t)nn * sizeof(s32)), *py = (s32 *)malloc((size_t)nn * sizeof(s32)), v[3], thr, x[4], y[4];
    s32 *sx = 0, *sy = 0;                                /* each segment's two ends (Q2.30) */
    long *skey = 0;                                      /* ... and the edges they lie on */
    lat_end *ends = 0;
    char *done = 0;
    int frac = CNT_FRAC(method), lv, j, m, e;
    if (px && py) for (i = 0; i < nn; i++) {
        dvec d;
        if (proj == ST_EQUAL_AREA && !st_turned) lat_disc(i, &px[i], &py[i]);
        else if (lat_dir(i, &d)) {
            if (d.u > 0) d.u = 0;                        /* (a rim node is on the rim as rounded, a hair outside it: its
                                                            direction a hair above the horizon, which st_project would
                                                            turn to its other end -- across the net, and every band and
                                                            line of the triangles round it with it) */
            st_project(&d, proj, &px[i], &py[i]);
        }
        else px[i] = py[i] = 0;
    }
    if (!fill) {                                         /* (a segment a triangle at most, for any level) */
        sx = (s32 *)malloc((size_t)nt * 2 * sizeof(s32)); sy = (s32 *)malloc((size_t)nt * 2 * sizeof(s32));
        skey = (long *)malloc((size_t)nt * 2 * sizeof(long)); ends = (lat_end *)malloc((size_t)nt * 2 * sizeof(lat_end));
        done = (char *)malloc((size_t)nt);
    }
    for (lv = 0; px && py && lv < 4; lv++) {
        thr = net_threshold(method, lv);
        ns = 0;
        for (i = 0; i < nt; i++) {
            m = 0;
            for (j = 0; j < 3; j++) { a[j] = T[3 * i + j]; v[j] = (s32)(counts[a[j]] << (16 - frac)); if (v[j] >= thr) m |= 1 << j; }
            if (fill) {
                if (!m) continue;
                for (e = 0, j = 0; j < 3; j++) {             /* round the triangle: the corners in, the crossings between */
                    int b = (j + 1) % 3;
                    if (m >> j & 1) { x[e] = px[a[j]]; y[e] = py[a[j]]; e++; }
                    if ((m >> j & 1) != (m >> b & 1)) { lat_cross(px, py, v, a, j, b, thr, &x[e], &y[e]); e++; }
                }
                if (e >= 3) band_poly(c, x, y, e, lc[lv]);
                continue;
            }
            if (m == 0 || m == 7 || !sx || !sy || !skey || !ends || !done) continue;
            for (e = 0, j = 0; j < 3 && e < 2; j++) {
                int b = (j + 1) % 3;
                if ((m >> j & 1) != (m >> b & 1)) {
                    lat_cross(px, py, v, a, j, b, thr, &sx[2 * ns + e], &sy[2 * ns + e]);
                    skey[2 * ns + e] = a[j] < a[b] ? a[j] * nn + a[b] : a[b] * nn + a[j];
                    e++;
                }
            }
            if (e == 2) ns++;
        }
        if (fill || !ns) continue;
        lat_walk(c, ns, sx, sy, skey, ends, done, lc[lv]);
    }
    free(px); free(py); free(sx); free(sy); free(skey); free(ends); free(done);
}

/* ---- the lattice on a turned view (Rotate on the net): the counts were made at the world's nodes, so turning moves
   the contours and counts nothing. The view's lower hemisphere is partly the world's upper one, where the lattice has
   no nodes -- but the counts are axial, the count at -d the count at d: the whole sphere's lattice is the hemisphere's
   and its mirror through the centre (its rim's opposite nodes its own: the rim is even), met at the rim. Each triangle
   is taken twice, as it is and mirrored; its crossings found on the sphere (along the chord, from the lower-numbered
   end as above, so neighbours agree); a line's piece above the view's horizon cut off there, a band's polygon cut by
   the horizon's plane (Sutherland & Hodgman 1974); what is left projected. An end cut at the horizon ends its line ---- */
static long lt_nn, lt_in;
static int lt_m;
static dvec *lt_v;                                         /* each node's direction in the view */
static long lt_idx(long a, int mir)                        /* a node of a triangle's copy: itself; mirrored, the rim's
                                                              opposite node, else a node of the mirror (a + nn) */
{
    if (!mir) return a;
    if (a >= lt_in) return lt_in + (a - lt_in + lt_m / 2) % lt_m;
    return a + lt_nn;
}
static void lt_dir(long i, dvec *d)                        /* node i (as lt_idx gives it) in the view */
{
    if (i < lt_nn) { *d = lt_v[i]; return; }
    d->e = -lt_v[i - lt_nn].e; d->n = -lt_v[i - lt_nn].n; d->u = -lt_v[i - lt_nn].u;
}
static void lt_mix(const dvec *a, const dvec *b, s32 t, int sh, dvec *r)   /* a + (b - a) t (t: 2^sh is 1) */
{
    r->e = a->e + mulsh(b->e - a->e, t, sh); r->n = a->n + mulsh(b->n - a->n, t, sh); r->u = a->u + mulsh(b->u - a->u, t, sh);
}
static void lt_xy(dvec d, s32 *x, s32 *y)                   /* a direction of the view, on the net (no turn: it is turned) */
{
    int h = st_hold;
    st_unit(&d);
    st_hold = 1; st_project(&d, proj, x, y); st_hold = h;
}
static void lt_horizon(const dvec *p, const dvec *q, dvec *r)   /* where the chord p (below) to q (above) meets the horizon */
{
    lt_mix(p, q, divsh(-p->u, q->u - p->u, 30), 30, r);
    r->u = 0;
}
static void lat_turned(canvas *c, int method, int fill)
{
    static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
    long nt = lat_ntri(), i, a[3], ns = 0;
    const long *T = lat_tris();
    s32 *sx = 0, *sy = 0, v[3], thr;
    long *skey = 0;
    lat_end *ends = 0;
    char *done = 0;
    int frac = CNT_FRAC(method), lv, j, m, e, mir, k;
    dvec d[3], pt[8], q[8];
    lt_nn = lat_build(cnt_grid); lt_in = lat_inner(); lt_m = lat_rim();
    if (!(lt_v = (dvec *)malloc((size_t)lt_nn * sizeof(dvec)))) return;
    for (i = 0; i < lt_nn; i++) { if (!lat_dir(i, &lt_v[i])) lt_v[i].e = lt_v[i].n = 0, lt_v[i].u = -FRAC_ONE; st_to_view(&lt_v[i], &lt_v[i]); }
    if (!fill) {
        sx = (s32 *)malloc((size_t)nt * 4 * sizeof(s32)); sy = (s32 *)malloc((size_t)nt * 4 * sizeof(s32));
        skey = (long *)malloc((size_t)nt * 4 * sizeof(long)); ends = (lat_end *)malloc((size_t)nt * 4 * sizeof(lat_end));
        done = (char *)malloc((size_t)nt * 2);
        if (!sx || !sy || !skey || !ends || !done) goto out;
    }
    for (lv = 0; lv < 4; lv++) {
        thr = net_threshold(method, lv);
        ns = 0;
        for (mir = 0; mir < 2; mir++) for (i = 0; i < nt; i++) {
            m = 0;
            for (j = 0; j < 3; j++) {
                long t0 = T[3 * i + j];
                a[j] = lt_idx(t0, mir); lt_dir(a[j], &d[j]);
                v[j] = (s32)(counts[t0 >= lt_in && mir ? a[j] : t0] << (16 - frac));   /* (a rim node mirrored: its opposite's own count) */
                if (v[j] >= thr) m |= 1 << j;
            }
            if (d[0].u > 0 && d[1].u > 0 && d[2].u > 0) continue;   /* (wholly above the horizon: the other copy shows it) */
            if (fill) {
                int nq = 0;
                if (!m) continue;
                for (e = 0, j = 0; j < 3; j++) {             /* the corners in and the crossings, on the sphere */
                    int b = (j + 1) % 3, lo = a[j] < a[b] ? j : b, hi = lo == j ? b : j;
                    if (m >> j & 1) pt[e++] = d[j];
                    if ((m >> j & 1) != (m >> b & 1)) lt_mix(&d[lo], &d[hi], divsh(thr - v[lo], v[hi] - v[lo], 16), 16, &pt[e++]);
                }
                for (j = 0; j < e; j++) {                    /* cut by the horizon: what is below it */
                    const dvec *p = &pt[j], *n2 = &pt[(j + 1) % e];
                    if (p->u <= 0) q[nq++] = *p;
                    if ((p->u <= 0) != (n2->u <= 0)) { if (p->u <= 0) lt_horizon(p, n2, &q[nq]); else lt_horizon(n2, p, &q[nq]); nq++; }
                }
                if (nq >= 3) {
                    s32 x[8], y[8];
                    for (k = 0; k < nq; k++) lt_xy(q[k], &x[k], &y[k]);
                    band_poly(c, x, y, nq, lc[lv]);
                }
                continue;
            }
            if (m == 0 || m == 7) continue;
            for (e = 0, j = 0; j < 3 && e < 2; j++) {
                int b = (j + 1) % 3, lo, hi;
                if ((m >> j & 1) == (m >> b & 1)) continue;
                lo = a[j] < a[b] ? j : b; hi = lo == j ? b : j;
                lt_mix(&d[lo], &d[hi], divsh(thr - v[lo], v[hi] - v[lo], 16), 16, &pt[e]);
                skey[2 * ns + e] = a[lo] * (2 * lt_nn) + a[hi];
                e++;
            }
            if (e < 2 || (pt[0].u > 0 && pt[1].u > 0)) continue;
            for (k = 0; k < 2; k++) if (pt[k].u > 0) {       /* the piece above the horizon cut off: that end ends its line */
                lt_horizon(&pt[1 - k], &pt[k], &pt[k]);
                skey[2 * ns + k] = -1 - (2 * ns + k);
            }
            lt_xy(pt[0], &sx[2 * ns], &sy[2 * ns]); lt_xy(pt[1], &sx[2 * ns + 1], &sy[2 * ns + 1]);
            ns++;
        }
        if (!fill && ns) lat_walk(c, ns, sx, sy, skey, ends, done, lc[lv]);
    }
out:
    free(lt_v); lt_v = 0; free(sx); free(sy); free(skey); free(ends); free(done);
}
#endif

/* contour level k (0..3) in its method's units, Q16.16: sigma (Kamb, modified Kamb: 2 4 6 8), per cent (1 2 4 8), or
   multiples of a uniform density (kernel: 1 2 4 8) -- or the levels typed */
s32 net_level(int method, int k)
{
#ifndef FIELD_EDITION
    if (cnt_custom && method != 3) return cnt_lv[k];
#endif
    if (method == 2 || method == 5 || method == 6) return FIX(1L << k);
    return FIX(2 * k + 2);
}
/* contour level k (0..3) for a method, in counts Q16 (the grid's own units): Kamb (L+3) sd, sd = 3n / (n + 9); 1%
   L n / 100; modified Kamb (L+3) sd, sd = 3n / (2 (n + 9)) (Vollmer's f = 2 (1 + n/9): the variance of the sum of
   exp(f(|cos|-1)) over uniform data is n (f/2 - 1) / f^2 -- n/9 over f^2 -- and its mean 3 sd, as Kamb's); kernel
   density L n / kappa (kappa S / n multiples of uniform) */
s32 net_threshold(int method, int k)
{
    s32 lv;
#ifndef FIELD_EDITION
    if (method == 3) return k < 3 ? divsh((s32)(25 * (k + 1) * fault_nd), 100, 16) : (s32)((fault_nd << 16) - 32768);   /* 25 50 75 100 % */
#endif
    lv = net_level(method, k);
    if (method == 1) return mulsh(lv + FIX(3), divsh((s32)(3 * n), (s32)(n + 9), 16), 16);
#ifndef FIELD_EDITION
    if (method == 4) return mulsh(lv + FIX(3), divsh((s32)(3 * n), (s32)(2 * (n + 9)), 16), 16) >> cnt_shift;
    if (method == 5) return mulsh(lv, divsh((s32)n, cnt_kappa >> 8 > 0 ? cnt_kappa >> 8 : 1, 24 - cnt_shift), 16);   /* (shifted as the counts: data.c) */
#endif
    if (!(lv & 0xFFFFL)) return divsh((s32)((lv >> 16) * n), 100, 16);   /* (a whole per cent: as it always was) */
    return mulsh(lv, divsh((s32)n, 100, 16), 16);
}

/* the active dataset on the net, as asked: contours (by method: the counts must be current), great circles in gcol,
   poles in pcol and lines in lcol, the eigenvectors. In this order -- the DOS pictures depend on it */
void net_data(canvas *c, int method, int gc, int gcol, int points, int pcol, int lcol, int stats)
{
    int i, x, y, k, u = c->u;
    dvec pts[MAXGC];
    static const char *nm[3] = { "1", "2", "3" };
#ifndef FIELD_EDITION
    if (n && method && cnt_fill && c->poly) pcol = lcol = C_INK;   /* (over filled bands the data in black: a red pole on the red band would vanish) */
#endif
    if (n && method) {
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        if (c->clip) c->clip(c, c->cx, c->cy, c->r);     /* the rim's nodes reach a little past it (no clip: cut as geometry) */
#ifndef FIELD_EDITION
        if (cnt_grid && st_turned) { if (cnt_fill && c->poly) lat_turned(c, method, 1); lat_turned(c, method, 0); }   /* (the view
                                                    turned: the world's counts, the whole sphere's lattice -- above) */
        else if (cnt_grid) { if (cnt_fill && c->poly) lat_draw(c, method, 1); lat_draw(c, method, 0); } else {
        if (cnt_fill && c->poly) for (k = 0; k < 4; k++) band(c, counts, net_threshold(method, k), lc[k], CNT_FRAC(method));
#endif
        for (k = 0; k < 4; k++) level(c, counts, net_threshold(method, k), lc[k], CNT_FRAC(method));
#ifndef FIELD_EDITION
        }
#endif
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
int show_faults = 1;                     /* with no layers (STAR30): what net_faults shows */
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
/* what net_figure draws: 0 as the settings say (STAR30: a shown chart or the Mohr diagram in the net's place),
   1 the net only (STAR93's Net tab), 2 the chart fig_res, 3 the Mohr diagram (STAR93's chart tabs) */
int fig_kind = 0, fig_res = -1;
#ifndef FIELD_EDITION
static int fig_chart(void) { return fig_kind == 0 ? res_chart() : fig_kind == 2 && fig_res >= 0 && fig_res < nres && results[fig_res].pay ? fig_res : -1; }
static int fig_mohr(void) { return fig_kind == 0 ? show_mohr : fig_kind == 3; }
#endif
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
#define MOHR_ON (fig_mohr() || fig_chart() >= 0)   /* (the net's place taken: the Mohr diagram, a rose, a histogram) */
#endif

#ifndef FIELD_EDITION
/* ---- the kinematic analysis drawn (KIN.H), as Hoek & Bray draw it: the critical zone hatched one way, the
   secondary the other (so a grey print still tells them apart, and a pen plotter can draw it), beneath the data;
   then the slope face, the friction cone, the daylight envelope or slip limit plane, the lateral limits, and what
   fell in a zone marked. Each in its own colour role -- each its own layer in a DXF ---- */
static void kin_hatch(canvas *c, const kin_result *K, int mode, int pass)   /* pass 1: zone 1, "/" lines; pass 2: zone 2, "\" */
{
    int u = c->u, sp = 5 * u, ry = c->ry ? c->ry : c->r, k, x, y, x0 = 0, y0 = 0, on, z;
    dvec d;
    for (k = -(c->r + ry); k <= c->r + ry; k += sp) {
        on = 0;
        for (x = c->cx - c->r; x <= c->cx + c->r + u; x += u) {
            y = pass == 1 ? c->cy + k - (x - c->cx) : c->cy + k + (x - c->cx);
            z = x <= c->cx + c->r && net_dir(c, x, y, &d) ? kin_zone(K, mode, &d) : 0;
            if (z == pass) { if (!on) { x0 = x; y0 = y; on = 1; } }
            else if (on) { c->line(c, x0, y0, x - u, pass == 1 ? y + u : y - u, pass == 1 ? C_KCRIT : C_KSEC); on = 0; }
        }
    }
}
static void kin_plane(canvas *c, s32 dd, s32 dip, int col, int dash)   /* a plane's great circle */
{
    dvec p, pts[MAXGC];
    st_pole(dd, dip, &p);
    st_gcircle(&p, pts, MAXGC);
    path(c, pts, MAXGC, col, dash);
}
static void kin_cone(canvas *c, s32 half, int col)        /* a small circle about the vertical */
{
    dvec v, pts[73];
    v.e = v.n = 0; v.u = -(1L << 30);
    st_scircle(&v, half, pts, 73);
    path(c, pts, 73, col, 0);
}
static void kin_radial(canvas *c, s32 trend)               /* a lateral limit: centre to rim (the rim point placed
                                                                    directly: a horizontal line projected can land on its
                                                                    antipode, a rounding either side of the horizon) */
{
    s32 cs, sn;
    int x, y;
    cordic_rot(trend, &cs, &sn);
    net_at(c, sn, cs, &x, &y);
    c->dline(c, c->cx, c->cy, x, y, C_KLAT, 4 * c->u, 3 * c->u);
}
static void kin_draw_zones(canvas *c)                   /* every slope shown (RESULT.H) */
{
    int i;
    for (i = res_shown(RK_KIN, 0); i >= 0; i = res_shown(RK_KIN, i + 1)) {
        const kin_result *K = (const kin_result *)results[i].pay;
        if (!results[i].mode) continue;
        if (c->clip) c->clip(c, c->cx, c->cy, c->r);
        kin_hatch(c, K, results[i].mode, 1);
        if (results[i].mode == KM_WEDGE) kin_hatch(c, K, KM_WEDGE, 2);
        if (c->clip) c->clip(c, 0, 0, 0);
    }
}
/* the readings' error drawn (UNC.H): each reading's own cloud (a few of its perturbed copies, dim), the draws' means
   (and a girdle's S3 axes) as a cloud of dots about the measured one */
static void unc_one(canvas *c, const unc_result *R, int clouds, int ds)
{
    int u = c->u, x, y, i, k, keep = active, other = nlayers && ds >= 0 && ds < ndocs && ds != active, caz, cdip;
    if (!clouds) return;
    if (other) doc_select(ds);
    if (clouds == 2) {
        dvec pts[12];
        long r;
        unc_columns(&caz, &cdip);
        for (r = 0; r < nrows; r++) {
            if (!data_valid(&rows[r]) || rows[r].kind != akind) continue;
            unc_scatter(&rows[r], &R->s, caz, cdip, r, pts, 12);
            for (k = 0; k < 12; k++) { st_lower(&pts[k]); net_dot(c, &pts[k], &x, &y); c->fill(c, x, y, x + u - 1, y + u - 1, C_DIM); }
        }
    }
    for (i = 0; i < R->draws; i++) {
        net_dot(c, &R->mean[i], &x, &y); c->fill(c, x - u, y - u, x + u - 1, y + u - 1, C_AXIS);
        if (R->girdle) { net_dot(c, &R->e3[i], &x, &y); c->fill(c, x - u, y - u, x + u - 1, y + u - 1, C_LINE); }
    }
    if (other) doc_select(keep);
}
static void unc_draw(canvas *c)                          /* every uncertainty shown */
{
    int i;
    for (i = res_shown(RK_UNC, 0); i >= 0; i = res_shown(RK_UNC, i + 1)) unc_one(c, (const unc_result *)results[i].pay, results[i].mode, results[i].ds);
}
static void kin_marks_one(canvas *c, const kin_result *K, int mode, int ds)
{
    const kin_spec *k = &K->s;
    int u = c->u, x, y, i;
    if (!mode) return;
    kin_plane(c, k->dd, k->dip, C_KFACE, 0);                     /* the slope face */
    if (mode == KM_PLANAR) {
        dvec pts[61], n;
        s32 ca, sa, rel, a;
        kin_cone(c, k->phi, C_KFRIC);                            /* the poles' friction cone: phi about the vertical */
        for (i = 0; i <= 60; i++) {                              /* the daylight envelope: the poles of the planes that */
            rel = (s32)(((long)(i - 30) * 3L) << 16);            /* dip as steeply as the face does their way */
            cordic_rot(rel, &ca, &sa);
            {   s32 cf, sf;
                cordic_rot(k->dip, &cf, &sf);
                a = cordic_atan2(mulsh(sf, ca, 30), cf); }
            st_pole(deg_norm(k->dd + rel), a, &n);
            pts[i] = n;
        }
        path(c, pts, 61, C_KDAY, 0);
        if (!k->nolim) { kin_radial(c, deg_norm(k->dd + (180L << 16) - k->lat)); kin_radial(c, deg_norm(k->dd + (180L << 16) + k->lat)); }
    } else if (mode == KM_WEDGE) {
        kin_cone(c, (90L << 16) - k->phi, C_KFRIC);              /* the lines' friction cone: plunging phi */
        kin_plane(c, k->dd, k->phi, C_KDAY, 1);                  /* the plane dipping phi toward the face: the secondary zone's edge */
        for (i = 0; i < K->nx; i++) {
            net_dot(c, &K->x[i], &x, &y);
            c->line(c, x - 2 * u, y - 2 * u, x + 2 * u, y + 2 * u, K->xz[i] == 1 ? C_KCRIT : C_KSEC);
            c->line(c, x - 2 * u, y + 2 * u, x + 2 * u, y - 2 * u, K->xz[i] == 1 ? C_KCRIT : C_KSEC);
        }
    } else {
        if (K->topple_ok) kin_plane(c, k->dd, k->dip - k->phi, C_KDAY, 0);   /* the slip limit plane */
        kin_radial(c, deg_norm(k->dd - k->tlat)); kin_radial(c, deg_norm(k->dd + k->tlat));   /* (toppling's own limits) */
    }
    if (mode != KM_WEDGE) {                                      /* the planes whose poles fell in the zone: ringed --
                                                                    the analysed dataset's, whichever layer is active */
        long r;
        int keep = active, other = nlayers && ds >= 0 && ds < ndocs && ds != active;
        if (other) doc_select(ds);
        for (r = 0; r < nrows; r++) {
            if (rows[r].kind != 0 || !data_valid(&rows[r]) || !kin_zone(K, mode, &rows[r].d)) continue;
            net_dot(c, &rows[r].d, &x, &y);
            c->circle(c, x, y, 4 * u, C_KCRIT);
        }
        if (other) doc_select(keep);
    }
}
static void kin_draw_marks(canvas *c)                   /* every slope shown */
{
    int i;
    for (i = res_shown(RK_KIN, 0); i >= 0; i = res_shown(RK_KIN, i + 1)) kin_marks_one(c, (const kin_result *)results[i].pay, results[i].mode, results[i].ds);
}
#endif

#ifndef FIELD_EDITION
/* ---- a rose diagram or a histogram in the net's place (ROSE.H): the rose on the net's circle, its rings at a quarter,
   a half, three quarters and all of the largest petal (by area, rings at the square roots: what a ring means is still
   its count); each petal outlined and filled with lines from the centre (a pen plotter fills it the same way); the
   smoothed rose a curve over them; the mean direction from the centre, as long as its resultant. The histogram: bars
   in the same square, the axis below in degrees ---- */
void net_spans(const int *xy, int k, int step, void (*span)(void *ctx, int y, int xa, int xb), void *ctx)
{
    int i, y, y0, y1;
    if (k < 3) return;
    y0 = y1 = xy[1];
    for (i = 1; i < k; i++) { if (xy[2 * i + 1] < y0) y0 = xy[2 * i + 1]; if (xy[2 * i + 1] > y1) y1 = xy[2 * i + 1]; }
    for (y = y0; y <= y1; y += step) {
        int xa = 32767, xb = -32768, have = 0;
        for (i = 0; i < k; i++) {                        /* each edge the row crosses (convex: the outermost two) */
            int ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * ((i + 1) % k)], by = xy[2 * ((i + 1) % k) + 1], x;
            if (ay == by) { if (ay == y) { if (ax < xa) xa = ax; if (bx < xa) xa = bx; if (ax > xb) xb = ax; if (bx > xb) xb = bx; have = 1; } continue; }
            if ((y < ay && y < by) || (y > ay && y > by)) continue;
            x = ax + (int)((long)(y - ay) * (bx - ax) / (by - ay));
            if (x < xa) xa = x;
            if (x > xb) xb = x;
            have = 1;
        }
        if (have && xa <= xb) span(ctx, y, xa, xb);
    }
}
/* a convex polygon hatched: lines at 45 degrees (x + y constant), sp apart, each cut to the polygon */
static void hatch_poly(canvas *c, const int *xy, int k, int sp, int col)
{
    int i, lo = 32767, hi = -32768, s;
    for (i = 0; i < k; i++) { int u = xy[2 * i] + xy[2 * i + 1]; if (u < lo) lo = u; if (u > hi) hi = u; }
    for (s = lo - (lo % sp + sp) % sp + sp; s <= hi; s += sp) {   /* (on a fixed grid: neighbours' hatching lines up) */
        long vmin = 2147483647L, vmax = -2147483647L;
        for (i = 0; i < k; i++) {
            int ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * ((i + 1) % k)], by = xy[2 * ((i + 1) % k) + 1];
            long ua = ax + ay, ub = bx + by, v;
            if ((s < ua && s < ub) || (s > ua && s > ub)) continue;
            if (ua == ub) { long va = ax - ay, vb = bx - by; if (va < vmin) vmin = va; if (va > vmax) vmax = va; if (vb < vmin) vmin = vb; if (vb > vmax) vmax = vb; continue; }
            v = (ax - ay) + ((long)(s - ua) * ((bx - by) - (ax - ay))) / (ub - ua);
            if (v < vmin) vmin = v;
            if (v > vmax) vmax = v;
        }
        if (vmin <= vmax) c->line(c, (int)((s + vmin) / 2), (int)((s - vmin) / 2), (int)((s + vmax) / 2), (int)((s - vmax) / 2), col);
    }
}
static s32 rose_len(const rose_result *R, s32 v, s32 top)   /* a count -> a fraction of the radius (Q2.30) */
{
    s32 f;
    if (top <= 0 || v <= 0) return 0;
    f = divsh(v, top, 30);
    return R->s.area ? frac_sqrt(f) : f;
}
static void rose_xy(const canvas *c, s32 az, s32 len, int *x, int *y)   /* azimuth (Q16 deg), a fraction of r */
{
    s32 cs, sn;
    cordic_rot(az, &cs, &sn);
    net_at(c, mulsh(sn, len, 30), mulsh(cs, len, 30), x, y);
}
static void rose_draw(canvas *c, const rose_result *R)
{
    int u = c->u, k, x0, y0, x1, y1, i;
    char t[48];
    for (k = 1; k <= 4; k++) {                           /* the rings, and the circle itself */
        s32 len = R->s.area ? frac_sqrt((s32)(k * (1L << 28))) : (s32)(k * (1L << 28));
        int rr = (int)mulsh(len, c->r, 30);
        c->circle(c, c->cx, c->cy, rr, k == 4 ? C_INK : C_GRID);
    }
    for (k = 0; k < 360; k += 30) {                      /* the spokes every 30, the labels every 90 */
        rose_xy(c, FIX(k), FRAC_ONE, &x1, &y1);
        c->line(c, c->cx, c->cy, x1, y1, C_GRID);
    }
    c->text(c, c->cx - 4 * u, c->cy - c->r - c->lh - 2 * u, "N", C_INK, 0);
    c->text(c, c->cx + c->r + 4 * u, c->cy - c->lh / 2, "90", C_DIM, 0);
    c->text(c, c->cx - 12 * u, c->cy + c->r + 2 * u, "180", C_DIM, 0);
    c->text(c, c->cx - c->r - 22 * u, c->cy - c->lh / 2, "270", C_DIM, 0);
    for (k = 0; k < R->nb; k++) {                        /* the petals */
        s32 a0 = R->s.offset + (s32)k * R->s.width, len = rose_len(R, R->bin[k], R->top), st;
        int steps;
        if (!len) continue;
        if (R->s.fill == RF_OUTLINE) ;                   /* (blank: the outline below is all) */
        else if (R->s.fill == RF_HATCHED || (c->poly && R->s.width <= FIX(90))) {   /* the centre and the arc, a convex polygon */
            int xy[2 * 14];
            xy[0] = c->cx; xy[1] = c->cy;
            for (i = 0; i <= 12; i++) rose_xy(c, a0 + (R->s.width * i) / 12, len, &xy[2 + 2 * i], &xy[3 + 2 * i]);
            if (R->s.fill == RF_HATCHED) hatch_poly(c, xy, 14, 4 * u, C_INK); else c->poly(c, xy, 14, C_POLE);
        } else {                                         /* (a canvas without polygons: lines from the centre, close) */
            steps = (int)(mulsh(len, c->r, 30) * (R->s.width >> 16) / 30 / u) + 2;
            if (steps > 400) steps = 400;
            st = R->s.width / steps;
            for (i = 0; i <= steps; i++) {
                rose_xy(c, a0 + i * st, len, &x1, &y1);
                c->line(c, c->cx, c->cy, x1, y1, C_POLE);
            }
        }
        rose_xy(c, a0, len, &x0, &y0);
        for (i = 1; i <= 12; i++) {                      /* the outline: the arc */
            rose_xy(c, a0 + (R->s.width * i) / 12, len, &x1, &y1);
            c->line(c, x0, y0, x1, y1, C_INK);
            x0 = x1; y0 = y1;
        }
        rose_xy(c, a0, len, &x1, &y1); c->line(c, c->cx, c->cy, x1, y1, C_INK);
        rose_xy(c, a0 + R->s.width, len, &x1, &y1); c->line(c, c->cx, c->cy, x1, y1, C_INK);
    }
    if (R->s.kernel > 0 && R->stop > 0) {                /* the smoothed rose */
        rose_xy(c, 0, rose_len(R, R->smooth[0], R->stop), &x0, &y0);
        for (k = 1; k <= 360; k++) {
            rose_xy(c, FIX(k % 360), rose_len(R, R->smooth[k % 360], R->stop), &x1, &y1);
            c->line(c, x0, y0, x1, y1, C_LINE);
            x0 = x1; y0 = y1;
        }
    }
    {   int sides;                                       /* the mean: from the centre, its resultant's length (an axis: both ways) */
        for (sides = 0; sides < (R->s.bidir ? 2 : 1); sides++) {
            rose_xy(c, R->mean + (sides ? FIX(180) : 0), R->rbar, &x1, &y1);
            c->line(c, c->cx, c->cy, x1, y1, C_AXIS);
            c->circle(c, x1, y1, 3 * u, C_AXIS);
        }
    }
    sprintf(t, "Rose: %s", R->s.what == RS_STRIKE ? "strike" : R->s.what == RS_DIPDIR ? "dip direction" : "trend");
    c->text(c, c->cx - c->r, c->cy - c->r - c->lh, t, C_INK, 0);
}
static void hist_draw(canvas *c, const rose_result *R)
{
    int u = c->u, k, x0 = c->cx - c->r, x1 = c->cx + c->r, yb = c->cy + c->r * 3 / 4, yt = c->cy - c->r * 3 / 4, span = (int)(R->nb * (R->s.width >> 16));
    char t[48];
    c->line(c, x0, yb, x1, yb, C_INK);
    c->line(c, x0, yb, x0, yt, C_INK);
    for (k = 0; k < R->nb; k++) {
        int xa = x0 + (int)((long)(x1 - x0) * k / R->nb), xz = x0 + (int)((long)(x1 - x0) * (k + 1) / R->nb), h;
        if (R->top <= 0 || R->bin[k] <= 0) continue;
        h = (int)mulsh(divsh(R->bin[k], R->top, 30), yb - yt, 30);
        if (R->s.fill == RF_SOLID) c->fill(c, xa + u, yb - h, xz - u, yb, C_POLE);
        else if (R->s.fill == RF_HATCHED) {
            int xy[8];
            xy[0] = xa + u; xy[1] = yb - h; xy[2] = xz - u; xy[3] = yb - h; xy[4] = xz - u; xy[5] = yb; xy[6] = xa + u; xy[7] = yb;
            hatch_poly(c, xy, 4, 4 * u, C_INK);
        }
        c->rect(c, xa + u, yb - h, xz - u, yb, C_INK);
    }
    {   int step = span > 90 ? 30 : 10;                  /* the axis in degrees: wider steps when the labels would touch */
        while (step < span && (long)(x1 - x0) * step / span < 3 * c->cw + 4 * u) step = step == 10 ? 30 : step == 30 ? 90 : span;
    for (k = 0; k <= span; k += step) {
        int x = x0 + (int)((long)(x1 - x0) * k / span);
        c->line(c, x, yb, x, yb + 4 * u, C_INK);
        sprintf(t, "%d", k); c->text(c, x - 6 * u, yb + 6 * u, t, C_DIM, 0);
    } }
    sprintf(t, "%ld", (long)((R->top + 32768L) >> 16)); c->text(c, x0 - 30 * u, yt - c->lh / 2, t, C_DIM, 0);
    c->line(c, x0 - 4 * u, yt, x0, yt, C_INK);
    sprintf(t, "Histogram: %s", R->s.what == HS_DIP ? "dip" : R->s.what == HS_PLUNGE ? "plunge" : "rake");
    c->text(c, x0, yt - 2 * c->lh, t, C_INK, 0);
    c->text(c, c->cx - 30 * u, yb + 6 * u + c->lh, "degrees", C_DIM, 0);
}
#endif

/* the net: the graticule, then the document's layers -- or, with none (the DOS edition), the one dataset as the
   settings say */
void net_draw(canvas *c)
{
    if (!nlayers && n && contour && cdirty && !net_quick) data_count(contour, proj, 0, 0);
#ifndef FIELD_EDITION
    if (fig_mohr()) { mohr_draw(c); return; }            /* (the Mohr diagram in the net's place) */
    {   int ch = fig_chart();                            /* (a rose, a histogram) */
        if (ch >= 0) { if (results[ch].kind == RK_ROSE) rose_draw(c, (const rose_result *)results[ch].pay); else hist_draw(c, (const rose_result *)results[ch].pay); return; } }
#endif
    graticule(c);
#ifndef FIELD_EDITION
    if (show_tend && fault_have) {                       /* the stress's tendency over every plane, beneath the data */
        static long tgrid[G * G];
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        int k;
        fault_tendency_grid(show_tend, proj, tgrid);
        if (c->clip) c->clip(c, c->cx, c->cy, c->r);
        for (k = 0; k < 4; k++) level(c, tgrid, (s32)((200L * (k + 1)) << 16), lc[k], 0);   /* 0.2 0.4 0.6 0.8 */
        if (c->clip) c->clip(c, 0, 0, 0);
    }
    if (!st_turned) kin_draw_zones(c);                   /* the kinematic analysis' zones, beneath the data (drawn about the
                                                            vertical, the net's centre: not on a turned view) */
#endif
    if (nlayers) doc_draw_layers(c);
    else net_data(c, HAVE_COUNTS && !net_quick ? contour : 0, show_gc > 0, C_GC, show_data, C_POLE, C_LINE, show_stats);
#ifndef FIELD_EDITION
    if (!nlayers) net_faults(c, show_faults, C_INK);
    kin_draw_marks(c);
    unc_draw(c);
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
    text_copy(o->label, label ? label : "", sizeof o->label);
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

/* ---- a measurement on the net (STAR93's Measure tool): from A to B, drawn over the net, not part of it ---- */
measurement meas;

static void arc(canvas *c, const dvec *a, const dvec *b, int col, int dash)   /* the shorter arc of the great circle a -> b */
{
    dvec ax, pts[46];
    s32 ang = geo_angle(a, b, 0);
    int i;
    if (ang < FIX(1) / 8 || ang > FIX(180) - FIX(1) / 8) return;   /* (the same direction, or opposite: no one circle) */
    st_cross(a, b, &ax); st_unit(&ax);
    for (i = 0; i <= 45; i++) geo_rotate(a, &ax, (s32)((long)ang / 45 * i), &pts[i]);   /* (right-handed about a x b: toward b) */
    pts[45] = *b;
    path(c, pts, 46, col, dash);
}
static void mark(canvas *c, const dvec *d, int col, int big)
{
    int x, y, u = c->u;
    dvec w = *d;
    st_lower(&w);
    net_dot(c, &w, &x, &y);
    if (big) c->circle(c, x, y, 4 * u, col);
    else { c->line(c, x - 3 * u, y, x + 3 * u, y, col); c->line(c, x, y - 3 * u, x, y + 3 * u, col); }
}
int meas_circle(dvec *axis, s32 *half)
{
    s32 ang = geo_angle(&meas.a, &meas.b, 0);
    if (meas.mode == MS_ABOUT) { *axis = meas.a; *half = ang; return 1; }
    if (meas.mode != MS_DIAM) return 0;
    axis->e = (meas.a.e >> 1) + (meas.b.e >> 1); axis->n = (meas.a.n >> 1) + (meas.b.n >> 1); axis->u = (meas.a.u >> 1) + (meas.b.u >> 1);
    if (ang > FIX(180) - FIX(1) / 8) return 0;           /* (opposite: the midpoint is nowhere) */
    st_unit(axis); st_lower(axis);
    *half = ang / 2;
    return 1;
}
int meas_pole(dvec *p)
{
    s32 ang = geo_angle(&meas.a, &meas.b, 0);
    if (ang < FIX(1) / 8 || ang > FIX(180) - FIX(1) / 8) return 0;
    st_cross(&meas.a, &meas.b, p); st_unit(p);
    return 1;
}
void meas_draw(canvas *c)
{
    dvec p, ax, pts[73];
    s32 half;
    int x, y;
    char t[16];
    if (!meas.on) return;
    if (c->clip) c->clip(c, c->cx, c->cy, c->r);
    if (meas.mode == MS_GC) {
        if (meas_pole(&p)) {                             /* the whole circle dotted, A and B to its pole dotted (OpenStereo 2's) */
            st_gcircle(&p, pts, MAXGC); path(c, pts, MAXGC, C_HI, 1);
            st_lower(&p);
            arc(c, &meas.a, &p, C_HI, 1); arc(c, &meas.b, &p, C_HI, 1);
            mark(c, &p, C_HI, 0);
        }
        arc(c, &meas.a, &meas.b, C_HI, 0);
    } else if (meas_circle(&ax, &half)) {
        dvec anti = ax;
        st_scircle(&ax, half, pts, 73); path(c, pts, 73, C_HI, 0);
        anti.e = -anti.e; anti.n = -anti.n; anti.u = -anti.u;   /* (what crosses the rim comes back on the far side) */
        st_scircle(&anti, half, pts, 73); path(c, pts, 73, C_HI, 0);
        mark(c, &ax, C_HI, 0);
    }
    mark(c, &meas.a, C_HI, 1); mark(c, &meas.b, C_HI, 1);
    if (c->clip) c->clip(c, 0, 0, 0);
    fdec(t, geo_angle(&meas.a, &meas.b, 0), 16, 1);
    {   dvec w = meas.b; st_lower(&w); net_dot(c, &w, &x, &y); }
    c->text(c, x + 7 * c->u, y - 7 * c->u - c->lh / 2, t, C_HI, 0);
}
void meas_describe(char *s)
{
    char a[16], b[16], v[16], w[16], g[16];
    dvec p, ax;
    s32 half, ang = geo_angle(&meas.a, &meas.b, 0);
    if (!meas.on) { s[0] = 0; return; }
    fatt(a, &meas.a, 0); fatt(b, &meas.b, 0); fval(v, ang);
    if (meas.mode == MS_GC) {
        sprintf(s, "%s to %s: %s degrees", a, b, v);
        if (meas_pole(&p)) { st_lower(&p); fatt(w, &p, 1); fatt(g, &p, 0); sprintf(s + strlen(s), "   the plane through them %s, its pole %s", w, g); }
    } else if (meas_circle(&ax, &half)) {
        fatt(w, &ax, 0); fval(g, half);
        sprintf(s, "the small circle %s: axis %s, half-angle %s", meas.mode == MS_DIAM ? "on A-B as its diameter" : "about A through B", w, g);
    } else sprintf(s, "%s to %s: opposite, no circle", a, b);
}
#endif

/* ---- the panel and the figure (both editions' Windows / export side; the DOS screen keeps its own panel) ---- */
static const char *shape_name(void) { return E.shape == ST_GIRDLE ? "girdle" : E.shape == ST_CLUSTER ? "cluster" : "uniform"; }

/* ---- the panel flowed in columns: a portrait figure puts it under the net, its blocks (the file, the statistics,
   the contour key, a chart's numbers, each slope ...) side by side as the width allows. A dry run on a canvas that
   draws nothing measures each block; then they are placed, columns balanced. A landscape figure: one column, as ever
   (blk adds the gap it always did -- the pictures unchanged to the byte) ---- */
#ifdef FIELD_EDITION
#define blk(c, x, y, gap) (*(y) += (gap))
static int pf_end;
#else
#define PF_MAX 24
static int pf_mode = 0;                  /* 0 one column, 1 measuring, 2 placing */
static int pf_n, pf_s[PF_MAX], pf_e[PF_MAX], pf_k, pf_end;
static int pf_bx[PF_MAX], pf_by[PF_MAX];
static int pf_maxw;                      /* measuring: the widest line's right end (from the panel's left) */
static void blk(canvas *c, int *x, int *y, int gap)
{
    (void)c;
    if (pf_mode == 0) { *y += gap; return; }
    if (pf_mode == 1) {                                  /* the block before ends here; this one starts after the gap */
        if (pf_n > 0 && pf_n <= PF_MAX) pf_e[pf_n - 1] = *y;
        *y += gap;
        if (pf_n < PF_MAX) pf_s[pf_n] = *y;
        pf_n++;
        return;
    }
    pf_k++;                                              /* placing: this block where the plan puts it */
    if (pf_k < pf_n && pf_k < PF_MAX) { *x = pf_bx[pf_k]; *y = pf_by[pf_k]; }
}
static void no_line(canvas *c, int x0, int y0, int x1, int y1, int col) { (void)c; (void)x0; (void)y0; (void)x1; (void)y1; (void)col; }
static void no_dline(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off) { (void)c; (void)x0; (void)y0; (void)x1; (void)y1; (void)col; (void)on; (void)off; }
static void no_circle(canvas *c, int x, int y, int r, int col) { (void)c; (void)x; (void)y; (void)r; (void)col; }
static void no_text(canvas *c, int x, int y, const char *s, int col, int tall)   /* (measuring: how far it reaches) */
{
    int w = c->twidth ? c->twidth(c, s) : c->cw * (int)strlen(s);
    (void)y; (void)col; (void)tall;
    if (x + w > pf_maxw) pf_maxw = x + w;
}
/* the blocks measured: pf_n of them, their heights; the panel's widest line is not measured -- a column is pw wide */
static void pf_measure(canvas *c, const char *name, const char *hint)
{
    canvas d = *c;
    d.line = no_line; d.dline = no_dline; d.circle = no_circle; d.fill = no_line; d.rect = no_line; d.text = no_text; d.poly = 0; d.clip = 0; d.lineq = 0;
    pf_mode = 1; pf_n = 1; pf_s[0] = 0; pf_maxw = 0;
    net_panel(&d, 0, 0, name, hint);
    if (pf_n <= PF_MAX) pf_e[pf_n - 1] = pf_end;
    if (pf_n > PF_MAX) pf_n = PF_MAX;
    pf_mode = 0;
}
/* the blocks placed in ncol columns from (x, y), columns colw apart, balanced, gap between blocks in a column: the
   height they take */
/* the blocks, in order, into columns: the columns a height T needs (a block starts a new column when it would pass T) */
static int pf_cols(int T, int gap)
{
    int k, cols = 1, used = 0;
    for (k = 0; k < pf_n; k++) {
        int h = pf_e[k] - pf_s[k];
        if (used && used + gap + h > T) { cols++; used = h; }
        else used += (used ? gap : 0) + h;
    }
    return cols;
}
static int pf_place(int x, int y, int ncol, int colw, int gap)
{
    int k, col = 0, cy = y, lo = 0, hi = 0, most = 0;
    for (k = 0; k < pf_n; k++) { int h = pf_e[k] - pf_s[k]; hi += h + gap; if (h > lo) lo = h; }
    while (lo < hi) {                                    /* the least height that takes them in ncol columns (in order) */
        int mid = (lo + hi) / 2;
        if (pf_cols(mid, gap) <= ncol) hi = mid; else lo = mid + 1;
    }
    for (k = 0; k < pf_n; k++) {
        int h = pf_e[k] - pf_s[k];
        if (cy > y && cy - y + h > lo && col + 1 < ncol) { col++; cy = y; }
        pf_bx[k] = x + col * colw; pf_by[k] = cy;
        cy += h + gap;
        if (cy - gap - y > most) most = cy - gap - y;
    }
    return most;
}
#endif

#ifndef FIELD_EDITION
static int pf_bottom = 0;                                /* the side panel's foot (net_figure's): the layers' blocks stop
                                                            before it, and say how many didn't fit. 0: no limit */
/* the analysed set's statistics, as the panel gives them: S1..S3, K, (the beta axis), the mean */
static void stat_lines(canvas *c, int x, int *py)
{
    int lh = c->lh, k, y = *py;
    char s[120], t1[16], t2[16];
    static const char *nm[3] = { "S1", "S2", "S3" };
    analyse();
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
    *py = y;
}
/* two layers or more: a block each -- its colour, its name, its counts and statistics -- for each shown layer that
   has its statistics in the text, the top one first; what doesn't fit, counted. Then the projection, below */
static void turned_line(canvas *c, int x, int *y)      /* the view turned: where its centre looks, in the world */
{
    dvec d;
    char s[40], t[16];
    if (!st_turned) return;
    d.e = 0; d.n = 0; d.u = -FRAC_ONE;
    st_from_view(&d, &d); st_lower(&d);
    fatt(t, &d, 0);
    sprintf(s, "turned: the centre %s", t);
    c->text(c, x, *y, s, C_HI, 0); *y += c->lh;
}
static void layer_blocks(canvas *c, int *px, int *py)
{
    int lh = c->lh, u = c->u, x = *px, y = *py, i, keep = active, first = 1, left = 0;
    char s[120];
    for (i = nlayers - 1; i >= 0; i--) {
        const layer *L = &layers[i];
        int tall;
        if (!L->visible || !L->intext) continue;
        doc_select(L->ds);
        tall = 2 * lh + (n > 1 ? 5 * lh : 0);
        if (pf_bottom && !first && y + 8 * u + tall + lh > pf_bottom) { left++; continue; }   /* (one line kept for the count) */
        blk(c, &x, &y, first ? 0 : 8 * u);
        first = 0;
        c->fill(c, x, y + lh / 2 - 4 * u, x + 8 * u, y + lh / 2 + 4 * u, L->pcol);
        c->text(c, x + 13 * u, y, ds_name[L->ds], C_INK, 0);
        if (changed) c->text(c, x + 13 * u + (c->twidth ? c->twidth(c, ds_name[L->ds]) : c->cw * (int)strlen(ds_name[L->ds])), y, "*", C_POLE, 0);
        y += lh;
        sprintf(s, "%ld plane%s, %ld line%s%s", nplanes, nplanes == 1 ? "" : "s", nlines, nlines == 1 ? "" : "s", n > 1 && akind ? " (of the lines)" : "");
        c->text(c, x, y, s, C_DIM, 0); y += lh;
        if (n > 1) stat_lines(c, x, &y);
    }
    doc_select(keep);
    if (left) { sprintf(s, "%d more layer%s: no room", left, left == 1 ? "" : "s"); c->text(c, x, y + 4 * u, s, C_DIM, 0); y += lh + 4 * u; }
    blk(c, &x, &y, 8 * u);
    c->text(c, x, y, proj ? "equal-angle (Wulff)" : "equal-area (Schmidt)", C_DIM, 0); y += lh;
    c->text(c, x, y, "lower hemisphere", C_DIM, 0); y += lh;
    turned_line(c, x, &y);
    *px = x; *py = y;
}
#endif

void net_panel(canvas *c, int x, int y, const char *name, const char *hint)
{
    int lh = c->lh, u = c->u, k;
    char s[120], t1[16], t2[16];
    static const char *nm[3] = { "S1", "S2", "S3" };
#ifndef FIELD_EDITION
    if (nlayers >= 2 && fig_kind < 2) {                 /* (two layers or more, on the net: a block each, steady whichever is selected) */
        layer_blocks(c, &x, &y);
        goto rest;
    }
#endif
    c->text(c, x, y, name, C_INK, 0);
    if (changed) c->text(c, x + (c->twidth ? c->twidth(c, name) : c->cw * (int)strlen(name)), y, "*", C_POLE, 0);
    y += lh;
    sprintf(s, "%ld plane%s, %ld line%s", nplanes, nplanes == 1 ? "" : "s", nlines, nlines == 1 ? "" : "s");
    c->text(c, x, y, s, C_INK, 0); y += lh;
#ifndef FIELD_EDITION
    if (fig_kind >= 2) y += 8 * u; else                  /* (the projection: the net's -- not on a chart's own tab) */
#endif
    {
    c->text(c, x, y, proj ? "equal-angle (Wulff)" : "equal-area (Schmidt)", C_DIM, 0); y += lh;
    c->text(c, x, y, "lower hemisphere", C_DIM, 0); y += lh;
#ifndef FIELD_EDITION
    turned_line(c, x, &y);
#endif
    y += 8 * u;
    }
#ifdef FIELD_EDITION
    if (n > 1 && show_stats) {
#else
    if (n > 1 && show_stats && fig_kind < 2) {          /* (the poles' statistics: the net's -- not on a chart's own tab) */
#endif
        blk(c, &x, &y, 0);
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
#ifndef FIELD_EDITION
rest:
#endif
    if (contour && n && !MOHR_ON) {                   /* (the contours' and tendency's keys: of the net, not the Mohr diagram) */
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        blk(c, &x, &y, 8 * u);
#ifndef FIELD_EDITION
        if (contour == 5) { char kk[16]; fdec(kk, cnt_kappa, 16, 0); sprintf(s, "Kernel density, kappa %s", kk); }
        else strcpy(s, contour == 1 ? "Kamb, 3 sigma cone" : contour == 3 ? "Right dihedra" : contour == 4 ? "Modified Kamb (Vollmer)" : contour == 6 ? "Kalsbeek counting" : "1% counting");
#else
        strcpy(s, contour == 1 ? "Kamb, 3 sigma cone" : "1% counting");
#endif
        c->text(c, x, y, s, C_INK, 0); y += lh;
        for (k = 0; k < 4; k++) {
            c->fill(c, x, y + lh / 2 - 2 * u, x + 16 * u, y + lh / 2 + u, lc[k]);
#ifndef FIELD_EDITION
            {   char lv[16];
                fval(lv, net_level(contour, k));
                if (contour == 3) sprintf(s, "%d %% compression", 25 * k + 25);
                else sprintf(s, contour == 2 || contour == 6 ? "%s %%" : contour == 5 ? "%s x uniform" : "%s sigma", lv); }
#else
            if (contour == 1) sprintf(s, "%d sigma", 2 * k + 2); else sprintf(s, "%d %%", 1 << k);
#endif
            c->text(c, x + 22 * u, y, s, C_INK, 0); y += lh;
        }
    }
#ifndef FIELD_EDITION
    if (show_tend && fault_have && (show_tend == 2 || fault_mags) && !MOHR_ON) {   /* (the tendency's own block: it shares the colours) */
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        blk(c, &x, &y, 8 * u);
        c->text(c, x, y, show_tend == 1 ? "Slip tendency (of its most)" : "Dilation tendency", C_INK, 0); y += lh;
        for (k = 0; k < 4; k++) {
            c->fill(c, x, y + lh / 2 - 2 * u, x + 16 * u, y + lh / 2 + u, lc[k]);
            sprintf(s, "0.%d", 2 * k + 2);
            c->text(c, x + 22 * u, y, s, C_INK, 0); y += lh;
        }
    }
    if (fig_chart() >= 0 && !fig_mohr()) {               /* the chart in the net's place: what, its bins, its numbers */
        const rose_result *R = (const rose_result *)results[fig_chart()].pay;
        int roses = results[fig_chart()].kind == RK_ROSE;
        char a[16], b[16];
        blk(c, &x, &y, 8 * u);
        fdec(a, R->s.width, 16, 0);
        if (roses) {
            sprintf(s, "%s deg bins, %s%s", a, R->s.bidir ? "both ways" : "one way", R->s.area ? ", area" : "");
            c->text(c, x, y, s, C_INK, 0); y += lh;
            sprintf(s, "n %ld  largest %ld", R->n, (long)((R->top + 32768L) >> 16)); c->text(c, x, y, s, C_INK, 0); y += lh;
            fdec(a, R->mean, 16, 1); fdec(b, R->rbar, 30, 3);
            sprintf(s, "mean %s%s  R %s", a, R->s.bidir ? " (axis)" : "", b); c->text(c, x, y, s, C_AXIS, 0); y += lh;
            fdec(a, R->z, 16, 2);
            if (R->p < 66) sprintf(s, "Rayleigh Z %s  p < 0.001", a); else { fdec(b, R->p, 16, 3); sprintf(s, "Rayleigh Z %s  p %s", a, b); }
            c->text(c, x, y, s, C_INK, 0); y += lh;
            if (R->s.kernel > 0) { fdec(a, R->s.kernel, 16, 0); sprintf(s, "smoothed, h %s deg", a); c->text(c, x, y, s, C_LINE, 0); y += lh; }
        } else {
            sprintf(s, "%s deg bins  n %ld", a, R->n); c->text(c, x, y, s, C_INK, 0); y += lh;
            fdec(a, R->hmean, 16, 1); sprintf(s, "mean %s", a); c->text(c, x, y, s, C_INK, 0); y += lh;
        }
    }
    for (k = res_shown(RK_KIN, 0); k >= 0 && !MOHR_ON; k = res_shown(RK_KIN, k + 1)) {   /* each slope: the mode, the face, the counts */
        const kin_result *K = (const kin_result *)results[k].pay;
        int mode = results[k].mode;
        char a[16], b[16], p1[16];
        long num = mode == KM_PLANAR ? K->planar : mode == KM_TOPPLE ? K->topple : K->wedge1;
        long of = mode == KM_WEDGE ? K->pairs : K->planes;
        blk(c, &x, &y, 8 * u);
        c->text(c, x, y, mode == KM_PLANAR ? "Planar sliding" : mode == KM_WEDGE ? "Wedge sliding" : "Flexural toppling", C_INK, 0); y += lh;
        {   dvec fp; st_pole(K->s.dd, K->s.dip, &fp); fatt(a, &fp, 1); }
        fdec(b, K->s.phi, 16, 0);
        sprintf(s, "face %s  phi %s", a, b); c->text(c, x, y, s, C_INK, 0); y += lh;
        if (mode != KM_WEDGE) {
            fdec(b, mode == KM_TOPPLE ? K->s.tlat : K->s.lat, 16, 0);
            sprintf(s, mode == KM_PLANAR && K->s.nolim ? "no lateral limits" : "lateral limits +/-%s", b);
            c->text(c, x, y, s, C_DIM, 0); y += lh;
        }
        fdec(p1, of ? divsh((s32)num * 100L, (s32)of, 16) : 0, 16, 1);
        c->line(c, x, y + lh - 3 * u, x + 10 * u, y + 3 * u, C_KCRIT); c->line(c, x + 5 * u, y + lh - 3 * u, x + 15 * u, y + 3 * u, C_KCRIT);
        sprintf(s, "%ld of %ld  %s%%", num, of, p1); c->text(c, x + 22 * u, y, s, C_INK, 0); y += lh;
        if (mode == KM_WEDGE) {
            fdec(p1, of ? divsh((s32)K->wedge2 * 100L, (s32)of, 16) : 0, 16, 1);
            c->line(c, x, y + 3 * u, x + 10 * u, y + lh - 3 * u, C_KSEC); c->line(c, x + 5 * u, y + 3 * u, x + 15 * u, y + lh - 3 * u, C_KSEC);
            sprintf(s, "%ld secondary  %s%%", K->wedge2, p1); c->text(c, x + 22 * u, y, s, C_INK, 0); y += lh;
        }
    }
#endif
    if (!nrows && hint) { y += 8 * u; c->text(c, x, y, hint, C_DIM, 0); y += lh; }
    pf_end = y;
}

#ifndef FIELD_EDITION
/* the blocks below the net (the portrait way): the net's square side, its radius, the columns -- the blocks measured */
static int below(canvas *c, int x, int w, int h, int *side, int *ncol)
{
    int u = c->u, need, colw = 200 * u, mg, r;           /* (a block's lines are narrower than the side panel's width) */
    *ncol = (w - 12 * u) / colw; if (*ncol < 1) *ncol = 1;
    need = pf_place(x + 6 * u, 0, *ncol, (w - 12 * u) / *ncol, 8 * u);
    *side = h - need - 12 * u;                           /* (the room left for the net, a square) */
    if (*side > w) *side = w;
    if (*side < h / 2) *side = h / 2 < w ? h / 2 : w;    /* (never smaller than half the height: blocks that don't fit below
                                                            are cut off at the bottom -- a narrow tall panel keeps a net) */
    mg = *side / 10; if (mg > 30 * u) mg = 30 * u; if (mg < 16 * u) mg = 16 * u;   /* (the labels' margin, smaller in a small net) */
    r = *side / 2 - mg;
    return r < 20 * u ? 20 * u : r;
}
#endif

void net_figure(canvas *c, int x, int y, int w, int h, const char *name, const char *hint)
{
    int u = c->u, pw = 230 * u, nw, r;
#ifndef FIELD_EDITION
    int port = h > w + w / 8, side, ncol;
    pf_measure(c, name, hint);
    if (!port && h > w / 2) {                            /* a squarish place: the text below, if that gives a net bigger by
                                                            an eighth (a wide one keeps it beside: the exports, the DOS screens) */
        int p = pw, rs;
        if (w < 2 * p) p = w / 3;
        if (pf_maxw + 12 * u > p) p = pf_maxw + 12 * u < w / 2 ? pf_maxw + 12 * u : w / 2;
        rs = ((w - p) < h ? (w - p) : h) / 2 - 30 * u;
        if (below(c, x, w, h, &side, &ncol) > rs + rs / 8) port = 1;
    }
    if (port) {                                          /* portrait: the net across the top, the panel's blocks below */
        r = below(c, x, w, h, &side, &ncol);
        {
            c->cx = x + w / 2; c->cy = y + side / 2 + 6 * u; c->r = r; c->ry = 0;
            c->north_dy = c->lh + 6 * u;
            net_draw(c);
            pf_place(x + 6 * u, y + side + 6 * u, ncol, (w - 12 * u) / ncol, 8 * u);
            pf_mode = 2; pf_k = 0;
            net_panel(c, pf_bx[0], pf_by[0], name, hint);
            pf_mode = 0;
            return;
        }
    }
#endif
    if (w < 2 * pw) pw = w / 3;
#ifndef FIELD_EDITION
    {   /* a narrow place: the panel as wide as its widest line, up to half the width -- not clipped (the net gives way).
           A wide one is as ever (the exports unchanged to the byte) */
        int need = pf_maxw + 12 * u;                     /* (measured above) */
        if (need > pw) pw = need < w / 2 ? need : w / 2;
    }
#endif
    nw = w - pw;
#ifndef FIELD_EDITION
    pf_bottom = y + h;                                   /* (the side panel: the layers' blocks stop at the foot) */
#endif
    r = (nw < h ? nw : h) / 2 - 30 * u;
    if (r < 20 * u) r = 20 * u;
    c->cx = x + nw / 2; c->cy = y + h / 2 + 6 * u; c->r = r; c->ry = 0;
    c->north_dy = c->lh + 6 * u;
    net_draw(c);
    net_panel(c, x + nw + 6 * u, y + 16 * u, name, hint);
#ifndef FIELD_EDITION
    pf_bottom = 0;
#endif
}
