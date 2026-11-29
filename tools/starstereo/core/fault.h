/*
 * FAULT.H -- faults: planes whose slip was measured too. A fault is a PLANE row (everything a plane does, it does:
 * its pole, the contours, the statistics), and its slip lives in the dataset's own columns, found by their names --
 * the slip line as trend and plunge (or as a rake on the plane: 0-180 from the strike, right-hand rule) and the
 * sense of movement. The names are wuffle's: a fault file reads the same in both. Rename a column and it becomes the
 * slip; nothing else to keep (the .SSD keeps the names).
 *
 * The sense says which way along the line the HANGING WALL moved: normal (down), reverse (up), dextral, sinistral
 * -- words, or the usual one-character codes (N R/I D S/L, 1 reverse 2 normal 3 dextral 4 sinistral, + reverse,
 * - normal). Without one, the line is known but not its direction: the kinematic axes and the inversions leave
 * such a fault out (and say so).
 *
 * Vectors as everywhere (STEREO.H): east, north, up; Q2.30.
 */
#ifndef FAULT_H
#define FAULT_H

#include "data.h"

enum { FS_NONE, FS_NORMAL, FS_REVERSE, FS_DEXTRAL, FS_SINISTRAL };
extern const char *const fault_sense_name[5];             /* "unknown" "normal" "reverse" "dextral" "sinistral" */

typedef struct { int trend, plunge, rake, sense; } fault_cols;   /* the columns, by index; -1: none */

int fault_find_cols(fault_cols *fc);                     /* 1: the slip can be read (trend+plunge, or rake) */
int fault_sense_of(const char *s);                       /* a sense, as typed -> FS_ */

/* one row as a fault. Returns 0: not one (a line, no slip filled in, or no slip columns); else 1, with
     line  the slip line as measured (unit, lower hemisphere),
     off   how far it lies off its plane (degrees, Q16.16: a measurement's error; 0 on the plane),
     sense FS_..., and -- when the sense is known -- slip: the direction the hanging wall moved (unit; may point up),
           with the line first put back on the plane (projected) */
typedef struct { dvec line, slip, pole; s32 off; int sense; } fault_t;
int fault_of(const row *w, const fault_cols *fc, fault_t *f);

/* a fault's kinematic axes (Marrett & Allmendinger 1990): P, T (45 degrees from the slip, in the plane containing it
   and the pole) and B (the null axis, in the fault plane, square to the slip). Lower hemisphere. Needs the sense */
void fault_pt(const fault_t *f, dvec *p, dvec *t, dvec *b);

/* the active dataset's faults, summed up: how many rows are faults, how many have a sense (the rest are left out of
   what follows), how far their lines lie off their planes; and the kinematic axes of them all -- Marrett &
   Allmendinger's (1990) moment-tensor summation: M = (1/n) sum (n s + s n)/2 over the faults (n the upward normal,
   s the slip), its eigenvectors the shortening P (least), the null B, the extension T (greatest) */
typedef struct {
    long faults, sensed;                 /* rows that are faults; of those, with a sense */
    s32  off_mean, off_max;              /* their lines off their planes, degrees Q16.16 */
    int  ok;                             /* the axes below: at least one fault with a sense */
    st_eigen M;                          /* the summed tensor: val[0] T's (> 0), val[1] B's, val[2] P's (< 0), Q2.30 */
    dvec p, b, t;                        /* lower hemisphere */
} fault_kin;
int fault_kinematic(fault_kin *k);        /* 0: the dataset has no slip columns */

/* right dihedra (Angelier & Mechler 1977): for each node of the G x G counting grid on projection pj (as the contour
   counts), how many of the faults put that direction in their compressional quadrant (x.n and x.s of opposite signs:
   in front of the fault, against the slip) -- whole counts, -1 off the net, as the contour counts are. Returns the
   faults counted (those with a sense) */
long fault_dihedra(int pj, long *counts);
extern long fault_nd;                    /* the faults the last right-dihedra counts were of (their thresholds' 100%) */

/* the stress that best explains the faults (Michael 1984): each fault slips along the shear stress on its plane
   (Wallace 1951, Bott 1959), the shear the same size on every one -- so the deviatoric stress (5 numbers) is a linear
   least-squares fit over all the faults with a sense. Then:
     s1 s2 s3  the principal stresses' axes, s1 the most compressive (lower hemisphere)
     phi       (s2 - s3)/(s1 - s3): 0 s2 = s3 (axial compression), 1 s2 = s1 (axial extension); Q16.16
     misfit    each fault's slip against the shear the stress puts on its plane: the mean, the most, and how many in
               each 10 degrees (0-10 .. 170-180), degrees Q16.16
     boot      resamples done (0: none asked, or too few faults): the faults drawn again with replacement, the fit
               redone -- c1, c3 the cones about s1, s3 holding 95% of the refits (degrees Q16.16), phi_lo .. phi_hi
               95% of the refits' phi (Michael 1987's confidence) */
