/* OCDATA.H -- oriented core over a dataset: a downhole survey, and the logged angles made a new layer (see OCDATA.C) */
#ifndef OCDATA_H
#define OCDATA_H

#include "ocore.h"
#include "data.h"

/* ---- the downhole survey: stations (hole, depth, azimuth, dip) read from a file ---- */
int  sv_load(const char *path, char *msg);           /* 0: refused (msg says why); the old survey kept */
void sv_clear(void);
long sv_stations(void);                              /* how many are loaded */
int  sv_holes(void);                                 /* ... in how many holes */
int  sv_down_negative(void);                         /* the file's dips: 1 when down is negative (-60) */
/* the hole's direction at a depth (in hundredths, as parse_num with 2 decimals reads it): 0 if the hole isn't
   in the survey. Between stations the direction turns evenly (minimum curvature's tangent); above the first
   and below the last, it holds */
int  sv_at(const char *hole, s32 depth100, s32 *azi, s32 *plunge);

/* ---- what to convert, and how ---- */
typedef struct {
    int alpha, beta, gamma;          /* the active dataset's columns (gamma -1: none) */
    int lines;                       /* 0: the planes; 1: the lines on them (rows with a gamma) */
    int ref;                         /* OC_BOTTOM / OC_TOP */
    int src;                         /* where each row's hole direction comes from: */
#define OC_CONST   0                 /*   one straight hole: azi, plunge below (plunge down positive) */
#define OC_COLS    1                 /*   two columns of the row: hazi, hdip */
#define OC_SURVEY  2                 /*   the survey, by the row's hole and depth columns */
    s32 azi, plunge;
    int hazi, hdip;
    int hole, depth;
} oc_spec;

/* the converted rows as a new layer (the source's other columns carried along), made active; the rows made,
   -1 no room for another dataset. msg: what was made and what was left out, and why */
long oc_to_layer(const oc_spec *sp, const char *name, char *msg);

#endif
