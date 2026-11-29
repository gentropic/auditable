/*
 * ROSE.H -- the active dataset's directions as a rose diagram, and its dips, plunges or rakes as a histogram; with the
 * numbers that go with them: the circular mean, its resultant, and Rayleigh's test of uniformity (Mardia & Jupp 2000;
 * Zar 1999's p-value), on doubled angles for axial data (a strike, a bidirectional rose).
 *
 *   rose       strike (planes, right-hand rule), dip direction (planes) or trend (lines), in bins of `width` degrees
 *              from `offset`; bidirectional (each one counted at its angle and the opposite: strikes, axes) or not;
 *              the petals' length as the count (linear) or as its square root (equal area: a petal's AREA is its
 *              count, so a wide bin doesn't flatter itself); weighted by the statistics' weights (DATA.H) or not;
 *              and a kernel-smoothed rose -- a curve, sum of 1 - (d/h)^2 within h of each direction -- if asked
 *   histogram  dip (planes), plunge (lines) or rake (a fault dataset's slip, on its plane: FAULT.H), 0..90 (rake
 *              0..180) in bins of `width`
 * Computations only (the drawing is NET.C's, the words STATDATA.C's): a result struct, computed once, read by both.
 */
#ifndef ROSE_H
#define ROSE_H

#include "data.h"

enum { RS_STRIKE, RS_DIPDIR, RS_TREND };                   /* a rose of ... */
enum { HS_DIP, HS_PLUNGE, HS_RAKE };                       /* a histogram of ... */
enum { CH_OFF, CH_ROSE, CH_HIST };                         /* the chart in the net's place (show_chart) */
enum { RF_SOLID, RF_HATCHED, RF_OUTLINE };                  /* how petals and bars are filled: for colour, grey and black */

typedef struct {
    int what;                            /* RS_ for a rose, HS_ for a histogram */
    int bidir;                           /* rose: each counted at its angle and the opposite */
    int area;                            /* rose: petals by the square root of the count (equal area) */
    int weighted;                        /* by the statistics' weights, if any are set */
    s32 width, offset;                   /* the bins (whole degrees: width divides 360, or 90 / 180 for a histogram) */
    s32 kernel;                          /* rose: the smoothing half-width h (degrees, Q16.16); 0: no smoothed curve */
    int fill;                            /* RF_: solid, hatched (45-degree lines: a photocopier and a pen plotter keep them),
                                            or outlined only (blank: the journal's rose) */
} rose_spec;

#define ROSE_MAXB 360
typedef struct {
    rose_spec s;
    int  nb;                             /* the bins */
    s32  bin[ROSE_MAXB];                 /* their counts (Q16.16: weights may be fractional) */
    s32  top;                            /* the largest */
    long n;                              /* the measurements counted */
    s32  total;                          /* their weight (Q16.16) */
    /* the rose's statistics (on doubled angles when bidirectional): */
    s32  mean;                           /* the mean direction (deg, Q16.16; an axis 0..180 when bidirectional) */
    s32  rbar;                           /* the mean resultant length (Q2.30, 0..1) */
    s32  z;                              /* Rayleigh's Z = n rbar^2 (Q16.16) */
    s32  p;                              /* its p-value (Q16.16, 0..1): small -- not uniform; a preferred direction */
    s32  smooth[360];                    /* the kernel-smoothed rose, per degree (Q16.16; s.kernel 0: unused) */
    s32  stop;                           /* its largest */
    /* the histogram's: */
    s32  hmean;                          /* the mean dip / plunge / rake (deg, Q16.16) */
} rose_result;

extern rose_result rose_last;            /* the last computed (rose_have) */
extern int rose_have;
extern int show_chart;                   /* CH_: the chart in the net's place */
extern int rose_ds;                      /* the document's dataset charted (DOC.H; -1: the one there is) */
extern rose_spec rose_spec_of[2];        /* the last rose's and the last histogram's settings (a dialog's defaults; saved) */

/* the active dataset's rose (what RS_) or histogram (HS_): 1 done; 0 refused (err says why) */
int rose_compute(const rose_spec *s, int hist, rose_result *r, char *err);

#endif
