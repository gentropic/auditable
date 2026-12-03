/*
 * LATTICE.C -- the Fibonacci lattice the contours are counted on (LATTICE.H), and its triangles.
 *
 * The nodes: n inside, node k at radius sqrt((k + 1/2) / n) of the equal-area disc, turned from the last by the golden
 * angle -- exactly 1640531527 / 2^32 of a turn, so the turn is a u32 that wraps by itself, no drift however far k
 * goes. Equal-area, so evenly spread on the sphere. Then a ring of m = 2 sqrt(pi n) on the rim (the equator: nothing
 * left to whichever node falls near it), and the inner ones drawn in a little, half a spacing, so that none comes near
 * the ring's chords.
 *
 * The triangles: Delaunay's, in the disc -- the ring as a fan first (its points on one circle: any triangulation of
 * them is Delaunay), then each node put in its triangle, which is split in three, and the edges flipped till each
 * triangle's circle is empty again (Lawson 1977). In integers, exactly: the points rounded to 1/4096 of the radius, the
 * orientation in 32 bits (differences under 2^14), the in-circle test in 64 built from 32-bit halves -- the same
 * triangles on any machine. A node exactly on an edge (possible once rounded) is nudged a 4096th for the triangulation
 * only. Made once for a size, and kept.
 */
#include <stdlib.h>
#include "fixmath.h"
#include "stereo.h"
#include "lattice.h"

#define ONE FRAC_ONE
#define GOLDEN 1640531527UL                               /* (1 - 1/phi) of a turn, times 2^32 */

static int L_n = 0;                                       /* the lattice made: its nodes inside (0: none) */
static long L_nn = 0, L_nt = 0;                           /* its nodes with the rim; its triangles */
static s32 *L_x = 0, *L_y = 0;                            /* each node in the disc, Q2.30 */
static long *L_t = 0;                                     /* the triangles: 3 nodes each, counterclockwise */

long lat_count(void) { return L_nn; }
long lat_ntri(void) { return L_nt; }
const long *lat_tris(void) { return L_t; }
void lat_disc(long k, s32 *x, s32 *y) { *x = L_x[k]; *y = L_y[k]; }
int lat_dir(long k, dvec *d)                             /* (the world's, never the turned view's: the counts the same however it's turned) */
{
    int r, h = st_hold;
    st_hold = 1; r = st_inverse(L_x[k], L_y[k], ST_EQUAL_AREA, d); st_hold = h;
    return r;
}
long lat_inner(void) { return L_n; }
int  lat_rim(void) { return (int)(L_nn - L_n); }

/* ---- exact arithmetic for the triangles ---- */
typedef struct { u32 lo; u32 hi; } w64;                   /* two's complement */
static void w_mul(s32 a, s32 b, w64 *r)                   /* r = a b, exactly */
{
    int neg = (a < 0) != (b < 0);
    u32 ua = a < 0 ? 0 - (u32)a : (u32)a, ub = b < 0 ? 0 - (u32)b : (u32)b;
    u32 al = ua & 0xFFFFU, ah = ua >> 16, bl = ub & 0xFFFFU, bh = ub >> 16;
    u32 ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh, mid, lo;
    mid = lh + hl;
    if (mid < lh) hh += 0x10000UL;
    lo = ll + (mid << 16);
    if (lo < ll) hh++;
    r->lo = lo; r->hi = hh + (mid >> 16);
    if (neg) { r->lo = ~r->lo + 1; r->hi = ~r->hi + (r->lo == 0); }
}
static void w_add(w64 *a, const w64 *b) { u32 lo = a->lo + b->lo; a->hi += b->hi + (lo < a->lo); a->lo = lo; }
static int w_sign(const w64 *a) { return (a->hi & 0x80000000UL) ? -1 : (a->hi || a->lo) ? 1 : 0; }

static long *X, *Y;                                       /* the points the triangles are made on: 1/4096ths */
static long orient(long a, long b, long c) { return (X[b] - X[a]) * (Y[c] - Y[a]) - (Y[b] - Y[a]) * (X[c] - X[a]); }
static int incircle(long a, long b, long c, long d)       /* > 0: d inside the circle of a, b, c (counterclockwise) */
{
    s32 adx = X[a] - X[d], ady = Y[a] - Y[d], bdx = X[b] - X[d], bdy = Y[b] - Y[d], cdx = X[c] - X[d], cdy = Y[c] - Y[d];
    s32 al = adx * adx + ady * ady, bl = bdx * bdx + bdy * bdy, cl = cdx * cdx + cdy * cdy;
    w64 s, t;
    w_mul(al, bdx * cdy - cdx * bdy, &s);
    w_mul(bl, cdx * ady - adx * cdy, &t); w_add(&s, &t);
    w_mul(cl, adx * bdy - bdx * ady, &t); w_add(&s, &t);
    return w_sign(&s);
}

