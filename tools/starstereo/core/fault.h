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

#endif
