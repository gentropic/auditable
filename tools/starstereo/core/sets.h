/* SETS.H -- joint sets found automatically: k-means on the sphere, and a mixture of bipolar Fisher distributions
   fitted by EM, the number of sets chosen by BIC (see SETS.C). Integer only. Labels: 0 .. k-1, SET_NONE an outlier */
#ifndef SETS_H
#define SETS_H

#include "stereo.h"

#define SET_MAX   6
#define SET_NONE  255

typedef struct {
    int  k;
    dvec axis[SET_MAX];            /* each set's mean axis (lower hemisphere) */
    s32  kappa[SET_MAX];           /* its concentration, Q16.16 (the bipolar Fisher's) */
    s32  pi[SET_MAX];              /* its share of the sample, Q2.30 */
    long cnt[SET_MAX];             /* the measurements it holds */
    s32  noise;                    /* the uniform background's share, Q2.30 (EM; 0 for k-means) */
    long outliers;                 /* the measurements the background explains best */
    s32  ll;                       /* the log-likelihood, natural units, Q8 */
    s32  bic;                      /* -2 ln L + p ln n, Q8 (p = 4k - 1) */
    int  iters;
} set_fit;

/* k sets by spherical k-means (axial: a pole is its opposite); every measurement assigned. 0: fewer than 2k */
int  set_kmeans(const dvec *d, long n, int k, unsigned char *lab, set_fit *f);
/* k sets by EM, started from k-means. 0: a set collapsed (fewer than two measurements' worth) */
int  set_em(const dvec *d, long n, int k, unsigned char *lab, set_fit *f);
/* EM for 1 .. kmax sets, and none (uniform: bic[0]); the lowest BIC kept in lab, f. bic: kmax + 1 values
   (0x7FFFFFFF: that k failed). Returns the k chosen (0: uniform) */
int  set_choose(const dvec *d, long n, int kmax, unsigned char *lab, set_fit *f, s32 *bic);
/* the largest set first (labels renumbered) */
void set_order(set_fit *f, unsigned char *lab, long n);
/* the bipolar Fisher's concentration from the mean |cos| to the axis, Q2.30 -> Q16.16 (0.05 .. 400) */
s32  set_kappa_of(s32 rbar);

#endif