/* ---- the triangles: TV the corners, TN the neighbour across from each corner (-1: the rim) ---- */
static long *TV, *TN, NT;
static long stk[2 * 4096];
#define V(t, i) TV[3 * (t) + (i)]
#define N(t, i) TN[3 * (t) + (i)]
static void repoint(long u, long from, long to) { int i; if (u < 0) return; for (i = 0; i < 3; i++) if (N(u, i) == from) N(u, i) = to; }
static void legalize(long t0, int e0)                     /* the edge across from corner e of t: Delaunay again */
{
    int sp = 0;
    stk[sp++] = t0; stk[sp++] = e0;
    while (sp) {
        int e = (int)stk[--sp], f;
        long t = stk[--sp], u = N(t, e), a, b, c, d, tA, tB, uB, uC;
        if (u < 0) continue;
        for (f = 0; f < 3 && N(u, f) != t; f++) ;
        a = V(t, e); b = V(t, (e + 1) % 3); c = V(t, (e + 2) % 3); d = V(u, f);
        if (incircle(a, b, c, d) <= 0) continue;
        tA = N(t, (e + 1) % 3); tB = N(t, (e + 2) % 3);      /* t: across b (edge c-a), across c (edge a-b) */
        uC = N(u, (f + 1) % 3); uB = N(u, (f + 2) % 3);      /* u = (d, c, b): across c (edge b-d), across b (edge d-c) */
        V(t, 0) = a; V(t, 1) = b; V(t, 2) = d; N(t, 0) = uC; N(t, 1) = u; N(t, 2) = tB;
        V(u, 0) = a; V(u, 1) = d; V(u, 2) = c; N(u, 0) = uB; N(u, 1) = tA; N(u, 2) = t;
        repoint(uC, u, t); repoint(tA, t, u);
        if (sp + 4 <= (int)(sizeof stk / sizeof *stk)) { stk[sp++] = t; stk[sp++] = 0; stk[sp++] = u; stk[sp++] = 0; }
    }
}
/* where to start looking for a node's triangle: a 32 x 32 grid over the disc, each cell remembering a triangle made
   near it (triangles are never taken away, only changed, so any remembered one is still a triangle) -- the walk then
   short wherever the node falls, not from the last node's, 137 degrees round the circle */
#define CELLS 32
static long cell[CELLS * CELLS];
static int cell_of(long p) { long i = (X[p] + 4096) * CELLS / 8193, j = (Y[p] + 4096) * CELLS / 8193; return (int)(j * CELLS + i); }
static long start_at(long p, long last)
{
    int c = cell_of(p), ci = c % CELLS, cj = c / CELLS, di, dj, r;
    if (cell[c] >= 0) return cell[c];
    for (r = 1; r < 4; r++) for (dj = -r; dj <= r; dj++) for (di = -r; di <= r; di++)
        if (ci + di >= 0 && ci + di < CELLS && cj + dj >= 0 && cj + dj < CELLS && cell[(cj + dj) * CELLS + ci + di] >= 0)
            return cell[(cj + dj) * CELLS + ci + di];
    return last;
}
static int insert(long p, long *last)
{
    long t = start_at(p, *last), steps = 0;
    int e, tries;
    for (tries = 0; tries < 3; tries++) {
        for (;;) {
            for (e = 0; e < 3; e++) if (orient(V(t, (e + 1) % 3), V(t, (e + 2) % 3), p) < 0) break;
            if (e == 3) break;
            if (N(t, e) < 0 || ++steps > 4 * NT + 64) return 0;   /* (outside the rim: it can't be) */
            t = N(t, e);
        }
        for (e = 0; e < 3; e++) if (orient(V(t, (e + 1) % 3), V(t, (e + 2) % 3), p) == 0) break;
        if (e == 3) break;
        X[p]++; Y[p] += 2;                                /* on an edge, as rounded: nudged, for the triangles only */
    }
    {   long a = V(t, 0), b = V(t, 1), c = V(t, 2), na = N(t, 0), nb = N(t, 1), nc = N(t, 2), t2 = NT, t3 = NT + 1;
        NT += 2;
        V(t, 0) = a; V(t, 1) = b; V(t, 2) = p; N(t, 0) = t2; N(t, 1) = t3; N(t, 2) = nc;
        V(t2, 0) = b; V(t2, 1) = c; V(t2, 2) = p; N(t2, 0) = t3; N(t2, 1) = t; N(t2, 2) = na;
        V(t3, 0) = c; V(t3, 1) = a; V(t3, 2) = p; N(t3, 0) = t; N(t3, 1) = t2; N(t3, 2) = nb;
        repoint(na, t, t2); repoint(nb, t, t3);
        legalize(t, 2); legalize(t2, 2); legalize(t3, 2);
        *last = t; cell[cell_of(p)] = t;
    }
    return 1;
}

