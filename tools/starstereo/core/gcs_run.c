/* GCS_RUN.C -- running a GCS script (GCS.H): its tree walked, statement by statement. Variables are made by their first
   assignment, local inside a sub or a function (which read the script's own as well); lists, records and tables are
   shared until one is changed; every error stops the script with where it happened and why, the layers put back. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "gcsi.h"
#include "fileio.h"
#include "result.h"

gcs_host gcsh;
grun *GR;
static grun RUN;

/* ---- errors ---- */
const char *gx_where_file(const gnode *at) { return at && at->file ? at->file : GR && GR->top ? GR->top->file : "?"; }
void gx_error(const gnode *at, const char *fmt, ...)
{
    char m[400];
    va_list ap;
    int k = 0;
    va_start(ap, fmt); vsprintf(m, fmt, ap); va_end(ap);
    if (!GR) { if (gcsh.print) gcsh.print(m); exit(1); }
    if (at) {
        gscript *g;
        int col = at->col, cells = at->col;
        for (g = GR->scripts; g; g = g->next) if (g->file == at->file) break;
        if (g && at->line < g->nlines) col = gx_col(g->lines[at->line], at->col, &cells);
        k = sprintf(GR->err, "%.60s line %d, col %d: %.300s\n", gx_where_file(at), at->line + 1, col + 1, m);
        if (g && at->line < g->nlines && (int)strlen(g->lines[at->line]) + cells + 8 < GR->errsz - k) {
            int c = cells;
            k += sprintf(GR->err + k, "  %s\n  ", g->lines[at->line]);
            while (c-- > 0) GR->err[k++] = ' ';
            GR->err[k++] = '^'; GR->err[k] = 0;
        }
    } else sprintf(GR->err, "%.60s: %.300s", gx_where_file(0), m);
    GR->code = 1;
    longjmp(GR->jb, 1);
}
/* ---- the special values' flags (GCS 1): an operation on numbers that leaves them gives the standard's inf or nan
   and carries on, the flag counted with its first line, and a warning when the run ends -- or, strict, an error at
   the line, as before ---- */
int gcs_strict = 0;
void gx_dec(const gnode *at, int code, const char *what)
{
    int i;
    if (code == DEC_OK) return;
    if (code == DEC_BIG) gx_error(at, "too large to say which whole number it is");
    if (GR->strict) {
        if (code == DEC_DIVZERO) gx_error(at, "division by zero (strict)");
        if (code == DEC_OVERFLOW) gx_error(at, "a number past 9.999999999999999e384: too large (strict)");
        gx_error(at, "%s: no number is the answer (strict)", what);
    }
    i = code == DEC_DOMAIN ? 0 : code == DEC_DIVZERO ? 1 : 2;
    if (!GR->fl[i]++) {
        char w[100];
        sprintf(w, i ? "%.80s" : "%.70s: no number is the answer", what);   /* (invalid: what was asked, and that) */
        if (at && at->file != GR->top->file) sprintf(GR->flwhere[i], "%.30s line %d: %.70s", at->file, at->line + 1, w);
        else if (at) sprintf(GR->flwhere[i], "line %d: %.100s", at->line + 1, w);
        else sprintf(GR->flwhere[i], "%.110s", w);
    }
}
/* the warnings, as the run ends without an error: how many of each, and the first */
static void flag_warnings(void)
{
    static const char *const W[3] = { "not a number (nan)", "a division by zero (inf)", "too large (inf)" };
    static const char *const WS[3] = { "were not numbers (nan)", "were divisions by zero (inf)", "were too large (inf)" };
    char m[260];
    int i;
    for (i = 0; i < 3; i++) {
        if (!GR->fl[i]) continue;
        if (GR->fl[i] == 1) sprintf(m, "warning: 1 result was %s, at %s", W[i], GR->flwhere[i]);
        else sprintf(m, "warning: %ld results %s, the first at %s", GR->fl[i], WS[i], GR->flwhere[i]);
        if (gcsh.print) gcsh.print(m);
    }
}
static const char *opwhat(int op, int code)
{
    if (code == DEC_DIVZERO) return "division by zero";
    if (code == DEC_OVERFLOW) return "a number past 9.999999999999999e384";
    switch (op) {
    case O_DIV: return "0 / 0";
    case O_MOD: return "a number mod 0, or inf mod a number";
    case O_IDIV: return "0 div 0, or inf div a number";
    case O_POW: return "a power with no answer (0 ^ 0, a negative number to a power that isn't whole)";
    case O_MUL: return "0 * inf";
    default: return "inf - inf";
    }
}
void gx_need(const gnode *at, const gval *v, int t, const char *what)
{
    static const char *const T[] = { "nothing", "a number", "a text", "true or false", "a plane", "a line", "a list", "a record", "a table" };
    if (v->t != t) {
        /* what: a thing ("a whole number": "... is needed here") or already a sentence ("plane_of takes a line": ", not") */
        const char *w = what ? what : T[t], *need = strstr(w, " takes ") ? "" : " is needed here";
        if (v->t == T_NOTHING) gx_error(at, "%s%s, and this is nothing (a function with no answer, or an empty cell?)", w, need);
        gx_error(at, "%s%s, not %s", w, need, gv_type(v));
    }
}
int gx_whole(const gnode *at, const gval *v, long *out)
{
    gx_need(at, v, T_NUM, "a whole number");
    if (!dec_whole(&v->u.n, out)) { char t[DEC_TEXT]; dec_text(&v->u.n, t); gx_error(at, "a whole number is needed here, not %s", t); }
    return 1;
}

/* ---- variables ---- */
static gval *var_in(gframe *f, const char *name)
{
    int i;
    for (i = 0; i < f->n; i++) if (name_eq(f->v[i].name, name)) return &f->v[i].v;
    return 0;
}
static gval *var_find(const char *name)
{
    gval *v = var_in(GR->fr, name);
    if (!v && GR->fr != &GR->glob) v = var_in(&GR->glob, name);
    return v;
}
static gval *var_make(const char *name)            /* in the current frame (a local in a sub or function) */
{
    gframe *f = GR->fr;
    gval *v = var_in(f, name);
    if (v) return v;
    if (f->n == f->cap) { f->cap = f->cap ? f->cap * 2 : 16; f->v = (gvar *)realloc(f->v, sizeof(gvar) * (size_t)f->cap); if (!f->v) gx_error(0, "out of memory"); }
    f->v[f->n].name = name; f->v[f->n].v = G_NOTHING;
    return &f->v[f->n++].v;
}
static void frame_free(gframe *f) { int i; for (i = 0; i < f->n; i++) gv_drop(&f->v[i].v); free(f->v); f->v = 0; f->n = f->cap = 0; }

