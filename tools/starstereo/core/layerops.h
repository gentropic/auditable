/* LAYEROPS.H -- whole-dataset operations that make a new layer (see LAYEROPS.C) */
#ifndef LAYEROPS_H
#define LAYEROPS_H

#include "geom.h"

enum { ROT_AXIS, ROT_UNTILT, ROT_LEVEL, ROT_DECL };
typedef struct {
    int mode;
    dvec axis;                     /* ROT_AXIS: about it (a line); ROT_LEVEL: the axis made horizontal */
    s32  angle;                    /* ROT_AXIS: right-handed degrees; ROT_DECL: the declination, east positive */
    s32  dd, dip;                  /* ROT_UNTILT: the bedding */
} rot_spec;

/* the active dataset, every row turned, as a new layer (columns carried; the history line extended with the step);
   the rows made, -1 no room */
long rot_to_layer(const rot_spec *r, const char *name, char *msg);
void rot_describe(const rot_spec *r, char *s);   /* "untilted by 090/30" */

#endif
