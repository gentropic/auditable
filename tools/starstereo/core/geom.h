/* GEOM.H -- the geometry tools, rotations and folds (see GEOM.C). Directions as everywhere: unit dvecs, Q2.30, x East,
   y North, z Up; planes by their poles; angles Q16.16 degrees */
#ifndef GEOM_H
#define GEOM_H

#include "stereo.h"

/* ---- geometry ---- */
s32  geo_angle(const dvec *a, const dvec *b, int axial);            /* between two directions (axial: 0..90, as lines) */
int  geo_intersect(const dvec *p1, const dvec *p2, dvec *line);      /* two planes (poles) -> their line; 0: parallel */
int  geo_plane2(const dvec *l1, const dvec *l2, dvec *pole);         /* the plane through two lines; 0: the same line */
int  geo_apparent(const dvec *pole, s32 trend, dvec *line);          /* the plane in a vertical section of that trend:
                                                                        the line (its plunge the apparent dip); 0: none */
void geo_rake_line(s32 dd, s32 dip, s32 rake, dvec *line);           /* a line in the plane, rake from the strike (the
                                                                        right-hand rule's, dd - 90) toward the dip, 0..180 */
s32  geo_line_rake(s32 dd, s32 dip, const dvec *line, s32 *off);     /* its rake; off: how far the line is from the plane */
int  geo_three(const long p[3][3], dvec *pole);                      /* three points (east, north, elevation, one unit)
                                                                        -> the plane through them; 0: in a line */
int  geo_cone3(const dvec *a, const dvec *b, const dvec *c, dvec *axis, s32 *half);   /* the small circle through three */

/* ---- rotations ---- */
void geo_rotate(const dvec *v, const dvec *axis, s32 angle, dvec *out);  /* about the axis, right-handed */
void geo_untilt(const dvec *v, s32 dd, s32 dip, dvec *out);              /* the bedding dd/dip back to horizontal */
void geo_level(const dvec *v, const dvec *axis, dvec *out);              /* the axis (a line) turned horizontal, about the
                                                                            horizontal line square to it */

/* ---- folds: from the poles of the folded surface (pi diagram) ---- */
typedef struct {
    dvec axis;                     /* the fold axis: the pi girdle's pole (S3), lower hemisphere */
    s32  spread;                   /* the poles' rms distance from the pi girdle (cylindricity), degrees */
    dvec limb[2];                  /* the limbs' mean poles */
    long nlimb[2];
    s32  interlimb;                /* degrees: 180 - the angle between the limbs' poles, through the data */
    dvec axial;                    /* the axial plane's pole: the plane through the axis bisecting the limbs */
    const char *tightness;         /* Fleuty (1964): gentle, open, close, tight, isoclinal */
    const char *attitude;          /* Fleuty: from the hinge's plunge and the axial plane's dip */
} geo_fold;
int  geo_fold_of(const dvec *poles, long n, geo_fold *f);           /* 0: fewer than 3 poles */
/* the hinge surface: the plane that best holds several fold axes (their S3 its pole); spread: the axes' rms distance
   from it. 0: fewer than 3 */
int  geo_hinge_surface(const dvec *axes, long n, dvec *pole, s32 *spread);

#endif