/* ---- arithmetic ---- */
static void numop(const gnode *at, int op, const dec *a, const dec *b, dec *r)
{
    int s = DEC_OK;
    switch (op) {
    case O_ADD: s = dec_add(a, b, r); break;
    case O_SUB: s = dec_sub(a, b, r); break;
    case O_MUL: s = dec_mul(a, b, r); break;
    case O_DIV: s = dec_div(a, b, r); break;
    case O_MOD: s = dec_mod(a, b, r); break;
    case O_IDIV: s = dec_idiv(a, b, r); break;
    case O_POW: s = dec_pow(a, b, r); break;
    }
    if (s != DEC_OK) gx_dec(at, s, opwhat(op, s));
}
static const char *opname(int op)
{
    static const char *const N[] = { "", "or", "and", "not", "==", "!=", "<", "<=", ">", ">=", "&", "+", "-", "*", "/", "mod", "div", "-", "^" };
    return N[op];
}
/* a op b, numbers or lists of them (a list and a number, or two lists of one length: element by element) */
static gval arith(const gnode *at, int op, const gval *a, const gval *b)
{
    if (a->t == T_NUM && b->t == T_NUM) { dec r; numop(at, op, &a->u.n, &b->u.n, &r); return gv_num(&r); }
    if ((a->t == T_LIST && (b->t == T_LIST || b->t == T_NUM)) || (a->t == T_NUM && b->t == T_LIST)) {
        glist *la = a->t == T_LIST ? (glist *)a->u.o : 0, *lb = b->t == T_LIST ? (glist *)b->u.o : 0, *r;
        long n = la ? la->n : lb->n, i;
        if (la && lb && la->n != lb->n) gx_error(at, "%s on two lists of different lengths (%ld and %ld)", opname(op), la->n, lb->n);
        r = gl_new(n);
        for (i = 0; i < n; i++) {
            const gval *x = la ? &la->v[i] : a, *y = lb ? &lb->v[i] : b;
            if (x->t != T_NUM) gx_error(at, "%s: item %ld of the list is %s, not a number", opname(op), i, gv_type(x));
            if (y->t != T_NUM) gx_error(at, "%s: item %ld of the list is %s, not a number", opname(op), i, gv_type(y));
            {   dec d; numop(at, op, &x->u.n, &y->u.n, &d); gl_push(r, gv_num(&d)); }
        }
        return gv_list(r);
    }
    if (op == O_ADD && (a->t == T_TEXT || b->t == T_TEXT)) gx_error(at, "+ adds numbers: texts are joined with &");
    gx_error(at, "%s needs numbers (or lists of them), not %s and %s", opname(op), gv_type(a), gv_type(b));
    return G_NOTHING;
}
static int compare(const gnode *at, int op, const gval *a, const gval *b)
{
    int c;
    if (op == O_EQ || op == O_NE) {
        int eq;
        if (a->t != b->t && a->t != T_NOTHING && b->t != T_NOTHING) gx_error(at, "%s compares like with like: %s and %s", opname(op), gv_type(a), gv_type(b));
        eq = gv_equal(a, b);
        return op == O_EQ ? eq : !eq;
    }
    if (a->t == T_NUM && b->t == T_NUM) {
        if (dec_unordered(&a->u.n, &b->u.n)) return 0;   /* a nan: no order (every comparison but <> false) */
        c = dec_cmp(&a->u.n, &b->u.n);
    }
    else if (a->t == T_TEXT && b->t == T_TEXT) c = tx_order(a, b);
    else { gx_error(at, "%s orders numbers or texts, not %s and %s", opname(op), gv_type(a), gv_type(b)); c = 0; }
    switch (op) { case O_LT: return c < 0; case O_LE: return c <= 0; case O_GT: return c > 0; default: return c >= 0; }
}
static int truth(const gnode *at, const gval *v)
{
    if (v->t != T_BOOL) {
        if (v->t == T_NUM) gx_error(at, "true or false is needed here, not a number (if n != 0 then ...)");
        gx_error(at, "true or false is needed here, not %s", gv_type(v));
    }
    return v->u.b;
}

/* ---- calls ---- */
static gdef *def_of(const char *name)
{
    const char *dot = strchr(name, '.');
    gdef *d;
    if (dot) {
        gmod *m;
        for (m = GR->mods; m; m = m->next)
            if ((int)strlen(m->alias) == (int)(dot - name) && !strncmp(m->alias, name, (size_t)(dot - name)) ) break;
        if (!m) {
            for (m = GR->mods; m; m = m->next) { const char *a = m->alias, *b = name; while (*a && (*a | 32) == (*b | 32)) a++, b++; if (!*a && b == dot) break; }
            if (!m) return 0;
        }
        for (d = m->defs; d; d = d->next) if (name_eq(d->name, dot + 1)) return d;
        return 0;
    }
    for (d = GR->top->defs; d; d = d->next) if (name_eq(d->name, name)) return d;
    return 0;
}
static void exec(const gnode *s);
/* a call's values, worked out in the caller's frame: in order (x... a list's items), then named (name = x, x... a
   record's fields) */
static void gather(const gnode *at, gval *args, int *pn, gval *named, const char **names, int *pnn)
{
    int n = 0, nn = 0;
    const gnode *a;
    for (a = at->b; a; a = a->next) {
        if (a->k == N_ARG && a->op) {                  /* x...: a list's items in order, a record's fields by name */
            gval v; long k;
            gx_eval(a->a, &v);
            if (v.t == T_LIST) {
                glist *l = (glist *)v.u.o;
                if (nn) gx_error(a, "values in order go before the named ones");
                for (k = 0; k < l->n; k++) { if (n == 24) gx_error(a, "24 values at most"); args[n] = l->v[k]; gv_ref(&args[n]); n++; }
            } else if (v.t == T_REC) {
                grec *r = (grec *)v.u.o;
                for (k = 0; k < r->n; k++) { if (nn == 8) gx_error(a, "8 named values at most"); names[nn] = r->k[k]; named[nn] = r->v[k]; gv_ref(&named[nn]); nn++; }
            } else gx_error(a, "... spreads a list (its items, in order) or a record (its fields, by name), not %s", gv_type(&v));
            gv_drop(&v);
        }
        else if (a->k == N_ARG) { if (nn == 8) gx_error(a, "8 named values at most"); names[nn] = a->name; gx_eval(a->a, &named[nn++]); }
        else {
            if (nn) gx_error(a, "values in order go before the named ones");
            if (n == 24) gx_error(a, "24 values at most");
            gx_eval(a, &args[n++]);
        }
    }
    *pn = n; *pnn = nn;
}
static void no_such_value(const gnode *at, const gdef *d, const char *name)
{
    char t[160]; int k = 0; const gnode *q;
    t[0] = 0;
    for (q = d->params; q && k < 140; q = q->next) k += sprintf(t + k, "%s%s%s", q == d->params ? "" : ", ", q->name, q->op ? "..." : "");
    gx_error(at, "%s %s has no value called %s (its are %s)", d->func ? "function" : "sub", d->name, name, d->params ? t : "none");
}
/* the values given to a sub or function, into its new frame f (made the current one): in order, then by name
   (b = 2), then the defaults of those not given (in order, in f, so a default may use the ones before it); rest...
   the ones left over, a list. Its own frame, with the values, is gone before the body runs: a call 200 deep keeps
   only what user_call keeps */
