/* LATTICE.H -- counting on the sphere: a Fibonacci lattice over the lower hemisphere, and its triangles (LATTICE.C).
   The square grid (40 x 40 nodes over the projected net) crowds its nodes where the projection squeezes the sphere,
   leaves the rim to whatever node falls near it, and has to be counted again for each projection. The lattice
   spreads its nodes evenly over the hemisphere itself -- node k at radius sqrt((k + 1/2) / n) in the equal-area disc,
   turned by the golden angle each time (a sunflower; Vogel 1979) -- puts a ring of them on the rim, and is the same
   whichever projection draws it: the counts are made once, and the projection only moves the points. Its triangles
   (Delaunay, in the equal-area disc, made once for a size, exactly, in integers) carry the contours. */
#ifndef LATTICE_H
#define LATTICE_H

#include "stereo.h"

#define LAT_DEFAULT 3000                   /* a new document's lattice: about 3 degrees between nodes */
#define LAT_MIN     500
#define LAT_MAX     16000
#define LAT_NODES_MAX (LAT_MAX + 460)      /* with its rim (2 sqrt(pi n) nodes, at most 449) */

int  lat_build(int n);                     /* the lattice of n nodes inside the rim (and the rim), made once for n: its
                                              nodes, rim included; 0 if there is no memory for it */
long lat_count(void);                      /* the lattice built: its nodes, rim included */
void lat_disc(long k, s32 *x, s32 *y);     /* node k in the equal-area disc, Q2.30 (the rim's at radius 1) */
int  lat_dir(long k, dvec *d);             /* node k's direction in the world (the lower hemisphere), however the view
                                              is turned: counted there, the counts are the same in any view */
long lat_inner(void);                      /* the nodes inside the rim (0 .. lat_inner()-1; the rim after them) */
int  lat_rim(void);                        /* the rim's nodes: even -- node k's opposite is the rim node m/2 on */
long lat_ntri(void);                       /* its triangles: 3 node indices each, counterclockwise in the disc */
const long *lat_tris(void);

#endif
