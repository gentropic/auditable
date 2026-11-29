/* EXPR.H -- a condition over the active dataset's rows (see EXPR.C):

       dip > 60 and set = 2
       type = line or label = "fault 3"
       not (dipdir >= 90 and dipdir < 180)
       [depth m] <= 12.5 and date >= 2026-11-01

   Fields: type (plane / line), dipdir (dd, trend, azimuth), dip (plunge), label, and the dataset's own columns by
   name ([brackets] for names with spaces). Comparisons = != <> < <= > >=; and, or, not, ( ). An empty cell matches
   only `= ""`. Text compares without regard to case. A literal is read in its field's own units: an angle, a number
   in the column's decimals, a date, plane or line. */
#ifndef EXPR_H
#define EXPR_H

#include "data.h"

#define EXPR_MAXN 48
typedef struct {
    char op, cmp;
    int a, b;                            /* children (and, or: both; not: a) */
    int field;
    int isnum, empty;                    /* the literal: a number in the field's units (v), or text (t); "" */
    s32 v;
    char t[32];
} expr_node;
typedef struct { expr_node n[EXPR_MAXN]; int nn, root; } expr_prog;

/* compiled against the active dataset's columns: 1, or 0 and why in err (holds 100) */
int  expr_compile(const char *s, expr_prog *g, char *err);
/* does the row meet it? (the dataset it was compiled against) */
int  expr_test(const expr_prog *g, const row *w);

#endif
