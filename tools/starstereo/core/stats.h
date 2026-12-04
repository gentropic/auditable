/* STATS.H -- directional statistics beyond the eigenvectors: Fisher, a bootstrap cone, shape indices, uniformity,
   weights (Terzaghi) -- see STATS.C. Integer only; weights Q16.16 (null: all 1) */
#ifndef STATS_H
#define STATS_H

#include "stereo.h"

typedef struct {
    s32  nw;                       /* the sample's size: the measurements (weighted or not), Q16.16 */
    dvec mean;                     /* the mean direction (lower hemisphere) */
    s32  rbar;                     /* the mean resultant length, Q2.30 */
    s32  kappa;                    /* Fisher's precision, (N - 2)/(N - R) (N - 1 below 3), Q16.16 (capped at 32767) */
    s32  a95;                      /* the 95% confidence cone's half-angle, degrees Q16.16 (180: too few) */
    s32  t63;                      /* the angle holding 63% of the sample, degrees Q16.16 */
} st_fisher;

s32  stat_kernel_kappa(const dvec *d, long n);                 /* the kernel density's kappa, cross-validated (Q16.16) */
#define KD_STEPS 30                                              /* (about how many scores it tries: 20 coarse, 9 fine) */
extern int (*stat_parallel)(long items, void (*work)(void *ctx, long item, int slot), void *ctx);   /* its scores on threads (0: no) */
extern int (*stat_tick)(int step);                               /* between its scores, if set: nonzero stops the search */
void stat_fold(const dvec *d, long n, const dvec *axis, dvec *out);   /* each to the axis's hemisphere (axial data) */
int  stat_fisher(const dvec *d, long n, const s32 *w, st_fisher *f);  /* (folded to S1's hemisphere first) */
/* the 95% cone by the bootstrap: b resamples (a fixed seed: the same every time), the angle within which 95% of
   their means fall from the sample's */
s32  stat_bootstrap(const dvec *d, long n, int b, const dvec *mean);
void stat_tensor_w(const dvec *d, long n, const s32 *w, s32 T[6]);   /* the weighted orientation tensor */

/* shape: Vollmer (1990) P, G, R, B = P + G; Woodcock (1977) C = ln(S1/S3) (Q16.16; -1 when S3 is 0); Lisle's (1985)
   intensity I = 7.5 sum (Si - 1/3)^2, 0 (uniform) to 5 (all one direction) */
typedef struct { s32 p, g, r, b, c, i; } st_shape;  /* (lower case: data.h has a G) */
void stat_shape(const st_eigen *E, st_shape *s);

/* uniformity, Bingham's test for axial data: (15n/2) sum (Si - 1/3)^2 against chi-square with 5 degrees of freedom;
   returns the statistic (Q16.16), *p its chance under uniformity (Q16.16; p may be null) and *level: 1 (significant at
   1%), 5 (at 5%) or 0 (uniform can't be ruled out) */
s32  stat_bingham_test(const st_eigen *E, long n, int *level, s32 *p);
s32  stat_chi2_5(s32 s);                         /* P(chi-square, 5 degrees >= s), Q16.16 both */
/* the shape as the test allows: uniform where Bingham's can't rule it out at 5%, else E's own (cluster / girdle) --
   so too few, or too scattered, measurements aren't called a girdle */
void stat_shape_tested(st_eigen *E, long n);

/* Terzaghi (1965): a plane met by a scanline or a hole at angle delta between its pole and the line is under-sampled
   by cos(delta); weight 1/|cos delta|, capped (Yow 1987) at wmax. The weight of one pole */
s32  stat_terzaghi(const dvec *pole, const dvec *line, s32 wmax);

/* is it Fisher? (Fisher, Lewis & Embleton 1987, 5.3.2) About the mean (directions folded to it): the colatitudes'
   1 - cos should be exponential, the longitudes uniform. me: Stephens's modified Kolmogorov statistic for an
   exponential with its mean estimated, (D - 0.2/n)(sqrt n + 0.26 + 0.5/sqrt n), 5% at 1.094, 1% at 1.308 (Stephens
   1974); mu: Kuiper's V about the ESTIMATED mean, V(sqrt n - 0.567 + 1.623/sqrt n), 5% at 1.207, 1% at 1.347 (FLE).
   Both checked by Monte Carlo in test/fittest.mjs. Each Q16.16, with its level: 1 or 5 (rejected at 1% or 5%), 0
   (not rejected). 0: fewer than 5 */
typedef struct { s32 me, mu; int lme, lmu; } st_fisherfit;
int  stat_fisher_fit(const dvec *d, long n, const dvec *mean, st_fisherfit *r);

/* F's upper tail by Paulson's normal approximation: z (Q16.16) for F on (d1, d2) degrees of freedom; 1.645 is 5%,
   2.326 1% (one-sided) */
s32  stat_f_z(s32 F, long d1, long d2);

/* two samples, one population? (Fisher, Lewis & Embleton 1987, 7.2; kappa large, the common case for joints)
   Each folded to its own principal axis, the second turned to the first's side. Same mean direction: Watson's
   F = (n - 2)(R1 + R2 - R)/(n - R1 - R2) on (2, 2n - 4). Same spread: f = (n2 - 1)(n1 - R1) / ((n1 - 1)(n2 - R2)) on
   (2n1 - 2, 2n2 - 2), two-sided. Levels: 1, 5, or 0 (not shown different at 5%). 0: either has fewer than 3 */
typedef struct {
    dvec m1, m2;                   /* the two means */
    s32 angle;                     /* between them, degrees Q16.16 */
    s32 k1, k2;                    /* their kappas, (n - 1)/(n - R), Q16.16 */
    s32 fmean, fdisp;              /* the two statistics, Q16.16 (fdisp the larger way round) */
    long dm1, dm2, dd1, dd2;       /* their degrees of freedom */
    int lmean, ldisp;
} st_compare;
int  stat_compare(const dvec *a, long na, const dvec *b, long nb, st_compare *r);

/* Kent's (1982) FB5 by moments: g1 the mean (folded to S1), g2 g3 the major and minor axes (the scatter square to g1);
   kappa = 1/(2 - 2r1 - r2) + 1/(2 - 2r1 + r2), beta half their difference (Q16.16); the 95% confidence cone for the
   mean, an ellipse of semi-angles e2 (along g2) and e3: asin(sqrt(5.991 g'Sg / n) / r1) (degrees Q16.16).
   0: fewer than 5, or no single mode (2 - 2r1 - r2 not above 0) */
typedef struct { dvec g1, g2, g3; s32 kappa, beta, e2, e3; } st_kent;
int  stat_kent(const dvec *d, long n, st_kent *k);

/* Bingham's distribution, by maximum likelihood: exp(k2 (x.e2)^2 + k3 (x.e3)^2) about the tensor's eigenvectors (k1 = 0
   for e1; k3 <= k2 <= 0, Q16.16), solving E[(x.ei)^2] = Si with the expectations integrated over the sphere. The 95%
   confidence cones for the axes (Bingham 1974): about ei, in the direction of ej, sqrt(5.991 / (2n (ki - kj)(Si - Sj)))
   radians -- c[i][j], degrees Q16.16 (90: unbounded). 0: fewer than 5 */
typedef struct { st_eigen E; s32 k[3]; s32 c[3][3]; int iters; } st_bingham;
int  stat_bingham(const dvec *d, long n, st_bingham *b);
/* the expectations of (x.e2)^2 and (x.e3)^2 under (0, k2, k3), Q2.30 (the integral the estimator solves) */
void stat_bingham_moments(s32 k2, s32 k3, s32 *t2, s32 *t3);

#endif