typedef struct {
    long n;
    dvec s1, s2, s3;
    s32  phi, misfit_mean, misfit_max;
    int  hist[18];
    int  boot;
    s32  c1, c3, phi_lo, phi_hi;
} fault_stress;
/* 1 done; 0 refused (err says why: no slip columns, fewer than 4 faults with a sense, or they don't fix a stress) */
int fault_invert(fault_stress *r, int boot, char *err);

/* the stress found by searching (Delvaux & Sperner 2003, Win-Tensor's rotational optimisation): from Michael's answer,
   the axes turned about each of themselves and phi moved, in steps from 10 degrees down to 0.05, every change that
   lowers the misfit kept -- the misfit here the mean of (1 - cos) of each slip's angle to the shear the stress puts on
   its plane. It assumes nothing of the shears' sizes, so exact data give the stress exactly (Michael's, a degree or
   two off). r as fault_invert's, without the bootstrap (boot 0); 0 refused, as fault_invert */
int fault_optimise(fault_stress *r, char *err);

/* several stresses in one dataset (faults of different events, or ages), in the manner of the multiple inverse method
   (Yamaji 2000): Michael's fit on many subsets of 4 faults (all of them, when there are few; else 3000 drawn). The
   stresses then taken one at a time, by consensus: the fit that explains the most faults not yet explained (their
   slips within 20 degrees of its shear), refined on those by the rotational optimisation, recounted; kept if it
   explains 6 faults or more and a tenth of them all; its faults set aside, the next. (Yamaji clusters the fits by
   density instead; the few-fault subsets scatter enough that a weaker stress's cluster can sink below a stronger's
   noise -- consensus counts the faults themselves.) Then each fault given to the stress that explains it best (none
   past 30 degrees), each stress refined on its own, again. want: how many stresses (0: as many as hold enough
   faults). Writes the dataset's column "phase" (1, 2 ...; empty: none), so Split by "phase" makes a layer each. The
   first phase's stress is the one held. 1 done; 0 refused (err says why) */
#define MAXPH 4
typedef struct {
    int  nph;                            /* the stresses found */
    fault_stress ph[MAXPH];              /* each one, of its own faults (n, misfits) */
    dvec frame[MAXPH][3];                /* (working: each stress's axes, right-handed) */
    s32  phi0[MAXPH];
    long support[MAXPH];                 /* the faults each explained when it was found */
    long none, subsets;                  /* faults no stress explains; the subsets fitted */
} fault_phases;
int fault_separate(fault_phases *P, int want, char *err);

/* ---- the stress the program holds: the last inversion's (fault_invert keeps it), saved in the .SSD -- any dataset's
   planes may be read against it, not only the faults that found it ---- */
extern fault_stress fault_last;
extern int fault_have;
/* its magnitudes, for the slip tendency (an inversion finds the stress's shape, not its size): s1, s3 (effective,
   compression positive, any one unit), and the pore pressure; Q16.16. s2 follows from phi. fault_mags 0: not given */
extern s32 fault_s1mag, fault_s3mag, fault_pf;
extern int fault_mags;
/* a plane (its pole) under the stress, normalised -- s1 = 1, s2 = phi, s3 = 0: its normal stress sn (0..1) and shear
   stress tau (0..1/2), Q2.30. The dilation tendency (Ferrill et al. 1999) is 1 - sn */
void fault_on_plane(const fault_stress *S, const dvec *pole, s32 *sn, s32 *tau);
/* the slip tendency tau / sn (Morris et al. 1996), with the magnitudes: Q16.16; -1 with none given; 0x7FFFFFFF where
   the effective normal stress is 0 or less (the pore pressure opens the plane) */
s32  fault_slip_tendency(s32 sn, s32 tau);
/* over the net (the counting grid, projection pj): 1000 x the slip tendency over the greatest of any plane (which 1),
   or 1000 x the dilation tendency (2), for the plane whose pole each node is; -1 off the net, or nothing to show */
void fault_tendency_grid(int which, int pj, long *grid);

#endif
