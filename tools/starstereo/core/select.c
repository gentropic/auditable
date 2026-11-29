/*
 * SELECT.C -- choosing rows (see SELECT.H). Integer only, as the rest: the
 * cone and the band compare cosines in Q2.30, and an expression's numbers are
 * read once into the units of the field they are compared with.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "select.h"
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

/* ---- expressions: parsed once into a little tree, then run on every row ---- */
#define MAXN 48
enum { F_TYPE = -1, F_A1 = -2, F_A2 = -3, F_LABEL = -4 };
enum { N_CMP, N_AND, N_OR, N_NOT };
enum { C_EQ, C_NE, C_LT, C_LE, C_GT, C_GE };
typedef struct {
    char op, cmp;
    int a, b;                            /* children (and, or: both; not: a) */
    int field;
    int isnum, empty;                    /* the literal: a number in the field's units (v), or text (t); "" */
    s32 v;
    char t[32];
} node;
static node N[MAXN];
static int nn;
static const char *P;                    /* where the parse is */
static char *ERR;                          /* the error, as it is found */

static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static void skip(void) { while (*P == ' ' || *P == '\t') P++; }
static int word(const char *w)          /* the word w here (whole, any case)? then past it */
{
    int k = 0;
    skip();
    while (w[k] && up(P[k]) == up(w[k])) k++;
    if (w[k]) return 0;
    if ((P[k] >= 'a' && P[k] <= 'z') || (P[k] >= 'A' && P[k] <= 'Z') || (P[k] >= '0' && P[k] <= '9') || P[k] == '_') return 0;
    P += k;
    return 1;
}
static int fail(const char *why) { if (!ERR[0]) strcpy(ERR, why); return -1; }
static int newnode(int op) { if (nn >= MAXN) return fail("the expression is too long"); memset(&N[nn], 0, sizeof N[nn]); N[nn].op = (char)op; return nn++; }
static int ncmp(const char *a, const char *b)            /* compare, regardless of case */
{
    while (*a && up(*a) == up(*b)) { a++; b++; }
    return up((unsigned char)*a) - up((unsigned char)*b);
}