static void bind(const gnode *at, gdef *d, gframe *f)
{
    gval args[24], named[8];
    const char *names[8];
    gnode *p, *rest = 0;
    int n, nn, i, j, np = 0, nreq = 0;
    char given[24];
    const char *what = d->func ? "function" : "sub";
    gather(at, args, &n, named, names, &nn);
    for (p = d->params; p; p = p->next) { if (p->op) rest = p; else { np++; if (!p->a) nreq++; } }
    if ((n > np && !rest) || (!nn && n < nreq)) {        /* (a value too few with names given: which one, below) */
        if (n < nreq && (nreq < np || rest)) gx_error(at, "%s %s takes %d value%s at least, not %d", what, d->name, nreq, nreq == 1 ? "" : "s", n);
        if (nreq == np) gx_error(at, "%s %s takes %d value%s, not %d", what, d->name, np, np == 1 ? "" : "s", n);
        gx_error(at, "%s %s takes %d to %d values, not %d", what, d->name, nreq, np, n);
    }
    if (GR->depth >= 200) gx_error(at, "calls 200 deep: a sub or function calling itself without end?");
    memset(given, 0, sizeof given);
    f->v = 0; f->n = f->cap = 0; f->up = GR->fr;
    GR->fr = f;
    for (p = d->params, i = 0; p && i < n && !p->op; p = p->next, i++) { *var_make(p->name) = args[i]; given[i] = 1; }
    if (rest) {
        glist *l = gl_new(n > np ? n - np : 0);
        for (i = np; i < n; i++) gl_push(l, args[i]);
        *var_make(rest->name) = gv_list(l);
    }
    for (j = 0; j < nn; j++) {
        for (p = d->params, i = 0; p && !name_eq(p->name, names[j]); p = p->next) i++;
        if (!p) no_such_value(at, d, names[j]);
        if (p->op) gx_error(at, "%s... is the values left over, not one to name", p->name);
        if (given[i]) gx_error(at, "%s is given twice", p->name);
        *var_make(p->name) = named[j]; given[i] = 1;
    }
    for (p = d->params, i = 0; p && !p->op; p = p->next, i++) if (!given[i]) {
        gval v;
        if (!p->a) gx_error(at, "%s %s needs %s: it has no default", what, d->name, p->name);
        gx_eval(p->a, &v);
        *var_make(p->name) = v;
    }
}
static void user_call(const gnode *at, gdef *d, gval *out)
{
    gframe f, *up = GR->fr;
    int loops = GR->loops;
    if (!d->func && at->k == N_CALL) gx_error(at, "%s is a sub: it gives no value (a function does)", d->name);
    bind(at, d, &f);
    GR->depth++; GR->loops = 0;
    exec(d->body);
    GR->fr = up; GR->depth--; GR->loops = loops;
    GR->brk = GR->cont = 0;
    if (GR->ret) { GR->ret = 0; *out = GR->retv; GR->retv = G_NOTHING; }
    else *out = G_NOTHING;
    frame_free(&f);
}
static void lib_path(const gnode *at, gval *out)       /* a function of the program's: csv.read, dip, stats ... */
{
    gval args[24], named[8];
    const char *names[8];
    int n, nn, i;
    gnamed nm;
    gather(at, args, &n, named, names, &nn);
    nm.named = named; nm.names = names; nm.nnamed = nn;
    if (!lib_call(at, at->name, args, n, &nm, out) && !ss_call(at, at->name, args, n, out)) {
        if (strchr(at->name, '.')) gx_error(at, "no function \"%s\" (a use'd script's, or csv.read, file.read ...)", at->name);
        gx_error(at, "no function or sub is called \"%s\"", at->name);
    }
    for (i = 0; i < n; i++) gv_drop(&args[i]);
    for (i = 0; i < nn; i++) gv_drop(&named[i]);
}
static void call(const gnode *at, gval *out)
{
    gdef *d = def_of(at->name);
    if (d) user_call(at, d, out); else lib_path(at, out);
}

/* ---- expressions ---- */
static long index_of(const gnode *at, const gval *iv, long n, const char *what)
{
    long i;
    gx_whole(at, iv, &i);
    if (i < 0 || i >= n) gx_error(at, "%ld is past the end of %s of %ld (its items are 0 to %ld)", i, what, n, n - 1);
    return i;
}
/* a comprehension, [item for each x in xs if test] or [item for i = a to b step s if test]: the item for each x that
   passes the test, as a list. The loop's name is the comprehension's own: a value it had before is given back after,
   and a name it made is taken away again -- nothing leaks out. A list, a table (its rows) or a text (its letters), as
   for each; a range counted as for counts */
static gval comp_one(const gnode *e, gval x, glist *l)   /* x given to the loop's name, tested, the item kept */
{
    gval *v = var_make(e->name), c, it;
    gv_drop(v); *v = x;
    if (e->body) {
        gx_eval(e->body, &c);
        gx_need(e->body, &c, T_BOOL, "true or false (the if of a [... for ...])");
        if (!c.u.b) return G_NOTHING;
    }
    gx_eval(e->c, &it);
    gl_push(l, it);
    return G_NOTHING;
}
static gval comp(const gnode *e)
{
    glist *l = gl_new(8);
    gval *had = var_in(GR->fr, e->name), saved = G_NOTHING;
    int existed = had != 0, i0;
    long i, n;
    if (existed) { saved = *had; gv_ref(&saved); }
    if (e->op == 0) {
        gval coll;
        gx_eval(e->a, &coll);
        if (coll.t == T_LIST) n = ((glist *)coll.u.o)->n;
        else if (coll.t == T_TABLE) n = ((gtable *)coll.u.o)->nr;
        else if (coll.t == T_TEXT) n = u8_count(gv_s(&coll), gv_len(&coll));
        else { gx_error(e->a, "[... for each ...] goes through a list, a table or a text, not %s", gv_type(&coll)); n = 0; }
        for (i = 0; i < n; i++) {
            gval x;
            if (coll.t == T_LIST) { x = ((glist *)coll.u.o)->v[i]; gv_ref(&x); }
            else if (coll.t == T_TABLE) x = gt_row((gtable *)coll.u.o, i);
            else { long p = u8_offset(gv_s(&coll), gv_len(&coll), i), q = u8_offset(gv_s(&coll), gv_len(&coll), i + 1); x = gv_text(gv_s(&coll) + p, q - p); }
            comp_one(e, x, l);
        }
        gv_drop(&coll);
    } else {
        gval a, b, st;
        dec k, step;
        int up, r;
        gx_eval(e->a, &a); gx_need(e->a, &a, T_NUM, "a number to start from");
        gx_eval(e->b, &b); gx_need(e->b, &b, T_NUM, "a number to go to");
        if (e->els) { gx_eval(e->els, &st); gx_need(e->els, &st, T_NUM, "a number for the step"); step = st.u.n; }
        else dec_int(&step, 1);
        if (dec_is_zero(&step)) gx_error(e->els, "a step of 0 goes nowhere");
        if (!dec_isfinite(&a.u.n) || !dec_isfinite(&b.u.n) || !dec_isfinite(&step)) gx_error(e, "a range counts from one number to another: not inf or nan");
        up = dec_sign(&step) > 0;
        for (k = a.u.n; up ? dec_cmp(&k, &b.u.n) <= 0 : dec_cmp(&k, &b.u.n) >= 0; ) {
            comp_one(e, gv_num(&k), l);
            if ((r = dec_add(&k, &step, &k)) != DEC_OK) gx_dec(e, r, "the range's count");
        }
    }
    for (i0 = 0; i0 < GR->fr->n; i0++) if (name_eq(GR->fr->v[i0].name, e->name)) break;   /* (the loop's name: as it was) */
    if (i0 < GR->fr->n) {
        gv_drop(&GR->fr->v[i0].v);
        if (existed) GR->fr->v[i0].v = saved;
        else { GR->fr->v[i0] = GR->fr->v[GR->fr->n - 1]; GR->fr->n--; }
    }
    return gv_list(l);
}
/* An expression's value. gx_eval keeps no more than it must on the stack while a part of it is worked out -- a call in
   it may go 200 deep, each level through here twice -- so every case with locals of its own is a function of its own,
   and what a binary operator does after its two sides are known (arith, &, a comparison) is another (bin_apply). On
   DOS a level of calls took near 3 KB before; Watcom's frames: see build.mjs, the stack */
