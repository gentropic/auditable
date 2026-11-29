/*
 * SELECT.H -- choosing rows: the flag ROW_SEL on the active dataset's rows, set
 * by a cone round a direction, a band along a plane, a lasso drawn on the net,
 * a click on a point, or an expression over the columns:
 *
 *     dip > 60 and set = 2
 *     type = line or label = "fault 3"
 *     not (dipdir >= 90 and dipdir < 180)
 *     [depth m] <= 12.5 and date >= 2026-11-01
 *
 * Fields: type (plane / line), dipdir (dd, trend, azimuth), dip (plunge), label,
 * and the dataset's own columns by name ([brackets] for names with spaces).
 * Comparisons = != < <= > >=; and, or, not, ( ). An empty cell matches only
 * `= ""`. Text compares without regard to case.
 *
 * Each choice replaces the selection, adds to it, or takes from it. The
 * selection is how a dataset is looked at, not its data: it isn't undone.
 */
#ifndef SELECT_H
#define SELECT_H

#include "net.h"

enum { SEL_SET, SEL_ADD, SEL_SUB };      /* replace / add (Shift) / take away (Ctrl) */

long sel_count(void);
void sel_all(void);
void sel_none(void);
void sel_invert(void);
/* the rows (with an attitude) whose direction -- a plane's pole, or the line -- is within `half` degrees (Q16.16)
   of the axis, either way along it; or within `half` of the plane whose pole is given. Returns how many now */
long sel_cone(const dvec *axis, s32 half, int mode);
long sel_band(const dvec *pole, s32 half, int mode);
/* the rows whose point, as canvas c draws it, falls inside the polygon x[], y[] (n corners) */
long sel_lasso(const canvas *c, const int *x, const int *y, int n, int mode);
/* the row whose point is nearest (x, y), within r pixels: its index, or -1. SEL_SET toggles it alone in */
long sel_pick(const canvas *c, int x, int y, int r, int mode);
/* an expression: 1 (and *count, the selection now) or 0 and why, in err */
int  sel_expr(const char *expr, int mode, long *count, char *err);

/* what is done with it (these need core/edit.c and core/doc.c) */
long sel_delete(void);                   /* the selected rows, as one undo step; how many */
long sel_to_layer(const char *name);     /* copied into a new dataset + layer, which becomes active; rows made, -1: no room */

#endif