static int expr(void);
static int field_of(const char *name)
{
    int c;
    if (lower_eq(name, "type") || lower_eq(name, "kind")) return F_TYPE;
    if (lower_eq(name, "dipdir") || lower_eq(name, "dd") || lower_eq(name, "trend") || lower_eq(name, "azimuth") || lower_eq(name, "dip_dir")) return F_A1;
    if (lower_eq(name, "dip") || lower_eq(name, "plunge")) return F_A2;
    if (lower_eq(name, "label")) return F_LABEL;
    for (c = 0; c < ncols; c++) if (lower_eq(name, cols[c].name)) return c;
    return -100;
}
static int compare(void)
{
    char name[CNAME + 2], lit[32];
    int k = 0, i, f;
    node *n;
    skip();
    if (*P == '[') { P++; while (*P && *P != ']' && k < CNAME) name[k++] = *P++; if (*P != ']') return fail("a [name] isn't closed"); P++; }
    else while ((*P >= 'a' && *P <= 'z') || (*P >= 'A' && *P <= 'Z') || (*P >= '0' && *P <= '9') || *P == '_') { if (k < CNAME) name[k++] = *P; P++; }
    name[k] = 0;
    if (!k) return fail("a field name was expected");
    if ((f = field_of(name)) == -100) { sprintf(ERR, "no column \"%s\"", name); return -1; }
    if ((i = newnode(N_CMP)) < 0) return -1;
    n = &N[i];
    n->field = f;
    skip();
    if (P[0] == '=' && P[1] == '=') { n->cmp = C_EQ; P += 2; }
    else if (P[0] == '!' && P[1] == '=') { n->cmp = C_NE; P += 2; }
    else if (P[0] == '<' && P[1] == '>') { n->cmp = C_NE; P += 2; }
    else if (P[0] == '<' && P[1] == '=') { n->cmp = C_LE; P += 2; }
    else if (P[0] == '>' && P[1] == '=') { n->cmp = C_GE; P += 2; }
    else if (*P == '=') { n->cmp = C_EQ; P++; }
    else if (*P == '<') { n->cmp = C_LT; P++; }
    else if (*P == '>') { n->cmp = C_GT; P++; }
    else return fail("a comparison (= != < <= > >=) was expected");
    skip();
    k = 0;
    if (*P == '"' || *P == '\'') { char q = *P++; while (*P && *P != q && k < 31) lit[k++] = *P++; if (*P != q) return fail("a quote isn't closed"); P++; }
    else while (*P && *P != ' ' && *P != ')' && *P != '\t' && k < 31) lit[k++] = *P++;
    lit[k] = 0;
    strcpy(n->t, lit);
    n->empty = !k;
    if (n->empty) { if (n->cmp != C_EQ && n->cmp != C_NE) return fail("an empty value goes with = or != only"); return i; }
    /* the literal in the field's own units */
    if (f == F_A1 || f == F_A2) { int m = st_parse_deg(lit, &n->v); if (!m || lit[m]) return fail("an angle was expected"); n->isnum = 1; }
    else if (f >= 0 && cols[f].type == CT_NUM) { if (!parse_num(lit, cols[f].dec, &n->v)) { sprintf(ERR, "%s is a number column", cols[f].name); return -1; } n->isnum = 1; }
    else if (f >= 0 && cols[f].type == CT_DATE) { if (!parse_date(lit, &n->v)) { sprintf(ERR, "%s is a date column (2026-11-28)", cols[f].name); return -1; } n->isnum = 1; }
    else if (f == F_TYPE) {
        if (n->cmp != C_EQ && n->cmp != C_NE) return fail("type is = or != plane / line");
        if (lower_eq(lit, "plane") || lower_eq(lit, "p")) n->v = 0; else if (lower_eq(lit, "line") || lower_eq(lit, "l")) n->v = 1;
        else return fail("type is plane or line");
        n->isnum = 1;
    }
    return i;
}
static int factor(void)
{
    int i, a;
    skip();
    if (word("not")) { if ((a = factor()) < 0 || (i = newnode(N_NOT)) < 0) return -1; N[i].a = a; return i; }
    if (*P == '(') { P++; if ((a = expr()) < 0) return -1; skip(); if (*P != ')') return fail("a ( isn't closed"); P++; return a; }
    return compare();
}
static int term(void)
{
    int a = factor(), b, i;
    while (a >= 0 && word("and")) { if ((b = factor()) < 0 || (i = newnode(N_AND)) < 0) return -1; N[i].a = a; N[i].b = b; a = i; }
    return a;
}
static int expr(void)
{
    int a = term(), b, i;
    while (a >= 0 && word("or")) { if ((b = term()) < 0 || (i = newnode(N_OR)) < 0) return -1; N[i].a = a; N[i].b = b; a = i; }
    return a;
}
static int test(int c, long d) { return c == C_EQ ? d == 0 : c == C_NE ? d != 0 : c == C_LT ? d < 0 : c == C_LE ? d <= 0 : c == C_GT ? d > 0 : d >= 0; }
static int eval(int i, const row *w)
{
    const node *n = &N[i];
    s32 v;
    const char *t;
    switch (n->op) {
    case N_AND: return eval(n->a, w) && eval(n->b, w);
    case N_OR: return eval(n->a, w) || eval(n->b, w);
    case N_NOT: return !eval(n->a, w);
    }
    /* a comparison: the row's value, empty or not */
    if (n->field == F_TYPE) return test(n->cmp, (long)w->kind - n->v);
    if (n->field == F_LABEL || (n->field >= 0 && cols[n->field].type == CT_TEXT)) {
        t = n->field == F_LABEL ? w->label : w->x[n->field].s;
        if (!t || !t[0]) return n->empty ? n->cmp == C_EQ : 0;
        if (n->empty) return n->cmp == C_NE;
        return test(n->cmp, ncmp(t, n->t));
    }
    v = n->field == F_A1 ? w->a1 : n->field == F_A2 ? w->a2 : w->x[n->field].v;
    if (v == NOVAL) return n->empty ? n->cmp == C_EQ : 0;
    if (n->empty) return n->cmp == C_NE;
    return test(n->cmp, v < n->v ? -1 : v > n->v ? 1 : 0);
}
int sel_expr(const char *s, int mode, long *count, char *err)
{
    int root;
    long i;
    err[0] = 0; ERR = err; P = s; nn = 0;
    root = expr();
    skip();
    if (root >= 0 && *P) { sprintf(err, "not understood from \"%.20s\"", P); root = -1; }
    if (root < 0) { if (!err[0]) strcpy(err, "not understood"); return 0; }
    for (i = 0; i < nrows; i++) mark(i, eval(root, &rows[i]), mode);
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
    typedef struct { char kind; s32 a1, a2; char label[LBL]; char **cells; } held;
    held *h;
    coldef *cd = 0;
    long i, k = sel_count(), nh = k, j = 0, made;
    int c, nc = ncols;
    char t[256];
    if (!k) return 0;
    if (!(h = (held *)calloc((size_t)k, sizeof *h))) return -1;
    if (nc && !(cd = (coldef *)malloc(nc * sizeof *cd))) { free(h); return -1; }
    if (nc) memcpy(cd, cols, nc * sizeof *cd);
    for (i = 0; i < nrows; i++) {                        /* held as values and text: the source goes out of reach next */
        if (!(rows[i].flags & ROW_SEL)) continue;
        h[j].kind = rows[i].kind; h[j].a1 = rows[i].a1; h[j].a2 = rows[i].a2;
        memcpy(h[j].label, rows[i].label, LBL);
        if (nc && (h[j].cells = (char **)calloc((size_t)nc, sizeof(char *))) != 0)
            for (c = 0; c < nc; c++) { cell_text(t, sizeof t, &rows[i], c); if (t[0] && (h[j].cells[c] = (char *)malloc(strlen(t) + 1)) != 0) strcpy(h[j].cells[c], t); }
        j++;
    }
    made = -1;                                           /* (-1: no room for another dataset) */
    if (doc_new(name)) {
        for (c = 0; c < nc; c++) col_add(c, cd[c].name, cd[c].type, cd[c].dec);
        for (made = 0; made < nh; made++) {
            long r = data_insert(nrows - 1, h[made].kind);
            if (r < 0) break;
            memcpy(rows[r].label, h[made].label, LBL);
            data_set(r, h[made].a1, h[made].a2);
            if (h[made].cells) for (c = 0; c < nc; c++) if (h[made].cells[c]) cell_put(&rows[r], c, h[made].cells[c]);
        }
        changed = 1;
        data_refresh();
    }
    for (j = 0; j < nh; j++) if (h[j].cells) { for (c = 0; c < nc; c++) free(h[j].cells[c]); free(h[j].cells); }
    free(h); free(cd);
    return made;
}