int lat_build(int n)
{
    long m, k, nn, last = 0;
    s32 shrink, c, s, r;
    if (n < LAT_MIN) n = LAT_MIN;
    if (n > LAT_MAX) n = LAT_MAX;
    if (n == L_n) return (int)L_nn;
    free(L_x); free(L_y); free(L_t); L_x = L_y = 0; L_t = 0; L_n = 0; L_nn = L_nt = 0;
    m = (long)isqrt32((u32)(4L * 355L * n / 113L));      /* 2 sqrt(pi n) */
    if (m < 16) m = 16;
    m += m & 1;                                          /* (even: each rim node's opposite is a rim node too -- the whole
                                                            sphere's lattice is the hemisphere's and its mirror, met at the rim) */
    nn = n + m;
    L_x = (s32 *)malloc((size_t)nn * sizeof(s32)); L_y = (s32 *)malloc((size_t)nn * sizeof(s32));
    L_t = (long *)malloc((size_t)(2 * nn) * 3 * sizeof(long));
    X = (long *)malloc((size_t)nn * sizeof(long)); Y = (long *)malloc((size_t)nn * sizeof(long));
    TN = (long *)malloc((size_t)(2 * nn) * 3 * sizeof(long));
    if (!L_x || !L_y || !L_t || !X || !Y || !TN) goto fail;
    TV = L_t;
    /* the inner nodes drawn in from the rim: by the ring's chords' sagitta, and half a spacing (sqrt(pi / n) / 2) */
    cordic_rot(divsh(180, (s32)m, 16), &c, &s);
    shrink = c - frac_sqrt(divsh(355, (s32)(113L * n), 30)) / 2;
    for (k = 0; k < n; k++) {
        u32 turn = (u32)k * GOLDEN;
        s32 deg = (s32)((((turn >> 12) * 360UL) >> 4));       /* Q16.16 degrees */
        r = mulsh(frac_sqrt(divsh((s32)(2 * k + 1), (s32)(2L * n), 30)), shrink, 30);
        cordic_rot(deg, &c, &s);
        L_x[k] = mulsh(r, c, 30); L_y[k] = mulsh(r, s, 30);
    }
    for (k = 0; k < m; k++) {                             /* the rim, counterclockwise */
        cordic_rot(divsh((s32)(360L * k), (s32)m, 16), &c, &s);
        L_x[n + k] = c; L_y[n + k] = s;
    }
    for (k = 0; k < nn; k++) { X[k] = L_x[k] >> 18; Y[k] = L_y[k] >> 18; }   /* (Q2.30 to 1/4096ths) */
    NT = 0;
    for (k = 1; k + 1 < m; k++, NT++) {                   /* the rim's fan from its first point */
        V(NT, 0) = n; V(NT, 1) = n + k; V(NT, 2) = n + k + 1;
        N(NT, 0) = -1; N(NT, 1) = k + 2 < m ? NT + 1 : -1; N(NT, 2) = k > 1 ? NT - 1 : -1;
    }
    for (k = 0; k < CELLS * CELLS; k++) cell[k] = -1;
    for (k = 0; k < n; k++) if (!insert(k, &last)) goto fail;
    free(X); free(Y); free(TN); X = Y = TN = 0;
    L_n = n; L_nn = nn; L_nt = NT;
    return (int)nn;
fail:
    free(X); free(Y); free(TN); X = Y = TN = 0;
    free(L_x); free(L_y); free(L_t); L_x = L_y = 0; L_t = 0;
    return 0;
}