static void ev_list(const gnode *e, gval *out)
{
    glist *l = gl_new(4);
    const gnode *x;
    gval a;
    for (x = e->a; x; x = x->next) { gx_eval(x, &a); gl_push(l, a); }
    *out = gv_list(l);
}
static void ev_rec(const gnode *e, gval *out)
{
    grec *r = gr_new(4);
    const gnode *x;
    gval a;
    for (x = e->a; x; x = x->next) { gx_eval(x->a, &a); gr_set(r, x->name, a); }
    *out = gv_rec(r);
}
static void ev_interp(const gnode *e, gval *out)
{
    sbuf sb;
    const gnode *x;
    gval a;
    sb.s = 0; sb.n = sb.cap = 0; sb_add(&sb, "", 0);
    for (x = e->a; x; x = x->next) { gx_eval(x, &a); gv_show(&sb, &a, 0, 0); gv_drop(&a); }
    *out = gv_text(sb.s, sb.n);
    sb_free(&sb);
}
static void ev_var(const gnode *e, gval *out)
{
    gval *v = var_find(e->name);
    if (v) { *out = *v; gv_ref(out); return; }
    if (lib_call(e, e->name, 0, 0, 0, out) || ss_call(e, e->name, 0, 0, out)) return;   /* (layers: a function, called bare) */
    gx_error(e, "\"%s\" has no value yet", e->name);
}
static void un_apply(const gnode *e, gval *a, gval *out)        /* -a, not a: a known */
{
    if (e->op == O_NOT) { *out = gv_bool(!truth(e, a)); return; }
    if (a->t == T_NUM) { dec r; dec_neg(&a->u.n, &r); *out = gv_num(&r); return; }
    if (a->t == T_LIST) { gval m = gv_int(-1); *out = arith(e, O_MUL, &m, a); gv_drop(a); return; }
    gx_error(e, "- needs a number, not %s", gv_type(a));
}
static void bin_apply(const gnode *e, gval *a, gval *b, gval *out)   /* a op b, both known (not and, or) */
{
    if (e->op >= O_EQ && e->op <= O_GE) *out = gv_bool(compare(e, e->op, a, b));
    else if (e->op == O_CAT) {
        sbuf sb;
        const gval *v[2];
        int i;
        v[0] = a; v[1] = b;
        sb.s = 0; sb.n = sb.cap = 0; sb_add(&sb, "", 0);
        for (i = 0; i < 2; i++) {
            if (v[i]->t == T_LIST || v[i]->t == T_REC || v[i]->t == T_TABLE) gx_error(e, "& joins texts (and numbers, planes, lines), not %s", gv_type(v[i]));
            if (v[i]->t == T_NOTHING) gx_error(e, "& joins texts, and this is nothing");
            gv_show(&sb, v[i], 1, 0);
        }
        *out = gv_text(sb.s, sb.n);
        sb_free(&sb);
    }
    else *out = arith(e, e->op, a, b);
    gv_drop(a); gv_drop(b);
}
static void field_apply(const gnode *e, gval *a, gval *out)      /* a.name, a known */
{
    if (a->t == T_REC) {
        gval *f = gr_get((grec *)a->u.o, e->name);
        if (!f) {
            sbuf sb; grec *r = (grec *)a->u.o; int i;
            sb.s = 0; sb.n = sb.cap = 0; sb_add(&sb, "", 0);
            for (i = 0; i < r->n && i < 12; i++) { if (i) sb_add(&sb, ", ", 2); sb_add(&sb, r->k[i], -1); }
            gx_error(e, "this record has no field \"%s\" (it has %s)", e->name, sb.n ? sb.s : "none");
        }
        *out = *f; gv_ref(out);
    } else if (a->t == T_TABLE) {
        int c = gt_colof((gtable *)a->u.o, e->name);
        if (c < 0) gx_error(e, "this table has no column \"%s\"", e->name);
        *out = gt_col((gtable *)a->u.o, c);
    } else gx_error(e, ".%s: a record or a table's, and this is %s", e->name, gv_type(a));
    gv_drop(a);
}
static void index_apply(const gnode *e, gval *a, gval *b, gval *out)   /* a[b], both known */
{
    if (a->t == T_LIST) { glist *l = (glist *)a->u.o; long i = index_of(e, b, l->n, "a list"); *out = l->v[i]; gv_ref(out); }
    else if (a->t == T_TEXT) {
        long n = u8_count(gv_s(a), gv_len(a)), i = index_of(e, b, n, "a text"), s = u8_offset(gv_s(a), gv_len(a), i), t = u8_offset(gv_s(a), gv_len(a), i + 1);
        *out = gv_text(gv_s(a) + s, t - s);
    } else if (a->t == T_TABLE) { gtable *t = (gtable *)a->u.o; long i = index_of(e, b, t->nr, "a table"); *out = gt_row(t, i); }
    else gx_error(e, "[ ] picks from a list, a text or a table, not %s", gv_type(a));
    gv_drop(a); gv_drop(b);
}
static void slice_apply(const gnode *e, gval *a, gval *b, gval *c, gval *out)   /* a[b to c], all known */
{
    long i, j, n;
    n = a->t == T_LIST ? ((glist *)a->u.o)->n : a->t == T_TEXT ? u8_count(gv_s(a), gv_len(a)) : -1;
    if (n < 0) gx_error(e, "[a to b] is a list's or a text's, not %s", gv_type(a));
    gx_whole(e->b, b, &i); gx_whole(e->c, c, &j);
    if (i < 0 || i > n) gx_error(e->b, "%ld is past the end (0 to %ld)", i, n - 1);
    if (j < i - 1 || j >= n) gx_error(e->c, "%ld is past the end (0 to %ld)", j, n - 1);
    if (a->t == T_LIST) {
        glist *l = (glist *)a->u.o, *r = gl_new(j - i + 1);
        long k;
        for (k = i; k <= j; k++) { gv_ref(&l->v[k]); gl_push(r, l->v[k]); }
        *out = gv_list(r);
    } else {
        long s = u8_offset(gv_s(a), gv_len(a), i), t = u8_offset(gv_s(a), gv_len(a), j + 1);
        *out = gv_text(gv_s(a) + s, t - s);
    }
    gv_drop(a);
}
void gx_eval(const gnode *e, gval *out)
{
    gval a, b, c;
    switch (e->k) {
    case N_LIT: *out = e->v; gv_ref(out); return;
    case N_VAR: ev_var(e, out); return;
    case N_LIST: ev_list(e, out); return;
    case N_COMP: *out = comp(e); return;
    case N_REC: ev_rec(e, out); return;
    case N_INTERP: ev_interp(e, out); return;
    case N_UNARY: gx_eval(e->a, &a); un_apply(e, &a, out); return;
    case N_BIN:
        if (e->op == O_AND || e->op == O_OR) {
            gx_eval(e->a, &a);
            if (truth(e->a, &a) == (e->op == O_OR)) { *out = gv_bool(e->op == O_OR); return; }
            gx_eval(e->b, &b);
            *out = gv_bool(truth(e->b, &b));
            return;
        }
        gx_eval(e->a, &a); gx_eval(e->b, &b);
        bin_apply(e, &a, &b, out);
        return;
    case N_FIELD: gx_eval(e->a, &a); field_apply(e, &a, out); return;
    case N_INDEX: gx_eval(e->a, &a); gx_eval(e->b, &b); index_apply(e, &a, &b, out); return;
    case N_SLICE: gx_eval(e->a, &a); gx_eval(e->b, &b); gx_eval(e->c, &c); slice_apply(e, &a, &b, &c, out); return;
    case N_CALL: call(e, out); return;
    }
    gx_error(e, "(this can't be worked out)");
}

