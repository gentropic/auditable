/*
 * EXPR.C -- a condition over a dataset's rows, parsed once into a little tree
 * and then tested on every row: what `select` chooses rows by, and what GCS's
 * `where` will be (one grammar, one piece of code). Moved here whole from
 * SELECT.C; the grammar is in EXPR.H.
 */
#include <stdio.h>
#include <string.h>
#include "expr.h"

enum { F_TYPE = -1, F_A1 = -2, F_A2 = -3, F_LABEL = -4 };
enum { N_CMP, N_AND, N_OR, N_NOT };
enum { C_EQ, C_NE, C_LT, C_LE, C_GT, C_GE };
#define MAXN EXPR_MAXN
#define N (G_->n)
#define nn (G_->nn)
typedef expr_node node;
static expr_prog *G_;                    /* the program being made */
static const char *P;                    /* where the parse is */
static char *ERR;                        /* the error, as it is found */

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
    else if (f >= 0 && cols[f].type == CT_NUM && num_word(lit, &n->v)) {   /* inf, -inf: compared as numbers; nan: no */
        if (n->v == NOVAL) { sprintf(ERR, "nan equals nothing, itself included: %s = \"\" finds the empty cells", cols[f].name); return -1; }
        n->isnum = 1;
    }
    else if (f >= 0 && cols[f].type == CT_NUM) { if (!parse_num(lit, cols[f].dec, &n->v)) { sprintf(ERR, "%s is a number column", cols[f].name); return -1; } n->isnum = 1; }
    else if (f >= 0 && cols[f].type == CT_DATE) { if (!parse_date(lit, &n->v)) { sprintf(ERR, "%s is a date column (2007-03-14)", cols[f].name); return -1; } n->isnum = 1; }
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
static int eval(const expr_prog *g, int i, const row *w)
{
    const node *n = &g->n[i];
    s32 v;
    const char *t;
    switch (n->op) {
    case N_AND: return eval(g, n->a, w) && eval(g, n->b, w);
    case N_OR: return eval(g, n->a, w) || eval(g, n->b, w);
    case N_NOT: return !eval(g, n->a, w);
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
    if (v == NOVAL) return n->empty ? n->cmp == C_EQ : n->cmp == C_NE;   /* empty: NaN, unordered (IEEE: only != holds) */
    if (n->empty) return n->cmp == C_NE;
    return test(n->cmp, v < n->v ? -1 : v > n->v ? 1 : 0);         /* (inf and -inf at the range's ends: they order) */
}
int expr_compile(const char *s, expr_prog *g, char *err)
{
    err[0] = 0; ERR = err; P = s; G_ = g; nn = 0;
    g->root = expr();
    skip();
    if (g->root >= 0 && *P) { sprintf(err, "not understood from \"%.20s\"", P); g->root = -1; }
    if (g->root < 0) { if (!err[0]) strcpy(err, "not understood"); return 0; }
    return 1;
}
int expr_test(const expr_prog *g, const row *w) { return g->root >= 0 && eval(g, g->root, w); }
