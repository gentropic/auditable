/*
 * KIN.H -- kinematic analysis of a rock slope: which of the active dataset's planes, and which lines where two of
 * them meet, could slide or topple out of a slope face (Markland 1972; Hoek & Bray 1981; Goodman 1976 for flexural
 * toppling; Wyllie & Mah 2004 for the zones as Dips draws them).
 *
 *   planar sliding     a plane whose dip vector daylights (plunges less steeply than the face does in that
 *                      direction), plunges more steeply than the friction angle phi, and -- unless no lateral limits
 *                      are asked for -- dips within +/-lat of the face's dip direction. Tested on the pole: the
 *                      zone drawn is where such poles plot.
 *   wedge sliding      a line where two planes meet that daylights and plunges more steeply than phi: the
 *                      primary zone (the crescent between the face's great circle and the friction circle). The
 *                      secondary zone: daylighting, no steeper than phi, but steeper than a plane dipping phi
 *                      toward the face -- such a wedge slides on one of its planes. No lateral limits.
 *   flexural toppling  a plane dipping INTO the slope, its pole within +/-tlat (30) of the face's dip direction and less
 *                      steep than the slip limit plane (dipping face dip - phi toward the face): its layers can
 *                      slip on one another and rotate out. Needs face dip > phi.
 * (Direct toppling -- Hudson & Harrison 1997 -- is not here yet: its zones are kept back until they can be checked
 * against the source, not guessed.)
 *
 * Every test is a dot product with a plane's upward normal -- "plots outside the great circle" is "positive dot
 * with its upward normal" -- so the answer doesn't depend on the projection, and needs no trigonometry per point.
 * Vectors as everywhere (STEREO.H): east, north, up; Q2.30; poles and lines in the lower hemisphere.
 */
#ifndef KIN_H
#define KIN_H

#include "data.h"

enum { KM_OFF, KM_PLANAR, KM_WEDGE, KM_TOPPLE };          /* the mode drawn on the net */

typedef struct {
    s32 dd, dip;                         /* the slope face: dip direction, dip (Q16.16 degrees) */
    s32 phi;                             /* the friction angle */
    s32 lat;                             /* the lateral limits, +/- degrees about the face's dip direction: planar sliding */
    s32 tlat;                            /* ... flexural toppling's (Goodman: wider, 30; 0 taken as 30) */
    int nolim;                           /* planar sliding without lateral limits (the whole daylight envelope) */
} kin_spec;

#define KIN_MAXPAIRS 50000L              /* every pair of planes is a possible wedge: past this, ask for set means */
#define KIN_MAXX     2000                /* the critical intersections kept, to draw */

typedef struct {
    kin_spec s;
    long planes;                         /* the planes tested (the dataset's plane rows) */
    long planar, topple;                 /* ... critical for planar sliding, flexural toppling */
    long pairs, wedge1, wedge2;          /* the intersections tested; in the primary zone; in the secondary only */
    /* the geometry, from the spec (kin_setup): */
    dvec nf, nphi, nslip;                /* upward normals: the face, the plane dipping phi toward it, the slip limit plane */
    s32 ae, an;                          /* the face's dip direction, horizontal (unit) */
    s32 sinphi, coslat, coslatt;         /* (coslatt: toppling's limits) */
    int topple_ok;                       /* face dip > phi */
    dvec *x;                             /* the critical intersections kept, to draw (malloc'd: kin_free) */
    char *xz;                            /* ... their zones: 1 primary, 2 secondary */
    int  nx;
} kin_result;


void kin_setup(kin_result *k, const kin_spec *s);
/* where a direction plots, for mode: 0 no zone, 1 the critical (primary) zone, 2 the secondary. d: a pole (planar
   sliding, flexural toppling) or a line (wedge sliding), lower hemisphere */
int  kin_zone(const kin_result *k, int mode, const dvec *d);
/* the active dataset analysed: the counts, the critical intersections kept (r->x, up to KIN_MAXX), and a text column
   "kinematic" holding each plane's modes ("planar", "toppling", "wedge" -- in a critical wedge -- "wedge2" -- only
   secondary ones). 1 done (kin_free the result after); 0 refused (err says why) */
int  kin_analyse(const kin_spec *s, kin_result *r, char *err);
void kin_free(kin_result *r);

#endif