/* ---- the place an assignment writes: x, x[i], r.f (copied first if shared) ---- */
static gval *lvalue(const gnode *t)
{
    if (t->k == N_VAR) return var_make(t->name);
    if (t->k == N_INDEX) {
        gval iv, *base;
        long i;
        gx_eval(t->b, &iv);
        base = lvalue(t->a);
        if (base->t == T_TEXT) gx_error(t, "a text can't be changed in place: make a new one (left(s, 2) & \"x\" & ...)");
        if (base->t == T_TABLE) gx_error(t, "a table's rows are read, not written (rows() gives the data; csv.write a table)");
        if (base->t != T_LIST) gx_error(t, "[ ] = puts into a list, and this is %s", gv_type(base));
        {   glist *l = (glist *)gv_unique(base);
            i = index_of(t->b, &iv, l->n, "a list");
            return &l->v[i]; }
    }
    if (t->k == N_FIELD) {
        gval *base = lvalue(t->a), *f;
        grec *r;
        if (base->t != T_REC) gx_error(t, ".%s = puts into a record, and this is %s", t->name, gv_type(base));
        r = (grec *)gv_unique(base);
        if (!(f = gr_get(r, t->name))) { gr_set(r, t->name, G_NOTHING); f = gr_get(r, t->name); }
        return f;
    }
    gx_error(t, "this can't be given a value");
    return 0;
}

/* ---- a command: its {braces} filled in, then run as typed ---- */
static void run_command(const gnode *s)
{
    sbuf sb;
    const gnode *p;
    sb.s = 0; sb.n = sb.cap = 0; sb_add(&sb, "", 0);
    for (p = s->a; p; p = p->next) {
        if (p->k == N_LIT && p->op == 1) { sb_add(&sb, gv_s(&p->v), gv_len(&p->v)); continue; }   /* (the line as written) */
        {   gval v;
            sbuf t;
            long i;
            int sp = 0;
            gx_eval(p, &v);
            t.s = 0; t.n = t.cap = 0; sb_add(&t, "", 0);
            gv_show(&t, &v, 1, 0);
            gv_drop(&v);
            for (i = 0; i < t.n; i++) if (t.s[i] == ' ' || t.s[i] == '#') sp = 1;
            if (!p->quoted && sp) sb_add(&sb, "\"", 1);
            for (i = 0; i < t.n; i++) { if (t.s[i] == '"' && (p->quoted || sp)) sb_add(&sb, "\"", 1); sb_add(&sb, t.s + i, 1); }
            if (!p->quoted && sp) sb_add(&sb, "\"", 1);
            sb_free(&t); }
    }
    ss_command(s, sb.s);
    sb_free(&sb);
}

/* ---- parameters: given on the run line (name=value), from the form, or their defaults; each read as its default is
   (a number, a plane ...), a text otherwise -- and one that may name a file anywhere (the box) ---- */
static int convert(const char *given, int t, gval *out, char *why)
{
    if (t == T_NUM) {
        dec d; int u;
        while (*given == ' ') given++;
        if (dec_parse(given, &u, &d) != DEC_OK || !u || given[u]) { strcpy(why, "a number is wanted"); return 0; }
        *out = gv_num(&d); return 1;
    }
    if (t == T_BOOL) {
        if (name_eq(given, "true")) { *out = gv_bool(1); return 1; }
        if (name_eq(given, "false")) { *out = gv_bool(0); return 1; }
        strcpy(why, "true or false is wanted"); return 0;
    }
    if (t == T_PLANE || t == T_LINE) {
        char src[240], e[300];
        gscript *g;
        grun *keep = GR;
        sprintf(src, "%s\"%.200s\"", t == T_LINE ? "line" : "plane", given);
        g = gcs_read(src, "parameter", 1, e, sizeof e);
        if (!g) {
            char *m = strstr(e, ": "), *nl;
            strncpy(why, m ? m + 2 : e, 199); why[199] = 0;
            if ((nl = strchr(why, '\n')) != 0) *nl = 0;
            return 0;
        }
        *out = g->body->v; gv_ref(out);          /* (a literal: read, not run) */
        gcs_free(g);
        GR = keep;
        return 1;
    }
    *out = gv_text(given, -1); out->path = 1;
    return 1;
}
/* its range and choices, if it has them: is v one of what it takes? */
static int allowed(const gnode *s, const gval *v, char *why)
{
    if (s->b) {
        gval lo, hi;
        char a[DEC_TEXT], b[DEC_TEXT];
        gx_eval(s->b, &lo); gx_eval(s->c, &hi);
        gx_need(s->b, &lo, T_NUM, "a range's ends: numbers"); gx_need(s->c, &hi, T_NUM, "a range's ends: numbers");
        dec_text(&lo.u.n, a); dec_text(&hi.u.n, b);
        if (v->t != T_NUM || dec_cmp(&v->u.n, &lo.u.n) < 0 || dec_cmp(&v->u.n, &hi.u.n) > 0) { sprintf(why, "%s to %s is wanted", a, b); return 0; }
    }
    if (s->body) {
        const gnode *c;
        sbuf sb;
        sb.s = 0; sb.n = sb.cap = 0; sb_add(&sb, "one of ", -1);
        for (c = s->body; c; c = c->next) {
            gval x;
            int eq;
            gx_eval(c, &x);
            eq = x.t == v->t && gv_equal(&x, v);
            if (c != s->body) sb_add(&sb, ", ", 2);
            gv_show(&sb, &x, 1, 1);
            gv_drop(&x);
            if (eq) { sb_free(&sb); return 1; }
        }
        sb_add(&sb, " is wanted", -1);
        strncpy(why, sb.s, 199); why[199] = 0;
        sb_free(&sb);
        return 0;
    }
    return 1;
}
static const char *given_for(const char *name)
{
    long i;
    size_t k = strlen(name);
    for (i = 0; i < GR->nparams; i++) {
        const char *p = GR->params[i];
        char nm[64];
        if (strlen(p) > k && p[k] == '=' && k < sizeof nm) { memcpy(nm, p, k); nm[k] = 0; if (name_eq(nm, name)) return p + k + 1; }
    }
    return 0;
}
static void param(const gnode *s)
{
    char val[200], why[200];
    const char *given = given_for(s->name);
    gval def, *v, x;
    def = G_NOTHING;
    if (s->a) gx_eval(s->a, &def);
    if (!given && def.t == T_NOTHING) {
        if (!gcsh.ask || !gcsh.ask(s->name, val, sizeof val)) gx_error(s, "the parameter %s has no value: /RUN script %s=VALUE", s->name, s->name);
        given = val;
    }
    if (!given) { x = def; def = G_NOTHING; }
    else if (!convert(given, def.t, &x, why)) gx_error(s, "%s=%s: %s", s->name, given, why);
    if (s->quoted && x.t == T_TEXT) x.path = 1;
    if (!allowed(s, &x, why)) {
        sbuf b; b.s = 0; b.n = b.cap = 0; sb_add(&b, "", 0); gv_show(&b, &x, 1, 0);
        gx_error(s, "%s=%s: %s", s->name, b.s, why);
    }
    gv_drop(&def);
    v = var_make(s->name);
    gv_drop(v);
    *v = x;
    {   /* the report says which values made its results: "slope.gcs (face=140/50, minimum=30)" */
        sbuf b; size_t k2 = strlen(res_script);
        b.s = 0; b.n = b.cap = 0; sb_add(&b, "", 0);
        gv_show(&b, v, 1, 0);
        if (k2 && res_script[k2 - 1] == ')') res_script[--k2] = 0, sprintf(res_script + k2, ", ");
        else { k2 = strlen(res_script); sprintf(res_script + k2, " ("); }
        k2 = strlen(res_script);
        if (k2 + strlen(s->name) + (size_t)b.n + 4 < sizeof res_script) sprintf(res_script + k2, "%s=%s)", s->name, b.s);
        else if (k2 + 5 < sizeof res_script) strcpy(res_script + k2, "...)");
        sb_free(&b); }
}

