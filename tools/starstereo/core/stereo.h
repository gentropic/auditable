/*
 * STEREO.H -- the STAR30 engine: orientations, projections, the
 * orientation tensor and its eigenvectors, density counts. Pure: no I/O, no
 * video, no floating point. Compiles for DOS (Watcom) and natively for tests.
 *
 * Directions are unit vectors in Q2.30, x = East, y = North, z = Up (the
 * lower hemisphere is z <= 0). Angles are Q16.16 degrees. Net coordinates are
 * Q2.30 with the primitive circle at radius 1, North up (+y).
 */
#ifndef STEREO_H
#define STEREO_H

#include "fixmath.h"

typedef struct { s32 e, n, u; } dvec;

#ifndef FIELD_EDITION
/* the view turned (STAR93's Rotate on the net): the net shows the sphere turned, st_vc the images of East, North and
   Up. st_project, st_inverse and st_gcircle work in the turned view, so whatever is drawn turns with it and a point
   read off the net is still a direction of the world; with st_hold set they don't: they take the
   view's own frame (a direction already turned into it, the mouse on the net while it is turned) */
extern int st_turned, st_hold;
extern dvec st_vc[3];
void st_to_view(const dvec *w, dvec *v);       /* the world -> the view */
void st_from_view(const dvec *v, dvec *w);     /* and back */
void st_view_reset(void);                      /* north up, the centre straight down */
void st_view_tidy(void);                       /* the three kept at right angles, unit (after turns added up) */
#endif

#define ST_EQUAL_AREA   0          /* Schmidt */
#define ST_EQUAL_ANGLE  1          /* Wulff */

#define ST_UNIFORM      0
#define ST_CLUSTER      1
#define ST_GIRDLE       2

typedef struct {
    s32  val[3];                   /* S1 >= S2 >= S3, Q2.30, they sum to 1 */
    dvec vec[3];                   /* their axes, lower hemisphere */
    int  shape;                    /* ST_CLUSTER / ST_GIRDLE / ST_UNIFORM */
} st_eigen;

/* attitudes <-> directions */
void st_line(s32 trend, s32 plunge, dvec *d);
void st_pole(s32 dipdir, s32 dip, dvec *d);          /* a plane's pole */
void st_lower(dvec *d);
void st_to_line(const dvec *d, s32 *trend, s32 *plunge);
void st_to_plane(const dvec *pole, s32 *dipdir, s32 *dip);
void st_unit(dvec *d);
s32  st_dot(const dvec *a, const dvec *b);
void st_cross(const dvec *a, const dvec *b, dvec *c);

/* the net */
void st_project(const dvec *d, int proj, s32 *x, s32 *y);
int  st_inverse(s32 x, s32 y, int proj, dvec *d);
int  st_gcircle(const dvec *pole, dvec *out, int n);          /* the plane, n points across its lower half */
int  st_scircle(const dvec *axis, s32 half, dvec *out, int n); /* a small circle, n points round */

/* statistics */
void st_tensor(const dvec *d, long n, s32 T[6]);               /* T00 T01 T02 T11 T12 T22 */
int  st_eigen3(const s32 T[6], st_eigen *E);
s32  st_woodcock(const st_eigen *E, int *inf);                 /* K = ln(S1/S2) / ln(S2/S3), Q16.16 */
void st_mean(const dvec *d, long n, dvec *mean, s32 *rbar);    /* the vector mean (lower hemisphere) */

/* density: counts in a cone round each node of a g x g grid over the net
   (bearing's densityGrid nodes); -1 off the net */
s32  st_kamb_cos(long n);                                      /* cos of the Kamb cone, 3 sigma */
s32  st_percent_cos(s32 pct);                                  /* cos of the cone of pct% (Q16.16) of the sphere */
void st_counts(const dvec *d, long n, int proj, int g, s32 cosc, long *counts);
void st_counts_row(const dvec *d, long n, int proj, int g, s32 cosc, int j, long *row);
#ifndef FIELD_EDITION
void st_counts_row_exp(const dvec *d, const s32 *q, long n, int proj, int g, s32 f, int fsh, int j, long *row);   /* sum exp(-f(1-|cos|)), 1/256ths; f Q16.16 >> fsh */
#endif
void st_counts_row_w(const dvec *d, const s32 *q, long n, int proj, int g, s32 cosc, int j, long *row);   /* weighted (not in 1.9) */
#ifndef FIELD_EDITION
/* the directions sorted into cells by where they point (a cube map, each in twice: as d and as -d), so that a node's
   count visits only the cells near it -- the same counts exactly, much sooner for a large dataset. Built for d, n
   (0 if too few to be worth it -- under st_bins_min -- or no memory: the rows then visit every direction, as always);
   the row functions use them while they are for the d and n given them. Free after */
extern long st_bins_min;
int  st_bins_build(const dvec *d, long n);
void st_bins_free(void);
/* one node's count, at any direction (a grid's node, or the lattice's: LATTICE.H), so that counts can run on several
   threads at once: vis is the caller's own scratch for the bins (st_bins_scratch, B.ncell longs, or null: no bins;
   free after). q null: one each; else weights, Q16.16, totalling n */
long *st_bins_scratch(void);
int  st_grid_node(int proj, int g, int i, int j, dvec *node);   /* the square grid's node (i, j), or 0 past the rim */
long st_count_cone(const dvec *d, const s32 *q, long n, const dvec *node, s32 cosc, long *vis);
long st_count_exp(const dvec *d, const s32 *q, long n, const dvec *node, s32 f, int fsh, long *vis);   /* 1/256ths */
#endif
s32  st_kamb_sigma(long count, long n);                        /* (count - E) / sd, Q16.16 */

/* "045.5" -> Q16.16 degrees; returns the characters read (0: no number) */
int  st_parse_deg(const char *s, s32 *out);

#endif
