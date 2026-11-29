/* OCORE.H -- oriented drill core: alpha, beta (and gamma) to a direction (see OCORE.C) */
#ifndef OCORE_H
#define OCORE_H

#include "stereo.h"

#define OC_BOTTOM  0               /* beta from the bottom-of-hole line (the usual mark) */
#define OC_TOP     1               /* beta from the top-of-hole line */

/* the hole's direction where the measurement was taken: azimuth, plunge (Q16.16 degrees, down positive,
   an upward hole negative) */
/* a plane's pole (lower hemisphere) from alpha (0..90) and beta (0..360); 0 if alpha or beta are out of range */
int oc_plane(s32 azi, s32 plunge, s32 alpha, s32 beta, int ref, dvec *pole);
/* a line on that plane, gamma degrees from the downhole end of the ellipse's long axis, clockwise as seen
   from the downhole side (negative: anticlockwise); lower hemisphere */
int oc_line(s32 azi, s32 plunge, s32 alpha, s32 beta, s32 gamma, int ref, dvec *line);

#endif