/* ---- the form: the parameters, all at once, before the script runs ---- */
static int field_kind(const gnode *s, const gval *def)
{
    if (s->quoted) return GF_FILE;
    if (s->body) return GF_CHOOSE;
    switch (def->t) { case T_NUM: return GF_NUM; case T_BOOL: return GF_BOOL; case T_PLANE: return GF_PLANE; case T_LINE: return GF_LINE; }
    return GF_TEXT;
}
static void field_of(const gnode *s, gcs_field *f)
{
    gval def;
    sbuf b;
    memset(f, 0, sizeof *f);
    f->name = s->name;
    def = G_NOTHING;
    if (s->a) gx_eval(s->a, &def);
    strncpy(f->label, s->v.t == T_TEXT ? gv_s(&s->v) : s->name, sizeof f->label - 1);
    if (s->els && s->els->v.t == T_TEXT) strncpy(f->group, gv_s(&s->els->v), sizeof f->group - 1);
    f->kind = field_kind(s, &def);
    f->required = def.t == T_NOTHING;
    b.s = 0; b.n = b.cap = 0; sb_add(&b, "", 0);
    if (def.t != T_NOTHING) gv_show(&b, &def, 1, 0);
    strncpy(f->value, b.s, sizeof f->value - 1);
    sb_free(&b);
    if (s->b) {
        gval lo, hi;
        gx_eval(s->b, &lo); gx_eval(s->c, &hi);
        gx_need(s->b, &lo, T_NUM, "a range's ends: numbers"); gx_need(s->c, &hi, T_NUM, "a range's ends: numbers");
        dec_text(&lo.u.n, f->lo); dec_text(&hi.u.n, f->hi);
        sprintf(f->hint, "%s to %s", f->lo, f->hi);
    }
    else if (f->kind == GF_NUM) strcpy(f->hint, "a number");
    else if (f->kind == GF_PLANE) strcpy(f->hint, "dip direction/dip (120/35)");
    else if (f->kind == GF_LINE) strcpy(f->hint, "plunge->trend (35->120)");
    else if (f->kind == GF_FILE) strcpy(f->hint, "a file's name");
    if (s->body) {
        const gnode *c;
        for (c = s->body; c && f->nchoices < GCS_MAXCHOICE; c = c->next) {
            gval x;
            gx_eval(c, &x);
            b.s = 0; b.n = b.cap = 0; sb_add(&b, "", 0);
            gv_show(&b, &x, 1, 0);
            strncpy(f->choices[f->nchoices++], b.s, sizeof f->choices[0] - 1);
            sb_free(&b); gv_drop(&x);
        }
    }
    /* (bound now, so a later default may use it) */
    {   gval *v = var_make(s->name); gv_drop(v); *v = def; }
}
int gcs_field_check(const gcs_field *f, char *why, int size)
{
    char w[200];
    gval x;
    int t = f->kind == GF_NUM ? T_NUM : f->kind == GF_BOOL ? T_BOOL : f->kind == GF_PLANE ? T_PLANE : f->kind == GF_LINE ? T_LINE : T_TEXT;
    const char *v = f->value;
    while (*v == ' ') v++;
    if (!*v && (f->required || t != T_TEXT)) { sprintf(w, "%.60s: it needs a value", f->label); goto no; }
    if (f->kind == GF_CHOOSE) {
        int i;
        for (i = 0; i < f->nchoices; i++) if (!strcmp(f->choices[i], f->value)) return 1;
        sprintf(w, "%.60s: one of the list", f->label); goto no;
    }
    if (!convert(v, t, &x, w)) { char m[200]; sprintf(m, "%.60s: %s", f->label, w); strcpy(w, m); goto no; }
    if (t == T_NUM && f->lo[0]) {
        dec lo, hi; int u;
        dec_parse(f->lo, &u, &lo); dec_parse(f->hi, &u, &hi);
        if (dec_cmp(&x.u.n, &lo) < 0 || dec_cmp(&x.u.n, &hi) > 0) { gv_drop(&x); sprintf(w, "%.60s: %s to %s", f->label, f->lo, f->hi); goto no; }
    }
    gv_drop(&x);
    return 1;
no:
    strncpy(why, w, (size_t)size - 1); why[size - 1] = 0;
    return 0;
}
static int ask_form(void)                          /* 1 run, 0 cancelled (no params: no form, run) */
{
    static gcs_field f[GCS_MAXFIELD];
    static char given[GCS_MAXFIELD][230];
    static const char *ptr[GCS_MAXFIELD];
    const gnode *s;
    int n = 0, i;
    for (s = GR->top->body; s; s = s->next) if (s->k == S_PARAM && n < GCS_MAXFIELD) field_of(s, &f[n++]);
    frame_free(&GR->glob);                         /* (the defaults were worked out for the form: the run starts clean) */
    if (!n) return 1;
    if (!gcsh.form(GR->top->file, f, n)) return 0;
    for (i = 0; i < n; i++) { sprintf(given[i], "%.60s=%.160s", f[i].name, f[i].value); ptr[i] = given[i]; }
    GR->params = ptr; GR->nparams = n;
    return 1;
}

