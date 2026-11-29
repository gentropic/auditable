/*
 * SELECT.C -- choosing rows (see SELECT.H). Integer only, as the rest: the
 * cone and the band compare cosines in Q2.30, and an expression's numbers are
 * read once into the units of the field they are compared with.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "select.h"
#include "expr.h"
#include "edit.h"
#include "doc.h"

static void mark(long i, int hit, int mode)
{
    if (mode == SEL_SET) { if (hit) rows[i].flags |= ROW_SEL; else rows[i].flags &= (unsigned char)~ROW_SEL; }
    else if (hit) { if (mode == SEL_ADD) rows[i].flags |= ROW_SEL; else rows[i].flags &= (unsigned char)~ROW_SEL; }
}
long sel_count(void) { long i, k = 0; for (i = 0; i < nrows; i++) if (rows[i].flags & ROW_SEL) k++; return k; }
void sel_all(void) { long i; for (i = 0; i < nrows; i++) rows[i].flags |= ROW_SEL; }
void sel_none(void) { long i; for (i = 0; i < nrows; i++) rows[i].flags &= (unsigned char)~ROW_SEL; }
void sel_invert(void) { long i; for (i = 0; i < nrows; i++) rows[i].flags ^= ROW_SEL; }

static s32 sabs32(s32 v) { return v < 0 ? -v : v; }
long sel_cone(const dvec *axis, s32 half, int mode)
{
    s32 c, s;
    long i;
    cordic_rot(half, &c, &s);
    for (i = 0; i < nrows; i++) mark(i, data_valid(&rows[i]) && sabs32(st_dot(&rows[i].d, axis)) >= c, mode);
    return sel_count();
}
long sel_band(const dvec *pole, s32 half, int mode)
{
    s32 c, s;
    long i;
    cordic_rot(half, &c, &s);
    for (i = 0; i < nrows; i++) mark(i, data_valid(&rows[i]) && sabs32(st_dot(&rows[i].d, pole)) <= s, mode);
    return sel_count();
}

/* inside a polygon: the crossings of a ray to the right (even-odd) */
static int inside(int px, int py, const int *x, const int *y, int n)
{
    int i, j, in = 0;
    for (i = 0, j = n - 1; i < n; j = i++)
        if ((y[i] > py) != (y[j] > py) && px < (long)(x[j] - x[i]) * (py - y[i]) / (y[j] - y[i]) + x[i]) in = !in;
    return in;
}
long sel_lasso(const canvas *c, const int *x, const int *y, int n, int mode)
{
    long i;
    int px, py;
    if (n < 3) return sel_count();
    for (i = 0; i < nrows; i++) {
        if (!data_valid(&rows[i])) { if (mode == SEL_SET) mark(i, 0, mode); continue; }
        net_dot(c, &rows[i].d, &px, &py);
        mark(i, inside(px, py, x, y, n), mode);
    }
    return sel_count();
}
long sel_pick(const canvas *c, int x, int y, int r, int mode)
{
    long i, best = -1, bd = (long)r * r + 1, d;
    int px, py;
    for (i = 0; i < nrows; i++) {
        if (!data_valid(&rows[i])) continue;
        net_dot(c, &rows[i].d, &px, &py);
        d = (long)(px - x) * (px - x) + (long)(py - y) * (py - y);
        if (d < bd) { bd = d; best = i; }
    }
    if (mode == SEL_SET) { sel_none(); if (best >= 0) rows[best].flags |= ROW_SEL; }
    else if (best >= 0) mark(best, 1, mode);
    return best;
}

/* ---- an expression: compiled once (EXPR.C), tested on every row ---- */
int sel_expr(const char *s, int mode, long *count, char *err)
{
    static expr_prog g;
    long i;
    if (!expr_compile(s, &g, err)) return 0;
    for (i = 0; i < nrows; i++) mark(i, expr_test(&g, &rows[i]), mode);
    if (count) *count = sel_count();
    return 1;
}

/* ---- what is done with a selection ---- */
/* the selected rows, one undo step */
long sel_delete(void)
{
    long i, k = sel_count();
    char what[40];
    if (!k) return 0;
    sprintf(what, k == 1 ? "delete %ld row" : "delete %ld rows", k);
    ed_begin(what);
    for (i = nrows - 1; i >= 0; i--) if (rows[i].flags & ROW_SEL) ed_delete(i);
    ed_end();
    return k;
}
/* the selected rows copied into a new dataset (with their columns), its layer on top and active */
long sel_to_layer(const char *name)
{
    held_row *h;
    coldef *cd = 0;
    long i, k = sel_count(), j = 0, made;
    int nc = ncols;
    if (!k) return 0;
    if (!(h = (held_row *)calloc((size_t)k, sizeof *h))) return -1;
    if (nc && !(cd = (coldef *)malloc(nc * sizeof *cd))) { free(h); return -1; }
    if (nc) memcpy(cd, cols, nc * sizeof *cd);
    for (i = 0; i < nrows; i++)                          /* held as values and text: the source goes out of reach next */
        if (rows[i].flags & ROW_SEL) held_take(&h[j++], &rows[i], nc);
    made = doc_from_held(name, h, j, cd, nc);            /* (-1: no room for another dataset) */
    held_free(h, j, nc);
    free(h); free(cd);
    return made;
}
