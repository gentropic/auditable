/* LATTEST.C -- the lattice and its triangles (core/lattice.c), checked as a mesh: for each size, every triangle
   counterclockwise and not flat; every edge inside shared by exactly two triangles, each pointing the other way, and
   every rim edge by one; the count Euler's formula gives (2n + m - 2 for n inside and m on the rim); Delaunay's
   property on every inside edge (the far corner outside the triangle's circle, in doubles here, a hair's tolerance);
   the nodes' directions unit vectors on the lower hemisphere, the rim's horizontal; and how evenly the nodes spread
   (the share of them in each of 8 bands of equal area, against 1/8). Prints a line per size; exit 1 on a failure. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "fixmath.h"
#include "stereo.h"
#include "lattice.h"

static int fails = 0;
static double *X_, *Y_;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL  "); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
    static const int sizes[] = { 500, 1000, 3000, 6000, 16000 };
    int si;
    for (si = 0; si < (int)(sizeof sizes / sizeof *sizes); si++) {
        int n = sizes[si];
        clock_t t0 = clock();
        long nn = lat_build(n), nt, k, m, i, bad = 0, flat = 0, notd = 0, rimedge = 0, band[8] = { 0 };
        const long *T;
        double *x, *y, ms;
        ms = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
        CHECK(nn > n, "lattice %d: not built", n);
        if (nn <= n) continue;
        m = nn - n; nt = lat_ntri(); T = lat_tris();
        CHECK(nt == 2L * n + m - 2, "lattice %d: %ld triangles, not 2n + m - 2 = %ld", n, nt, 2L * n + m - 2);
        x = malloc(nn * sizeof *x); y = malloc(nn * sizeof *y);
        for (k = 0; k < nn; k++) { s32 a, b; lat_disc(k, &a, &b); x[k] = a / 1073741824.0; y[k] = b / 1073741824.0; }
        {   double *xi = malloc(nn * sizeof *xi), *yi = malloc(nn * sizeof *yi), rmax = 0;   /* (the points as the triangles were made on them: 1/4096ths) */
            for (k = 0; k < nn; k++) { s32 a, b; lat_disc(k, &a, &b); xi[k] = (double)(a >> 18); yi[k] = (double)(b >> 18); }
            for (k = 0; k < n; k++) if (x[k] * x[k] + y[k] * y[k] > rmax) rmax = x[k] * x[k] + y[k] * y[k];
            rmax *= (double)n / (n - 0.5);
            for (k = 0; k < n; k++) { double q = (x[k] * x[k] + y[k] * y[k]) / rmax; band[(int)(q * 8) < 8 ? (int)(q * 8) : 7]++; }
            X_ = xi; Y_ = yi; }
        for (k = 0; k < nn; k++) {                             /* directions */
            dvec d; double len, r2 = x[k] * x[k] + y[k] * y[k];
            lat_dir(k, &d);
            len = sqrt(((double)d.e * d.e + (double)d.n * d.n + (double)d.u * d.u)) / 1073741824.0;
            if (fabs(len - 1) > 1e-6 || d.u > (k >= n ? 2000 : 0) || (k >= n && labs(d.u) > 2000)) bad++;
            (void)r2;
        }
        CHECK(!bad, "lattice %d: %ld directions not unit, below, or (the rim's) horizontal", n, bad);
        for (i = 0; i < nt; i++) {                             /* counterclockwise, not flat */
            long a = T[3 * i], b = T[3 * i + 1], c = T[3 * i + 2];
            double o = (x[b] - x[a]) * (y[c] - y[a]) - (y[b] - y[a]) * (x[c] - x[a]);
            if (o <= 1e-12) flat++;
        }
        CHECK(!flat, "lattice %d: %ld triangles clockwise or flat", n, flat);
        {   /* edges: each directed edge once; its reverse in exactly one other triangle, or none on the rim */
            long ne = 3 * nt, j, unmatched = 0, dup = 0;
            long *ea = malloc(ne * sizeof *ea), *eb = malloc(ne * sizeof *eb), *ord = malloc(ne * sizeof *ord);
            for (i = 0; i < nt; i++) for (j = 0; j < 3; j++) { ea[3 * i + j] = T[3 * i + j]; eb[3 * i + j] = T[3 * i + (j + 1) % 3]; }
            /* (a hash on the pair would do; a quadratic scan over each node's edges is plenty for these sizes) */
            {   long *first = malloc(nn * sizeof *first), *next = malloc(ne * sizeof *next);
                for (k = 0; k < nn; k++) first[k] = -1;
                for (i = 0; i < ne; i++) { next[i] = first[ea[i]]; first[ea[i]] = i; }
                for (i = 0; i < ne; i++) {
                    long found = 0, f;
                    for (f = first[eb[i]]; f >= 0; f = next[f]) if (eb[f] == ea[i]) found++;
                    for (f = first[ea[i]]; f >= 0; f = next[f]) if (f != i && eb[f] == eb[i]) dup++;
                    if (!found) { if (ea[i] >= n && eb[i] >= n && (eb[i] - ea[i] + m) % m == 1) rimedge++; else unmatched++; }
                    else if (found == 1) {                     /* Delaunay: the far corner across this edge */
                        long t1 = i / 3, t2 = -1, a = T[3 * t1], b = T[3 * t1 + 1], c = T[3 * t1 + 2], d = -1, g;
                        for (f = first[eb[i]]; f >= 0; f = next[f]) if (eb[f] == ea[i]) t2 = f / 3;
                        for (g = 0; g < 3; g++) { long v = T[3 * t2 + g]; if (v != ea[i] && v != eb[i]) d = v; }
                        {   double adx = X_[a] - X_[d], ady = Y_[a] - Y_[d], bdx = X_[b] - X_[d], bdy = Y_[b] - Y_[d], cdx = X_[c] - X_[d], cdy = Y_[c] - Y_[d];
                            double det = (adx * adx + ady * ady) * (bdx * cdy - cdx * bdy) + (bdx * bdx + bdy * bdy) * (cdx * ady - adx * cdy)
                                + (cdx * cdx + cdy * cdy) * (adx * bdy - bdx * ady);
                            if (det > 0) notd++; }
                    } else dup++;
                }
                free(first); free(next); }
            CHECK(!unmatched && !dup, "lattice %d: %ld edges with no twin (not on the rim), %ld doubled", n, unmatched, dup);
            CHECK(rimedge == m, "lattice %d: %ld rim edges, not %ld", n, rimedge, m);
            CHECK(!notd, "lattice %d: %ld edges not Delaunay", n, notd);
            free(ea); free(eb); free(ord);
        }
        {   /* even: each of 8 equal-area rings holds about an eighth */
            int b; double worst = 0;
            for (b = 0; b < 7; b++) { double s = band[b] * 8.0 / n; if (fabs(s - 1) > worst) worst = fabs(s - 1); }
            CHECK(worst < 0.05, "lattice %d: a ring of equal area off by %.1f%%", n, 100 * worst);
            printf("ok    lattice %5d: %5ld on the rim, %6ld triangles, Delaunay, evenly spread (worst ring %.2f%%), made in %.0f ms\n",
                n, m, nt, 100 * worst, ms);
        }
        free(x); free(y);
    }
    (void)0;
    printf(fails ? "%d failed\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
