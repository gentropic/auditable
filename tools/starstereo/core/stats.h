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

s32  fix_exp2(s32 x);                                            /* 2^x: Q16.16 in, Q16.16 out (x below 15) */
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
   returns the statistic (Q16.16) and *level: 1 (significant at 1%), 5 (at 5%) or 0 (uniform can't be ruled out) */
s32  stat_bingham_test(const st_eigen *E, long n, int *level);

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

#endif