/* ---- statements ---- */
static void each(const gnode *s)
{
    gval coll, *var;
    long i, n;
    gx_eval(s->a, &coll);
    if (coll.t == T_LIST) n = ((glist *)coll.u.o)->n;
    else if (coll.t == T_TABLE) n = ((gtable *)coll.u.o)->nr;
    else if (coll.t == T_TEXT) n = u8_count(gv_s(&coll), gv_len(&coll));
    else { gx_error(s->a, "for each goes through a list, a table or a text, not %s", gv_type(&coll)); n = 0; }
    GR->loops++;
    for (i = 0; i < n; i++) {
        gval x;
        if (coll.t == T_LIST) { x = ((glist *)coll.u.o)->v[i]; gv_ref(&x); }
        else if (coll.t == T_TABLE) x = gt_row((gtable *)coll.u.o, i);
        else { long a = u8_offset(gv_s(&coll), gv_len(&coll), i), b = u8_offset(gv_s(&coll), gv_len(&coll), i + 1); x = gv_text(gv_s(&coll) + a, b - a); }
        var = var_make(s->name); gv_drop(var); *var = x;
        exec(s->body);
        if (GR->cont) GR->cont = 0;
        if (GR->brk) { GR->brk = 0; break; }
        if (GR->ret) break;
    }
    GR->loops--;
    gv_drop(&coll);
}
static void forto(const gnode *s)
{
    gval a, b, st;
    dec i, step;
    int up;
    gx_eval(s->a, &a); gx_need(s->a, &a, T_NUM, "a number to start from");
    gx_eval(s->b, &b); gx_need(s->b, &b, T_NUM, "a number to go to");
    if (s->c) { gx_eval(s->c, &st); gx_need(s->c, &st, T_NUM, "a number for the step"); step = st.u.n; }
    else dec_int(&step, 1);
    if (dec_is_zero(&step)) gx_error(s->c, "a step of 0 goes nowhere");
    if (!dec_isfinite(&a.u.n) || !dec_isfinite(&b.u.n) || !dec_isfinite(&step)) gx_error(s, "a loop counts from one number to another: not inf or nan");
    up = dec_sign(&step) > 0;
    i = a.u.n;
    GR->loops++;
    while (up ? dec_cmp(&i, &b.u.n) <= 0 : dec_cmp(&i, &b.u.n) >= 0) {
        gval *v = var_make(s->name);
        int r;
        gv_drop(v); *v = gv_num(&i);
        exec(s->body);
        if (GR->cont) GR->cont = 0;
        if (GR->brk) { GR->brk = 0; break; }
        if (GR->ret) break;
        if ((r = dec_add(&i, &step, &i)) != DEC_OK) gx_dec(s, r, "the loop's count");
    }
    GR->loops--;
}
static void use(const gnode *s)
{
    char path[300], err[600];
    FILE *f;
    long len;
    char *text;
    gscript *g;
    gmod *m;
    gnode *x;
    if (!gcs_box_path(gv_s(&s->v), path, sizeof path)) gx_error(s, "\"%s\": a script is used from this script's folder (or one under it)", gv_s(&s->v));
    if (!(f = file_open(gv_s(&s->v), "rb"))) gx_error(s, "can't open \"%s\"", gv_s(&s->v));   /* (the box maps the name) */
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    text = (char *)malloc((size_t)len + 1);
    if (!text) { fclose(f); gx_error(s, "out of memory"); }
    len = (long)fread(text, 1, (size_t)len, f); text[len] = 0;
    fclose(f);
    g = gcs_read(text, intern(gv_s(&s->v)), 0, err, sizeof err);
    free(text);
    if (!g) gx_error(s, "in the script it uses -- %s", err);
    g->next = GR->scripts; GR->scripts = g;
    m = (gmod *)calloc(1, sizeof *m);
    m->alias = s->name;
    for (x = g->body; x; x = x->next) if (x->k == S_SUB || x->k == S_FUNC) {
        gdef *d = (gdef *)calloc(1, sizeof *d);
        d->name = x->name; d->func = x->k == S_FUNC; d->params = x->a; d->body = x->body; d->module = s->name;
        d->next = m->defs; m->defs = d;
    }
    m->next = GR->mods; GR->mods = m;
}
/* append xs, 5 / insert xs, 0, 5 / remove xs, 2 as statements: the list itself changed (as functions they give a new one) */
static void in_place(const gnode *s)
{
    gval a[2], *t;
    glist *l;
    const gnode *x = s->b->next;
    int n = 0, want = name_eq(s->name, "append") ? 1 : name_eq(s->name, "insert") ? 2 : 1;
    long i, at;
    for (; x; x = x->next) { if (n == 2 || x->k == N_ARG) gx_error(x, "%s takes %d value%s after the list", s->name, want, want > 1 ? "s" : ""); gx_eval(x, &a[n++]); }
    if (n != want) gx_error(s, "%s LIST, %s", s->name, want == 2 ? "INDEX, VALUE" : name_eq(s->name, "remove") ? "INDEX" : "VALUE");
    t = lvalue(s->b);
    if (t->t != T_LIST) gx_error(s->b, "%s changes a list, and this is %s", s->name, gv_type(t));
    l = (glist *)gv_unique(t);
    if (name_eq(s->name, "append")) { gl_push(l, a[0]); return; }
    gx_whole(s->b->next, &a[0], &at);
    if (name_eq(s->name, "remove")) {
        if (at < 0 || at >= l->n) gx_error(s->b->next, "%ld is past the end of a list of %ld (its items are 0 to %ld)", at, l->n, l->n - 1);
        gv_drop(&l->v[at]);
        for (i = at; i < l->n - 1; i++) l->v[i] = l->v[i + 1];
        l->n--;
        return;
    }
    if (at < 0 || at > l->n) gx_error(s->b->next, "%ld is past the end of a list of %ld (0 to %ld: before an item, or at the end)", at, l->n, l->n);
    gl_push(l, G_NOTHING);
    for (i = l->n - 1; i > at; i--) l->v[i] = l->v[i - 1];
    l->v[at] = a[1];
}
static void exec(const gnode *s)
{
    for (; s; s = s->next) {
        gval v, w;
        switch (s->k) {
        case S_NOP: case S_SUB: case S_FUNC: break;
        case S_ASSIGN: { gval *t; gx_eval(s->b, &v); t = lvalue(s->a); gv_drop(t); *t = v; break; }
        case S_PARAM: param(s); break;
        case S_IF: {
            const gnode *c = s;
            gx_eval(c->a, &v);
            if (truth(c->a, &v)) exec(c->body);
            else if (c->els) exec(c->els);
            break; }
        case S_FOR: forto(s); break;
        case S_EACH: each(s); break;
        case S_WHILE:
            GR->loops++;
            for (;;) {
                gx_eval(s->a, &v);
                if (!truth(s->a, &v)) break;
                exec(s->body);
                if (GR->cont) GR->cont = 0;
                if (GR->brk) { GR->brk = 0; break; }
                if (GR->ret) break;
            }
            GR->loops--;
            break;
        case S_BREAK: GR->brk = 1; return;
        case S_CONTINUE: GR->cont = 1; return;
        case S_WITH: {
            int saved;
            gx_eval(s->a, &v);
            ss_with_begin(s->a, &v, &saved);
            gv_drop(&v);
            if (GR->nwith == 16) gx_error(s, "with layer 16 deep at most");
            GR->withs[GR->nwith++] = saved;
            exec(s->body);
            GR->nwith--;
            ss_with_end(saved);
            break; }
        case S_RETURN:
            if (s->a) { gx_eval(s->a, &v); GR->retv = v; }
            GR->ret = 1;
            return;
        case S_PRINT: {
            sbuf sb;
            const gnode *x;
            sb.s = 0; sb.n = sb.cap = 0; sb_add(&sb, "", 0);
            for (x = s->a; x; x = x->next) { if (x != s->a) sb_add(&sb, " ", 1); gx_eval(x, &v); gv_show(&sb, &v, 0, 0); gv_drop(&v); }
            if (gcsh.print) gcsh.print(sb.s);
            sb_free(&sb);
            break; }
        case S_ASSERT:
            gx_eval(s->a, &v);
            if (!truth(s->a, &v)) {
                sbuf sb;
                gx_eval(s->b, &w);
                sb.s = 0; sb.n = sb.cap = 0; sb_add(&sb, "", 0);
                gv_show(&sb, &w, 0, 0);
                gx_error(s, "%.300s", sb.s);
            }
            break;
        case S_USE: use(s); break;
        case S_STOP: GR->code = 2; longjmp(GR->jb, 1);
        case S_SEED: { long n; gx_eval(s->a, &v); gx_whole(s->a, &v, &n); lib_seed((unsigned long)n); break; }
        case S_STRICT: GR->strict = s->op; break;
        case S_CMD: run_command(s); break;
        case S_EMIT: {                             /* a template's text line, filled in: into the document */
            gx_eval(s->a, &v);
            if (GR->out) { sb_add(GR->out, gv_s(&v), gv_len(&v)); sb_add(GR->out, "\n", 1); }
            else if (gcsh.print) gcsh.print(gv_s(&v));
            gv_drop(&v);
            break; }
        case S_CALL:
            if (!def_of(s->name) && s->b && (s->b->k == N_VAR || s->b->k == N_INDEX || s->b->k == N_FIELD) &&
                (name_eq(s->name, "append") || name_eq(s->name, "insert") || name_eq(s->name, "remove"))) { in_place(s); break; }
            call(s, &v);
            if (GR->out && v.t == T_TEXT && gv_len(&v) && (name_eq(s->name, "figure") || name_eq(s->name, "account"))) {
                sb_add(GR->out, gv_s(&v), gv_len(&v)); sb_add(GR->out, "\n", 1);   /* (.figure 1 in a template: into its document) */
            }
            gv_drop(&v);
            break;
        default: gx_error(s, "(a statement this program can't run)");
        }
        if (GR->brk || GR->cont || GR->ret) return;
    }
}

