/*
 * ENTRY.H -- an attitude as it is typed: the one place StarStereo reads one
 * (the tables of both editions use it). Understood, besides a plain pair read
 * by the dataset's convention:
 *
 *   135/30SW      a strike with its dip's quadrant (settles which side)
 *   N45E 30SE     a quadrant-bearing strike, and the dip's quadrant
 *   30->045       plunge -> trend: a line (also 30>045, and UTF-8's arrow)
 *   S30E/20       a quadrant-bearing trend, for a line
 *
 * Separators: / space ; tab -- and a comma when there is no other separator
 * (with one, a comma is a decimal comma: 45,5/30). Nothing is guessed: a dip
 * over 90, an azimuth over 360, a quadrant that doesn't pick a side: refused.
 */
#ifndef ENTRY_H
#define ENTRY_H

#include "fixmath.h"

enum { CONV_DIPDIR, CONV_RHR };          /* a plain pair: dip direction/dip, or strike (right-hand rule)/dip */

/* kind: the row's (0 plane, 1 line); what is typed may say otherwise (an arrow is a line; a strike with a dip
   quadrant is a plane). Out: the kind, then dip direction/dip or trend/plunge (Q16.16). 1: understood */
int att_parse(const char *s, int conv, int kind, int *kind_out, s32 *a1, s32 *a2);

#endif
