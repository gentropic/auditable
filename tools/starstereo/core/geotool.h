/* GEOTOOL.H -- the geometry calculator, edition-free: typed inputs in, an answer and its drawing out (see GEOTOOL.C) */
#ifndef GEOTOOL_H
#define GEOTOOL_H

#include "geom.h"
#include "net.h"

typedef struct { const char *name, *in[3]; } geotool_op;   /* in[2] 0: two inputs */
extern const geotool_op GEOTOOL[];
#define NGEOTOOL 10

/* op on what was typed (in[0..2]; att_parse's forms, by `conv`; points as "east north height"). 0: input k (in *bad)
   wasn't understood (*want says what it should be); 1: out holds the answer, ov[0..*nov) what to draw */
int geotool_run(int op, const char *const in[3], int conv, char *out, overlay ov[4], int *nov, int *bad, const char **want);

#endif
