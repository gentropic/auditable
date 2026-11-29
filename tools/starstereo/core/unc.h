/*
 * UNC.H -- uncertainty, honestly: what the readings' own error does to the answers. Each measurement carries an error
 * (1 sigma, degrees): its own, from columns named for it ("azimuth error", "dip error" and the like -- the azimuth's
 * the dip direction's, the strike's or the trend's), or the dataset's default ("compass +/-2, dip +/-3"). By Monte Carlo
 * (Allmendinger et al. 2017; Davis & Titus 2017 for the idea of drawing the answers' own clouds): every measurement
 * moved at random by its error -- normal deviates, Box & Muller 1958, from a fixed seed: the same every time -- the
 * statistics computed again, many times; the spread of the answers is their uncertainty from the readings alone.
 *
 *   the Fisher mean and its alpha95, the orientation tensor's S1 and S3 axes and Woodcock's K: each answer's 95% --
 *   the cone about the measured one holding 95% of the draws, or the range of a number
 *   the kinematic analysis held (KIN.H), if it is of this dataset: the planar sliding and flexural toppling
 *   percentages' 95% ranges (wedges: their pairs make it slow -- not drawn)
 * The draws' means and S3 axes are kept, to be drawn as clouds on the net; and each measurement's own cloud can be
 * drawn too (unc_scatter: the same perturbation, a few times, for one row).
 */
#ifndef UNC_H
#define UNC_H

#include "data.h"

#define UNC_MAXD 500                     /* the draws, at most */

typedef struct {
    s32 saz, sdip;                       /* the default errors (1 sigma, degrees Q16.16): for rows whose columns are empty or absent */
    int draws;                           /* how many (2..UNC_MAXD) */
} unc_spec;

typedef struct {
    unc_spec s;
    int  draws;
    long n;                              /* the measurements */
    int  caz, cdip;                      /* the error columns found (-1: none, the defaults) */
    dvec mean0, e1_0, e3_0;              /* the answers as measured */
    s32  a95_0, k0;
    int  girdle;                         /* K below 1: S3 is the girdle's pole (a cluster's S3 is undefined: not reported) */
    dvec mean[UNC_MAXD], e3[UNC_MAXD];   /* each draw's Fisher mean and S3 axis (lower hemisphere) */
    s32  c_mean, c_e1, c_e3;             /* the 95% cones about the measured (degrees Q16.16) */
    s32  a95_lo, a95_hi, k_lo, k_hi;     /* the 95% ranges (2.5% to 97.5%) */
    int  kin;                            /* the kinematic analysis' percentages drawn too */
    s32  kin0[2], kin_lo[2], kin_hi[2];  /* planar, toppling: as measured, 2.5%, 97.5% (per cent, Q16.16) */
} unc_result;

extern unc_result unc_last;              /* the last run (unc_have) */
extern int unc_have;
extern int show_unc;                     /* draw on the net: 0 nothing, 1 the answers' clouds, 2 and each measurement's */
extern int unc_ds;                       /* the document's dataset (DOC.H; -1: the one there is) */

/* the active dataset's statistics drawn many times: 1 done; 0 refused (err says why) */
int  unc_run(const unc_spec *s, unc_result *r, char *err);
/* the error columns of the active dataset (by name; -1: none) */
void unc_columns(int *caz, int *cdip);
/* k perturbed copies of one row (its error, its columns, the spec's defaults), as lines/poles in out; a fixed seed per
   row (the cloud is the same every time it is drawn). The count */
int  unc_scatter(const row *w, const unc_spec *s, int caz, int cdip, long seed, dvec *out, int k);
/* one standard normal deviate pair (Box-Muller), Q16.16, from a mulberry32 stream (state) */
void unc_normal2(unsigned long *state, s32 *g1, s32 *g2);

#endif