/* ---- the whole of a script ---- */
int gcs_is_script(const char *text, char *err)
{
    const char *p = text;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    for (;;) {
        const char *e;
        while (*p == ' ' || *p == '\t') p++;
        e = p;
        while (*e && *e != '\n' && *e != '\r') e++;
        if (p == e || *p == '#' || *p == ';') { if (!*e) return 0; p = e + 1; continue; }
        if ((p[0] | 32) == 'g' && (p[1] | 32) == 'c' && (p[2] | 32) == 's' && (p[3] == ' ' || p[3] == '\t')) {
            const char *v = p + 3;
            while (*v == ' ' || *v == '\t') v++;
            if (v[0] == '1' && (v + 1 == e || v[1] == ' ' || v[1] == '\t' || v[1] == '#' || v[1] == '\r')) return 1;
            if (err) sprintf(err, "this program speaks GCS 1, not \"%.*s\"", (int)(e - v > 20 ? 20 : e - v), v);
            return -1;
        }
        return 0;
    }
}
static char *clean(const char *text)               /* UTF-8 as read: no BOM, no Ctrl-Z; Windows' code page made UTF-8 */
{
    long n;
    char *t;
    if ((unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) text += 3;
    n = (long)strlen(text);
    while (n && text[n - 1] == 0x1A) n--;
    if (u8_valid(text, n)) { t = (char *)malloc((size_t)n + 1); if (t) { memcpy(t, text, (size_t)n); t[n] = 0; } return t; }
    return cp1252_to_u8(text, n, &n);
}
static void collect_defs(gscript *g)
{
    gnode *x;
    for (x = g->body; x; x = x->next) if (x->k == S_SUB || x->k == S_FUNC) {
        gdef *d = (gdef *)calloc(1, sizeof *d);
        d->name = x->name; d->func = x->k == S_FUNC; d->params = x->a; d->body = x->body;
        d->next = g->defs; g->defs = d;
    }
}
static void run_end(void)
{
    gmod *m, *mn;
    gscript *g, *gn;
    while (GR->nwith) ss_with_end(GR->withs[--GR->nwith]);
    ss_box_end();
    res_script[0] = 0;
    frame_free(&GR->glob);
    gv_drop(&GR->retv);
    for (m = GR->mods; m; m = mn) { gdef *d, *dn; mn = m->next; for (d = m->defs; d; d = dn) { dn = d->next; free(d); } free(m); }
    for (g = GR->scripts; g; g = gn) { gn = g->next; gcs_free(g); }
    GR = 0;
}
/* a script (mode 0) or a template (2, its document into out) */
static int run_one(const char *text, const char *path, const char *const *params, int nparams, int form, int mode, sbuf *out, char *err, int errsz)
{
    char dir[260];
    char *t;
    const char *base, *b1 = strrchr(path, '\\'), *b2 = strrchr(path, '/');
    gscript *g;
    int r;
    base = b1 > b2 ? b1 : b2;
    if (!base) base = strrchr(path, ':');
    strncpy(dir, path, sizeof dir - 1); dir[sizeof dir - 1] = 0;
    dir[base ? base - path + 1 : 0] = 0;
    base = intern(base ? base + 1 : path);
    if (!(t = clean(text))) { strcpy(err, "out of memory"); return 1; }
    g = gcs_read(t, base, mode, err, errsz);
    free(t);
    if (!g) return 1;
    collect_defs(g);
    memset(&RUN, 0, sizeof RUN);
    GR = &RUN;
    GR->out = out;
    GR->err = err; GR->errsz = errsz; err[0] = 0;
    GR->top = g; GR->scripts = g;
    GR->fr = &GR->glob;
    strcpy(GR->dirbuf, dir); GR->dir = GR->dirbuf;
    GR->params = params; GR->nparams = nparams;
    GR->retv = G_NOTHING;
    GR->strict = gcs_strict;
    strncpy(res_script, base, sizeof res_script - 1); res_script[sizeof res_script - 1] = 0;   /* (its accounts stamped with it) */
    ss_box_begin();
    if (setjmp(GR->jb)) {
        r = GR->code == 1 ? 1 : GR->code == 3 ? -1 : 0;
        if (r != 1) flag_warnings();               /* (stop and quit end a run as well: its warnings said) */
        run_end();
        return r;
    }
    if (form && gcsh.form && !ask_form()) { run_end(); return 2; }   /* (cancelled: nothing ran) */
    exec(g->body);
    flag_warnings();
    run_end();
    return 0;
}
/* ... the run inside another (a script saving a report: its template): the outer one set aside, then put back */
static int run_text(const char *text, const char *path, const char *const *params, int nparams, int form, int mode, sbuf *out, char *err, int errsz)
{
    grun *saved = 0;
    char rs[sizeof res_script];
    int r;
    if (GR) {
        if (!(saved = (grun *)malloc(sizeof RUN))) { strcpy(err, "out of memory"); return 1; }
        *saved = RUN; strcpy(rs, res_script); GR = 0;
    }
    r = run_one(text, path, params, nparams, form, mode, out, err, errsz);
    if (saved) {
        RUN = *saved; free(saved); GR = &RUN; strcpy(res_script, rs);
        GR->dir = GR->dirbuf;
    }
    return r;
}
int gcs_running(void) { return GR != 0; }
int gcs_run(const char *text, const char *path, const char *const *params, int nparams, int form, char *err, int errsz)
{
    return run_text(text, path, params, nparams, form, 0, 0, err, errsz);
}
/* a template (.GCT): its first line .gcs 1; its document, Markdown, into *doc (malloc'd) */
int gcs_template(const char *text, const char *path, const char *const *params, int nparams, int form, char **doc, char *err, int errsz)
{
    sbuf out;
    const char *p = text;
    int r;
    *doc = 0;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    while (*p == '\r' || *p == '\n' || *p == ' ') p++;
    if (!(p[0] == '.' && (p[1] | 32) == 'g' && (p[2] | 32) == 'c' && (p[3] | 32) == 's' && p[4] == ' ' && p[5] == '1')) {
        sprintf(err, "%.60s: a template's first line is .gcs 1", path);
        return 1;
    }
    out.s = 0; out.n = out.cap = 0; sb_add(&out, "", 0);
    r = run_text(text, path, params, nparams, form, 2, &out, err, errsz);
    if (r == 0) *doc = out.s; else sb_free(&out);
    return r;
}
int gcs_query(const char *expr, char *out, int size)
{
    static char dir[2];
    gscript *g;
    gval v;
    sbuf sb;
    if (GR) { strcpy(out, "a script is running"); return 0; }
    while (*expr == ' ') expr++;                     /* (? 1 + 2: the columns counted from the expression) */
    g = gcs_read(expr, "?", 1, out, size);
    if (!g) return 0;
    memset(&RUN, 0, sizeof RUN);
    GR = &RUN;
    GR->err = out; GR->errsz = size;
    GR->top = g; GR->scripts = g; GR->fr = &GR->glob; GR->dir = dir; GR->retv = G_NOTHING;
    if (setjmp(GR->jb)) { run_end(); return 0; }
    gx_eval(g->body, &v);
    sb.s = 0; sb.n = sb.cap = 0; sb_add(&sb, "", 0);
    gv_show(&sb, &v, 0, 0);
    gv_drop(&v);
    strncpy(out, sb.s, (size_t)size - 1); out[size - 1] = 0;
    sb_free(&sb);
    GR->scripts = g; run_end();
    return 1;
}
