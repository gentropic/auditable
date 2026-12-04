/* GCS_SS.C -- GCS in StarStereo (GCS.H): which words are commands, a command run and refused, the functions that are
   the commands' twins -- the same computations, their numbers given back as values (STATDATA.H's rule) -- the layers,
   and the box a script runs in. The engine's numbers come in rounded as it holds them (Q16.16: four decimals). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gcsi.h"
#include "fileio.h"
#include "data.h"
#include "doc.h"
#include "edit.h"
#include "stats.h"
#include "statdata.h"
#include "sets.h"
#include "kin.h"
#include "rose.h"
#include "fault.h"
#include "report.h"
#include "result.h"

/* ---- the commands: every edition's verbs (Appendix B), whole words. A line that starts with one is a command ---- */
static const char *const VERBS[] = {
    "add", "del", "save", "net", "poles", "circles", "stats", "contour", "eps", "pdf", "dxf", "hpgl", "wmf",
    "open", "list", "new", "table", "pcx", "png", "screen", "run", "help", "quit", "exit", "cls", "diary",
    "of", "select", "undo", "redo", "sets", "compare", "spacing", "cone", "kent", "bingham", "fold", "faults", "figures",
    "stress", "tendency", "results", "result", "kinematic", "uncertainty", "rose", "histogram", "phases", "mohr", "slip",
    "pt", "report", "rtf", "rotate", "weights", "core", "blind", "clear",
    "angle", "meet", "plane", "truedip", "apparent", "rake", "rakeof", "cone3", "points", "look", 0 };
int gcs_is_command(const char *w) { int i; for (i = 0; VERBS[i]; i++) if (name_eq(VERBS[i], w)) return 1; return 0; }

char gcs_box_refused[80];
int ss_command(const gnode *at, char *line)
{
    char why[400];
    int r;
    gcs_box_refused[0] = 0;
    report_error[0] = 0;
    if (!gcsh.command) gx_error(at, "commands need StarStereo: none here");
    r = gcsh.command(line, why, sizeof why);
    if (r < 0) { GR->code = 3; longjmp(GR->jb, 1); }
    if (r > 0 && report_error[0]) {               /* (a report's template stopped: its own error, whole -- its line, its point) */
        strncpy(GR->err, report_error, (size_t)GR->errsz - 1); GR->err[GR->errsz - 1] = 0;
        GR->code = 1; longjmp(GR->jb, 1);
    }
    if (r > 0) {
        if (gcs_box_refused[0]) gx_error(at, "\"%s\": a script reads and writes in its own folder (a path that came in as a parameter may go anywhere)", gcs_box_refused);
        gx_error(at, "%s", why[0] ? why : "refused");
    }
    if (gcsh.changed) gcsh.changed();
    return 0;
}

/* ---- the box ---- */
static int box_on, box_undo;
static char blessed[2][260];                       /* the data open when the script started (it may save to it) */
int gcs_box_path(const char *path, char *out, int size)
{
    const char *p;
    long i;
    if (!box_on) { strncpy(out, path, (size_t)size - 1); out[size - 1] = 0; return 1; }
    for (i = 0; i < 2; i++) if (blessed[i][0] && !strcmp(path, blessed[i])) goto as_is;
    for (i = 0; GR && i < GR->nparams; i++) { const char *e = strchr(GR->params[i], '='); if (e && !strcmp(e + 1, path)) goto as_is; }
    if (report_fig_file(path)) goto as_is;         /* (a report's figures, beside it wherever it was asked to go) */
    /* its own folder, or under it: no drive, no root, no .. */
    if (path[0] == '/' || path[0] == '\\' || strchr(path, ':')) goto refused;
    for (p = path; *p; ) {
        if (p[0] == '.' && p[1] == '.' && (p[2] == 0 || p[2] == '/' || p[2] == '\\')) goto refused;
        while (*p && *p != '/' && *p != '\\') p++;
        if (*p) p++;
    }
    if ((int)(strlen(GR ? GR->dir : "") + strlen(path)) >= size) goto refused;
    sprintf(out, "%s%s", GR ? GR->dir : "", path);
    return 1;
as_is:
    strncpy(out, path, (size_t)size - 1); out[size - 1] = 0;
    return 1;
refused:
    strncpy(gcs_box_refused, path, sizeof gcs_box_refused - 1); gcs_box_refused[sizeof gcs_box_refused - 1] = 0;
    return 0;
}
void ss_box_begin(void)                           /* (a run inside another -- a script's report's template -- nests) */
{
    if (box_on++) { ed_begin("the script"); return; }
    strncpy(blessed[0], fname, sizeof blessed[0] - 1); blessed[0][sizeof blessed[0] - 1] = 0;
    blessed[1][0] = 0;
    file_box = gcs_box_path;
    lib_seed(0);
    ed_begin("the script");                        /* (one undo: the whole run) */
    box_undo = 1;
}
void ss_box_end(void)
{
    if (!box_on) return;                           /* (the console's ? had none) */
    ed_end();
    if (--box_on) return;
    box_undo = 0;
    file_box = 0;
}

/* ---- the engine's numbers as values ---- */
static gval fixv(s32 v, int shift) { dec d; dec_from_fix(&d, v, shift, 4); return gv_num(&d); }
static gval linev(const dvec *d) { s32 t, p; dec a, b; st_to_line(d, &t, &p); dec_from_fix(&a, t, 16, 4); dec_from_fix(&b, p, 16, 4); return gv_att(1, &a, &b); }
static gval planev(const dvec *pole) { s32 dd, dp; dec a, b; st_to_plane(pole, &dd, &dp); dec_from_fix(&a, dd, 16, 4); dec_from_fix(&b, dp, 16, 4); return gv_att(0, &a, &b); }
static void need_data(const gnode *at, long min, const char *fn)
{
    if (n < min) gx_error(at, "%s needs %ld measurements or more (the active layer has %ld %s)", fn, min, n, akind ? "lines" : "planes");
}
static void fresh(void) { if (dirty) analyse(); }
static gval axisrec(s32 val, const dvec *v)
{
    grec *r = gr_new(2);
    gr_set(r, "value", fixv(val, 30));
    gr_set(r, "axis", linev(v));
    return gv_rec(r);
}
static gval nanv(void) { dec d; dec_nan(&d); return gv_num(&d); }   /* a missing number */
static gval infv(void) { dec d; dec_inf(&d, 0); return gv_num(&d); }
/* a script's list of planes (or of lines) as the statistics take a layer's: a direction each -- a plane by its pole --
   made as new_layer makes its rows (the same digits read), so a list and the layer made of it give the same answers.
   Their kind (0 planes, 1 lines) in *kind; the list freed by the caller (free) */
static dvec *list_dirs(const gnode *at, const char *fn, const gval *v, long min, long *nn, int *kind)
{
    glist *l;
    dvec *d;
    long i;
    char t[DEC_TEXT];
    if (v->t != T_LIST) gx_error(at, "%s takes a list of planes, or of lines (or nothing: the active layer)", fn);
    l = (glist *)v->u.o;
    if (l->n < min) gx_error(at, "%s needs %ld measurements or more (the list has %ld)", fn, min, l->n);
    for (i = 0; i < l->n; i++) if (l->v[i].t != T_PLANE && l->v[i].t != T_LINE) gx_error(at, "%s: item %ld is %s, not a plane or a line", fn, i, gv_type(&l->v[i]));
    *kind = l->v[0].t == T_LINE;
    for (i = 1; i < l->n; i++) if ((l->v[i].t == T_LINE) != *kind) gx_error(at, "%s: planes and lines mixed -- a list of one kind (as a layer's analysed set is)", fn);
    if (!(d = (dvec *)malloc((size_t)l->n * sizeof(dvec)))) gx_error(at, "%s: no memory for %ld directions", fn, l->n);
    for (i = 0; i < l->n; i++) {
        s32 a1 = 0, a2 = 0;
        dec_fmt(&l->v[i].u.att.a1, 6, t, sizeof t); st_parse_deg(t, &a1);
        dec_fmt(&l->v[i].u.att.a2, 6, t, sizeof t); st_parse_deg(t, &a2);
        if (*kind) st_line(a1, a2, &d[i]); else st_pole(a1, a2, &d[i]);
    }
    *nn = l->n;
    return d;
}
static gval kindv(int kind, const dvec *d) { return kind ? linev(d) : planev(d); }
/* stats()'s record: the eigenvectors and values, Woodcock's K and the shape, the vector mean -- a layer's or a list's */
static gval stats_rec(const st_eigen *e, s32 k, int kinf, const dvec *m, s32 rb, long nn, int kind)
{
    grec *r = gr_new(12);
    st_shape sh;
    stat_shape(e, &sh);
    gr_set(r, "n", gv_int(nn));
    gr_set(r, "s1", axisrec(e->val[0], &e->vec[0])); gr_set(r, "s2", axisrec(e->val[1], &e->vec[1])); gr_set(r, "s3", axisrec(e->val[2], &e->vec[2]));
    gr_set(r, "k", kinf ? infv() : fixv(k, 16));   /* (S2 = S3: K is inf) */
    gr_set(r, "shape", gv_text(e->shape == ST_CLUSTER ? "cluster" : e->shape == ST_GIRDLE ? "girdle" : "uniform", -1));
    gr_set(r, "mean", kindv(kind, m));
    gr_set(r, "r", fixv(rb, 30));
    gr_set(r, "c", sh.c < 0 ? nanv() : fixv(sh.c, 16));
    gr_set(r, "p", fixv(sh.p, 16)); gr_set(r, "g", fixv(sh.g, 16)); gr_set(r, "b", fixv(sh.b, 16)); gr_set(r, "i", fixv(sh.i, 16));
    {   grec *u = gr_new(3);                             /* uniform: Bingham's test -- its statistic, its p, and whether
                                                            uniform is ruled out at 5% */
        s32 st, bp;
        int lev;
        st = stat_bingham_test(e, nn, &lev, &bp);
        gr_set(u, "s", fixv(st, 16)); gr_set(u, "p", fixv(bp, 16)); gr_set(u, "rejected", gv_bool(lev != 0));
        gr_set(r, "uniform", gv_rec(u)); }
    return gv_rec(r);
}
#define NOTEXT gv_text("", 0)                     /* a missing text */
static gval texts(const char *s) { return gv_text(s, -1); }

static const char *const TWINS[] = { "stats", "fisher", "kent", "bingham", "sets", "kinematic", "rose", "stress", "layers", "rows", "figures",
    "report", "results", "references", "md", "head", "code", "figure", "account", "new_layer", 0 };   /* (report ... account: a
                                                     report template's) */
int ss_has(const char *name) { int i; for (i = 0; TWINS[i]; i++) if (name_eq(TWINS[i], name)) return 1; return 0; }

static gval layer_rec(const char *name, long planes, long lines, int shown)
{
    grec *r = gr_new(4);
    gr_set(r, "name", gv_text(name, -1));
    gr_set(r, "planes", gv_int(planes));
    gr_set(r, "lines", gv_int(lines));
    gr_set(r, "shown", gv_bool(shown));
    return gv_rec(r);
}
static const char *base(const char *p)
{
    const char *b = strrchr(p, '\\'), *c = strrchr(p, '/');
    if (c > b) b = c;
    if (!b) b = strrchr(p, ':');
    return b ? b + 1 : p;
}
static gval rows_table(void)
{
    gtable *t;
    long i, k = 0;
    int c, nc = 5 + ncols;
    for (i = 0; i < nrows; i++) if (data_valid(&rows[i])) k++;
    t = gt_new(nc, k);
    t->names[0] = intern("kind"); t->names[1] = intern("dipdir"); t->names[2] = intern("dip"); t->names[3] = intern("attitude"); t->names[4] = intern("label");
    for (c = 0; c < ncols; c++) t->names[5 + c] = intern(cols[c].name);
    for (i = k = 0; i < nrows; i++) {
        const row *w = &rows[i];
        gval *o;
        dec a, b;
        if (!data_valid(w)) continue;
        o = &t->c[k * nc];
        dec_from_fix(&a, w->a1, 16, 4); dec_from_fix(&b, w->a2, 16, 4);
        o[0] = texts(w->kind ? "line" : "plane");
        o[1] = gv_num(&a); o[2] = gv_num(&b);
        o[3] = gv_att(w->kind, &a, &b);
        o[4] = w->label[0] ? gv_text(w->label, -1) : NOTEXT;
        for (c = 0; c < ncols; c++) {
            if (!w->x) { o[5 + c] = cols[c].type == CT_NUM ? nanv() : NOTEXT; continue; }
            if (cols[c].type == CT_TEXT) o[5 + c] = w->x[c].s ? gv_text(w->x[c].s, -1) : NOTEXT;
            else if (w->x[c].v == NOVAL) o[5 + c] = cols[c].type == CT_NUM ? nanv() : NOTEXT;   /* (empty: nan; a date: "") */
            else if (cols[c].type == CT_NUM && !CELL_FINITE(w->x[c].v)) { dec d; dec_inf(&d, w->x[c].v == VNINF); o[5 + c] = gv_num(&d); }
            else if (cols[c].type == CT_DATE) { char s[16]; long v = (long)w->x[c].v; sprintf(s, "%04ld-%02ld-%02ld", v / 10000, v / 100 % 100, v % 100); o[5 + c] = texts(s); }
            else { dec d, p; int j; dec_int(&d, (long)w->x[c].v); dec_int(&p, 1); for (j = 0; j < cols[c].dec; j++) { dec ten; dec_int(&ten, 10); dec_mul(&p, &ten, &p); } dec_div(&d, &p, &d); o[5 + c] = gv_num(&d); }
        }
        k++;
    }
    return gv_table(t);
}

/* ---- new_layer's items: a plane or a line; or a record with an attitude, perhaps a label and other fields; or a
   table's row (rows(), so new_layer("copy", rows()) copies a layer). A field but these is a column of the layer:
   numbers a number column (the decimals the most a value has, 4 at most -- fewer if the values are too big for
   them), texts a text column, texts every one a date as rows() writes it (2026-11-28) a date column. kind, dipdir,
   dip and row are rows()' own, read from the attitude: let go ---- */
typedef struct { int n; const char *const *k; const gval *v; const gval *one; } nl_item;
typedef struct { const char *name; int type, nd, isdate; dec big; } nl_col;
static long nl_count(const gval *src) { return src->t == T_TABLE ? ((gtable *)src->u.o)->nr : ((glist *)src->u.o)->n; }
static void nl_item_of(const gval *src, long i, nl_item *it)
{
    it->n = 0; it->k = 0; it->v = 0; it->one = 0;
    if (src->t == T_TABLE) { gtable *t = (gtable *)src->u.o; it->n = t->nc; it->k = t->names; it->v = &t->c[i * t->nc]; return; }
    {   const gval *g = &((glist *)src->u.o)->v[i];
        if (g->t == T_REC) { grec *r = (grec *)g->u.o; it->n = r->n; it->k = r->k; it->v = r->v; } else it->one = g; }
}
static const gval *nl_field(const nl_item *it, const char *name)
{
    int f;
    for (f = 0; f < it->n; f++) if (name_eq(it->k[f], name)) return &it->v[f];
    return 0;
}
static int nl_own(const char *k)                 /* the fields that aren't columns */
{
    return name_eq(k, "attitude") || name_eq(k, "label") || name_eq(k, "kind") || name_eq(k, "dipdir") || name_eq(k, "dip") || name_eq(k, "row");
}
static int nl_iso_date(const char *s)            /* 2026-11-28, as rows() writes a date */
{
    int i;
    s32 v;
    if (strlen(s) != 10 || s[4] != '-' || s[7] != '-') return 0;
    for (i = 0; i < 10; i++) if (i != 4 && i != 7 && (s[i] < '0' || s[i] > '9')) return 0;
    return parse_date(s, &v);
}
static int nl_empty(const gval *v)               /* an empty cell: nothing, "", nan */
{
    return v->t == T_NOTHING || (v->t == T_TEXT && !gv_len(v)) || (v->t == T_NUM && dec_isnan(&v->u.n));
}
/* the columns the items' fields make, in the order first seen; checked: one type a column */
static int nl_columns(const gnode *at, const gval *src, nl_col *c)
{
    long i, nn = nl_count(src);
    int nc = 0, f, j;
    char t[DEC_TEXT];
    for (i = 0; i < nn; i++) {
        nl_item it;
        nl_item_of(src, i, &it);
        for (f = 0; f < it.n; f++) {
            const gval *v = &it.v[f];
            int type = CT_TEXT;
            if (nl_own(it.k[f])) continue;
            for (j = 0; j < nc && !name_eq(c[j].name, it.k[f]); j++) ;
            if (j == nc) {
                if (nc == MAXCOL) gx_error(at, "new_layer: more than %d columns (a field each, but attitude and label)", MAXCOL);
                c[nc].name = it.k[f]; c[nc].type = -1; c[nc].nd = 0; c[nc].isdate = 1; dec_int(&c[nc].big, 0); nc++;
            }
            if (nl_empty(v)) continue;
            if (v->t == T_NUM) type = CT_NUM;
            else if (v->t == T_TEXT) type = CT_TEXT;
            else gx_error(at, "new_layer: item %ld's %s is %s -- a column holds numbers or texts", i, it.k[f], gv_type(v));
            if (c[j].type >= 0 && c[j].type != type)
                gx_error(at, "new_layer: %s is numbers and texts both (item %ld's is %s) -- a column holds one or the other", it.k[f], i, gv_type(v));
            c[j].type = type;
            if (type == CT_TEXT) { if (!nl_iso_date(gv_s(v))) c[j].isdate = 0; continue; }
            if (dec_isfinite(&v->u.n)) {
                dec a;
                int d;
                dec_text(&v->u.n, t);
                d = num_decimals(t);
                if (d < 0 || d > 4) d = 4;           /* (1E-7, 0.123456: to 4, a number column's most) */
                if (d > c[j].nd) c[j].nd = d;
                dec_abs(&v->u.n, &a);
                if (dec_cmp(&a, &c[j].big) > 0) c[j].big = a;
            }
        }
    }
    for (j = 0; j < nc; j++) {
        if (c[j].type < 0) c[j].type = CT_TEXT;     /* (every cell empty) */
        else if (c[j].type == CT_TEXT && c[j].isdate) c[j].type = CT_DATE;
        if (c[j].type == CT_NUM) {                   /* fewer decimals for big values: a cell counts in them, to 2147483646 */
            dec lim, ten;
            dec_int(&ten, 10);
            for (;;) {
                int d;
                dec_int(&lim, 2147483646L);
                for (d = 0; d < c[j].nd; d++) dec_div(&lim, &ten, &lim);
                if (dec_cmp(&c[j].big, &lim) <= 0) break;
                if (!c[j].nd) gx_error(at, "new_layer: %s has a number too big for a column (%s)", c[j].name, (dec_text(&c[j].big, t), t));
                c[j].nd--;
            }
        }
    }
    return nc;
}

/* ---- a report template's own: the report's facts, its results and references, and the report's Markdown pieces
   (REPORT.H) -- only while a template is making a report ---- */
static gval textv(char *m) { gval v = gv_text(m ? m : "", -1); free(m); return v; }
static gval result_rec(int i)
{
    const result *r = &results[i];
    grec *g = gr_new(14);
    glist *figs = gl_new(2);
    int fl[16], nf = report_figures_after(i, fl, 16), k;
    char t[16];
    gr_set(g, "title", gv_text(r->title, -1));
    gr_set(g, "name", gv_text(r->name, -1));
    gr_set(g, "text", gv_text(r->text ? r->text : "", -1));
    gr_set(g, "notes", r->notes && r->notes[0] ? gv_text(r->notes, -1) : NOTEXT);
    gr_set(g, "stale", gv_bool(res_stale(i)));
    gr_set(g, "rows", gv_int(r->rows));
    sprintf(t, "%08lX", r->fp); gr_set(g, "fingerprint", gv_text(t, -1));
    gr_set(g, "script", r->script[0] ? gv_text(r->script, -1) : NOTEXT);
    gr_set(g, "ds", gv_int(r->ds));
    gr_set(g, "layer", gv_text(r->ds >= 0 && r->ds < ndocs ? ds_name[r->ds] : "(no dataset)", -1));
    gr_set(g, "history", r->ds >= 0 && r->ds < ndocs && doc_history(r->ds)[0] ? gv_text(doc_history(r->ds), -1) : NOTEXT);
    for (k = 0; k < nf; k++) gl_push(figs, gv_int(fl[k]));
    gr_set(g, "figures", gv_list(figs));
    return gv_rec(g);
}
static int report_twin(const gnode *at, const char *name, gval *a, int na, gval *out)
{
    static const char *const R[] = { "report", "results", "references", "md", "head", "code", "figure", "account", 0 };
    int i;
    for (i = 0; R[i] && !name_eq(R[i], name); i++) ;
    if (!R[i]) return 0;
    if (!report_writing) gx_error(at, "%s is a report template's (.GCT): report save FILE template T.GCT", name);
    if (name_eq(name, "report")) {
        grec *g = gr_new(12);
        char t[64];
        long left = 0;
        for (i = 0; i < nres; i++) if (results[i].text && results[i].omit) left++;
        gr_set(g, "file", gv_text(report_file(), -1));
        gr_set(g, "who", gv_text(report_who, -1));
        gr_set(g, "date", report_date(t) ? gv_text(t, -1) : NOTEXT);
        gr_set(g, "rows", gv_int(nrows)); gr_set(g, "planes", gv_int(nplanes)); gr_set(g, "lines", gv_int(nlines));
        sprintf(t, "%08lX", report_fingerprint()); gr_set(g, "fingerprint", gv_text(t, -1));
        gr_set(g, "projection", gv_text(proj == ST_EQUAL_ANGLE ? "equal-angle (Wulff)" : "equal-area (Schmidt)", -1));
        gr_set(g, "contour", report_contour(t) ? gv_text(t, -1) : NOTEXT);
        gr_set(g, "history", data_hist[0] ? gv_text(data_hist, -1) : NOTEXT);
        gr_set(g, "layered", gv_bool(nlayers > 1));
        gr_set(g, "left_out", gv_int(left));
        *out = gv_rec(g);
        return 1;
    }
    if (name_eq(name, "results")) {
        int ord[MAXRES], n = res_report_order(ord);
        glist *l = gl_new(n);
        if (na) gx_error(at, "results() takes nothing");
        for (i = 0; i < n; i++) gl_push(l, result_rec(ord[i]));
        *out = gv_list(l);
        return 1;
    }
    if (name_eq(name, "references")) {
        const char *refs[64];
        int n = report_refs(refs);
        glist *l = gl_new(n);
        if (na) gx_error(at, "references() takes nothing");
        for (i = 0; i < n; i++) gl_push(l, gv_text(refs[i], -1));
        *out = gv_list(l);
        return 1;
    }
    if (name_eq(name, "md") || name_eq(name, "code")) {
        if (na != 1) gx_error(at, "%s(text)", name);
        if (a[0].t != T_TEXT) gx_need(at, &a[0], T_TEXT, name_eq(name, "md") ? "md takes a text" : "code takes a text");
        *out = textv(name_eq(name, "md") ? report_md(gv_s(&a[0])) : report_code(gv_s(&a[0])));
        return 1;
    }
    if (name_eq(name, "head")) {
        long lv;
        if (na != 2) gx_error(at, "head(level, text): level 1, 2 or 3");
        gx_whole(at, &a[0], &lv);
        if (lv < 1 || lv > 3) gx_error(at, "head(level, text): level 1, 2 or 3");
        if (a[1].t != T_TEXT) gx_need(at, &a[1], T_TEXT, "head's text");
        *out = textv(report_head((int)lv, gv_s(&a[1])));
        return 1;
    }
    if (name_eq(name, "figure")) {
        long n;
        char t[160];
        if (na != 1) gx_error(at, "figure(n): the figure's number (figures() lists them)");
        gx_whole(at, &a[0], &n);
        report_figure_md((int)n, t);
        *out = gv_text(t, -1);
        return 1;
    }
    if (name_eq(name, "account")) {                    /* a result's account as the report gives it: by its title */
        int ord[MAXRES], n = res_report_order(ord), k;
        sbuf b;
        char t[200];
        if (na != 1 || a[0].t != T_TEXT) gx_error(at, "account(title): a result's title, as its heading reads (\"Sets\")");
        for (k = 0; k < n && !res_same_title(results[ord[k]].title, gv_s(&a[0])); k++) ;
        if (k == n) { *out = gv_text("", 0); return 1; }
        i = ord[k];
        b.s = 0; b.n = b.cap = 0; sb_add(&b, "", 0);
        if (res_stale(i)) { sprintf(t, "*Computed on other data: %ld rows, fingerprint %08lX -- not the data as it is now; run it again.*\n\n", results[i].rows, results[i].fp); sb_add(&b, t, -1); }
        if (results[i].script[0]) { char *m = report_md(results[i].script); sb_add(&b, "*Made by the script ", -1); sb_add(&b, m, -1); sb_add(&b, ".*\n\n", -1); free(m); }
        {   char *c = report_code(results[i].text ? results[i].text : ""); sb_add(&b, c, -1); sb_add(&b, "\n", 1); free(c); }
        {   int fl[16], nf = report_figures_after(i, fl, 16), j;
            for (j = 0; j < nf; j++) { char ft[160]; if (report_figure_md(fl[j], ft)) { sb_add(&b, ft, -1); sb_add(&b, "\n", 1); } } }
        if (results[i].notes && results[i].notes[0]) { char *m = report_md(results[i].notes); sb_add(&b, "**Notes:** ", -1); sb_add(&b, m, -1); sb_add(&b, "\n\n", 2); free(m); }
        while (b.n && b.s[b.n - 1] == '\n') b.s[--b.n] = 0;   /* (the line it is on ends it) */
        *out = gv_text(b.s, b.n);
        sb_free(&b);
        return 1;
    }
    return 0;
}

int ss_call(const gnode *at, const char *name, gval *a, int na, gval *out)
{
    char err[200];
    if (!ss_has(name)) return 0;
    if (!a && !name_eq(name, "layers") && !name_eq(name, "report")) return 0;  /* (bare: only layers, report) */
    if (report_twin(at, name, a, na, out)) return 1;
    if (name_eq(name, "layers")) {
        glist *l = gl_new(4);
        int i;
        if (na) gx_error(at, "layers takes nothing");
        if (!nlayers) gl_push(l, layer_rec(fname[0] ? base(fname) : "(untitled)", nplanes, nlines, 1));
        for (i = 0; i < nlayers; i++) { long p, q; doc_count(layers[i].ds, &p, &q); gl_push(l, layer_rec(ds_name[layers[i].ds], p, q, layers[i].visible)); }
        *out = gv_list(l); return 1;
    }
    if (name_eq(name, "new_layer")) {          /* new_layer(name, list): a layer of the script's own planes and lines -- or
                                                    records of them with a label and columns, or a table (rows()) -- added
                                                    on top and made active; no file between (csv.write and open, if one is wanted) */
        static nl_col C[MAXCOL];               /* (static: not on every call's stack; new_layer calls no script) */
        long i, nn, p = 0, q = 0;
        int nc, c;
        char nm[32], t[DEC_TEXT + 8];
        s32 v1, v2;
        if (na != 2) gx_error(at, "new_layer(name, list): a name, and a list of planes and lines (or of records, or a table)");
        gx_need(at, &a[0], T_TEXT, "new_layer's name: a text");
        if (a[1].t != T_LIST && a[1].t != T_TABLE) gx_error(at, "new_layer takes a list of planes and lines (or of records with an attitude, or a table), not %s", gv_type(&a[1]));
        nn = nl_count(&a[1]);
        for (i = 0; i < nn; i++) {             /* (all checked before the layer is made: an error leaves none half made) */
            nl_item it;
            const gval *g, *lb;
            nl_item_of(&a[1], i, &it);
            if (it.one) { if (it.one->t != T_PLANE && it.one->t != T_LINE) gx_error(at, "new_layer: item %ld is %s, not a plane, a line or a record", i, gv_type(it.one)); continue; }
            if (!(g = nl_field(&it, "attitude"))) gx_error(at, "new_layer: item %ld has no attitude (a record's plane or line: {attitude: p, label: \"S1\"})", i);
            if (g->t != T_PLANE && g->t != T_LINE) gx_error(at, "new_layer: item %ld's attitude is %s, not a plane or a line", i, gv_type(g));
            if ((lb = nl_field(&it, "label")) && !nl_empty(lb) && lb->t != T_TEXT) gx_error(at, "new_layer: item %ld's label is %s, not a text", i, gv_type(lb));
        }
        nc = nl_columns(at, &a[1], C);
        strncpy(nm, gv_s(&a[0]), sizeof nm - 1); nm[sizeof nm - 1] = 0;
        if (!nm[0]) gx_error(at, "new_layer: the layer needs a name");
        if (!doc_new(nm)) gx_error(at, "new_layer: no room for another layer (%d at most)", MAXDS);
        for (c = 0; c < nc; c++) if (!col_add(ncols, C[c].name, C[c].type, C[c].nd)) gx_error(at, "new_layer: no room for the column %s", C[c].name);
        for (i = 0; i < nn; i++) {
            nl_item it;
            const gval *g, *lb;
            int kind;
            long r;
            nl_item_of(&a[1], i, &it);
            g = it.one ? it.one : nl_field(&it, "attitude");
            kind = g->t == T_LINE;
            dec_fmt(&g->u.att.a1, 6, t, sizeof t); if (!st_parse_deg(t, &v1)) continue;   /* (as typed: the same digits) */
            dec_fmt(&g->u.att.a2, 6, t, sizeof t); if (!st_parse_deg(t, &v2)) continue;
            if ((r = data_insert(nrows - 1, kind)) < 0) gx_error(at, "new_layer: no room for more rows");
            data_set(r, v1, v2);
            if (kind) q++; else p++;
            if (it.one) continue;
            if ((lb = nl_field(&it, "label")) && lb->t == T_TEXT) text_copy(rows[r].label, gv_s(lb), LBL);
            for (c = 0; c < nc; c++) {
                const gval *v = nl_field(&it, C[c].name);
                if (!v || nl_empty(v)) continue;
                if (v->t == T_TEXT) { if (!cell_put(&rows[r], c, gv_s(v))) gx_error(at, "new_layer: no memory for item %ld's %s", i, C[c].name); continue; }
                if (dec_isfinite(&v->u.n)) dec_fmt(&v->u.n, C[c].nd, t, sizeof t); else dec_text(&v->u.n, t);   /* (inf, -inf) */
                if (!cell_put(&rows[r], c, t)) gx_error(at, "new_layer: item %ld's %s (%s) doesn't fit its column", i, C[c].name, t);
            }
        }
        data_refresh(); changed = 1;
        if (gcsh.replaced) gcsh.replaced();      /* (as a turned or a cored layer is: STAR93 shows it beside the others,
                                                    STAR30 the one in view) */
        else if (gcsh.changed) gcsh.changed();
        *out = layer_rec(nm, p, q, 1); return 1;
    }
    if (name_eq(name, "rows")) { if (na) gx_error(at, "rows() takes nothing"); *out = rows_table(); return 1; }
    if (name_eq(name, "figures")) {
        glist *l = gl_new(4);
        int k, kind, ri;
        char nm[48];
        for (k = 1; report_figure(k, &kind, &ri, nm); k++) { grec *r = gr_new(2); gr_set(r, "number", gv_int(k)); gr_set(r, "name", texts(nm)); gl_push(l, gv_rec(r)); }
        *out = gv_list(l); return 1;
    }
    if (name_eq(name, "stats")) {                     /* stats() the active layer's; stats(list) a list's (unweighted) */
        dvec m; s32 rb;
        if (na > 1) gx_error(at, "stats takes a list, or nothing (the active layer)");
        if (na) {
            st_eigen e2; s32 T[6], k2; int kinf, kind; long nn;
            dvec *d = list_dirs(at, "stats", &a[0], 2, &nn, &kind);
            st_tensor(d, nn, T); st_eigen3(T, &e2); stat_shape_tested(&e2, nn); k2 = st_woodcock(&e2, &kinf); st_mean(d, nn, &m, &rb);
            free(d);
            *out = stats_rec(&e2, k2, kinf, &m, rb, nn, kind); return 1;
        }
        need_data(at, 2, "stats()");
        fresh();
        st_mean(dv, n, &m, &rb);
        *out = stats_rec(&E, K, Kinf, &m, rb, n, akind); return 1;
    }
    if (name_eq(name, "fisher")) {
        st_fisher f;
        grec *r = gr_new(6);
        int kind = akind;
        if (na > 1) gx_error(at, "fisher takes a list, or nothing (the active layer)");
        if (na) {                                   /* (a list: unweighted) */
            long nn; dvec *d = list_dirs(at, "fisher", &a[0], 2, &nn, &kind);
            int ok = stat_fisher(d, nn, 0, &f);
            free(d);
            if (!ok) gx_error(at, "fisher(): too few measurements");
        } else {
            need_data(at, 2, "fisher()");
            fresh();
            if (!stat_fisher(dv, n, dw, &f)) gx_error(at, "fisher(): too few measurements");
        }
        gr_set(r, "n", fixv(f.nw, 16)); gr_set(r, "mean", kindv(kind, &f.mean)); gr_set(r, "r", fixv(f.rbar, 30));
        gr_set(r, "kappa", fixv(f.kappa, 16)); gr_set(r, "a95", fixv(f.a95, 16)); gr_set(r, "t63", fixv(f.t63, 16));
        *out = gv_rec(r); return 1;
    }
    if (name_eq(name, "kent")) {
        st_kent k;
        grec *r = gr_new(7);
        int kind = akind, ok;
        if (na > 1) gx_error(at, "kent takes a list, or nothing (the active layer)");
        if (na) { long nn; dvec *d = list_dirs(at, "kent", &a[0], 5, &nn, &kind); ok = stat_kent(d, nn, &k); free(d); }
        else { need_data(at, 5, "kent()"); fresh(); ok = stat_kent(dv, n, &k); }
        if (!ok) gx_error(at, "kent(): no single mode (a girdle, or two clusters)");
        gr_set(r, "mean", kindv(kind, &k.g1)); gr_set(r, "major", linev(&k.g2)); gr_set(r, "minor", linev(&k.g3));
        gr_set(r, "kappa", fixv(k.kappa, 16)); gr_set(r, "beta", fixv(k.beta, 16)); gr_set(r, "e2", fixv(k.e2, 16)); gr_set(r, "e3", fixv(k.e3, 16));
        *out = gv_rec(r); return 1;
    }
    if (name_eq(name, "bingham")) {
        st_bingham b;
        grec *r = gr_new(8);
        int ok;
        if (na > 1) gx_error(at, "bingham takes a list, or nothing (the active layer)");
        if (na) { long nn; int kind; dvec *d = list_dirs(at, "bingham", &a[0], 5, &nn, &kind); ok = stat_bingham(d, nn, &b); free(d); }
        else { need_data(at, 5, "bingham()"); fresh(); ok = stat_bingham(dv, n, &b); }
        if (!ok) gx_error(at, "bingham(): too few measurements");
        gr_set(r, "k2", fixv(b.k[1], 16)); gr_set(r, "k3", fixv(b.k[2], 16));
        gr_set(r, "e1", linev(&b.E.vec[0])); gr_set(r, "e2", linev(&b.E.vec[1])); gr_set(r, "e3", linev(&b.E.vec[2]));
        gr_set(r, "s1", fixv(b.E.val[0], 30)); gr_set(r, "s2", fixv(b.E.val[1], 30)); gr_set(r, "s3", fixv(b.E.val[2], 30));
        *out = gv_rec(r); return 1;
    }
    if (name_eq(name, "sets")) {
        glist *l = gl_new(4);
        int i;
        if (na) gx_error(at, "sets() takes nothing: `sets auto` (or em N, kmeans N) finds them first");
        if (stat_sets_rows < 0 || stat_sets_rows != nrows || stat_sets_fp != res_fingerprint(-1)) gx_error(at, "sets(): no sets found on this data yet -- `sets auto` first");
        for (i = 0; i < stat_sets.k; i++) {
            grec *r = gr_new(6);
            gr_set(r, "number", gv_int(i + 1));
            gr_set(r, "pole", linev(&stat_sets.axis[i]));
            gr_set(r, "plane", planev(&stat_sets.axis[i]));
            gr_set(r, "count", gv_int(stat_sets.cnt[i]));
            gr_set(r, "kappa", fixv(stat_sets.kappa[i], 16));
            gr_set(r, "share", fixv(stat_sets.pi[i], 30));
            gl_push(l, gv_rec(r));
        }
        *out = gv_list(l); return 1;
    }
    if (name_eq(name, "kinematic")) {
        kin_spec s;
        kin_result k;
        grec *r = gr_new(10);
        s32 v;
        if (na < 2 || na > 4) gx_error(at, "kinematic(face, phi[, limits[, toppling's]]): a plane, the friction angle, the lateral limits (20, toppling's 30)");
        if (a[0].t != T_PLANE) gx_need(at, &a[0], T_PLANE, "kinematic's face: a plane");
        memset(&s, 0, sizeof s);
        if (dec_to_fix(&a[0].u.att.a1, 16, &s.dd) || dec_to_fix(&a[0].u.att.a2, 16, &s.dip)) gx_error(at, "kinematic: the face?");
        gx_need(at, &a[1], T_NUM, "kinematic's friction angle: a number");
        if (dec_to_fix(&a[1].u.n, 16, &s.phi)) gx_error(at, "kinematic: the friction angle?");
        s.lat = FIX(20);
        if (na == 3) { gx_need(at, &a[2], T_NUM, "kinematic's lateral limits: a number"); if (dec_to_fix(&a[2].u.n, 16, &v)) gx_error(at, "kinematic: the limits?"); s.lat = v; }
        s.tlat = FIX(30);
        if (na == 4) { gx_need(at, &a[3], T_NUM, "kinematic's toppling limits: a number"); if (dec_to_fix(&a[3].u.n, 16, &v)) gx_error(at, "kinematic: toppling's limits?"); s.tlat = v; }
        memset(&k, 0, sizeof k);
        if (!kin_analyse(&s, &k, err)) gx_error(at, "kinematic: %s", err);
        gr_set(r, "planes", gv_int(k.planes)); gr_set(r, "planar", gv_int(k.planar)); gr_set(r, "topple", gv_int(k.topple));
        gr_set(r, "pairs", gv_int(k.pairs)); gr_set(r, "wedge", gv_int(k.wedge1)); gr_set(r, "wedge2", gv_int(k.wedge2));
        {   dec c, t, h; int j;
            long num[3], den[3];
            static const char *const nm[3] = { "planar_pct", "topple_pct", "wedge_pct" };
            num[0] = k.planar; num[1] = k.topple; num[2] = k.wedge1; den[0] = den[1] = k.planes; den[2] = k.pairs;
            for (j = 0; j < 3; j++) {
                if (!den[j]) { gr_set(r, nm[j], nanv()); continue; }   /* (none to count: no percentage) */
                dec_int(&c, num[j] * 100L); dec_int(&t, den[j]); dec_div(&c, &t, &h); dec_round(&h, 1, &h);
                gr_set(r, nm[j], gv_num(&h));
            } }
        kin_free(&k);
        *out = gv_rec(r); return 1;
    }
    if (name_eq(name, "rose")) {
        rose_spec s;
        static rose_result rr;
        glist *l = gl_new(36);
        int i;
        if (na != 1) gx_error(at, "rose(width): the bins' width, degrees (10)");
        gx_need(at, &a[0], T_NUM, "rose's width: a number");
        memset(&s, 0, sizeof s);
        s.what = RS_STRIKE; s.bidir = 1;
        if (dec_to_fix(&a[0].u.n, 16, &s.width)) gx_error(at, "rose: the width?");
        if (!rose_compute(&s, 0, &rr, err)) gx_error(at, "rose: %s", err);
        for (i = 0; i < rr.nb; i++) {
            grec *r = gr_new(3);
            dec w, f, t, k;
            dec_from_fix(&w, rr.s.width, 16, 4); dec_int(&k, i);
            dec_mul(&w, &k, &f); dec_from_fix(&t, rr.s.offset, 16, 4); dec_add(&f, &t, &f);
            dec_add(&f, &w, &t);
            gr_set(r, "from", gv_num(&f)); gr_set(r, "to", gv_num(&t)); gr_set(r, "count", fixv(rr.bin[i], 16));
            gl_push(l, gv_rec(r));
        }
        *out = gv_list(l); return 1;
    }
    if (name_eq(name, "stress")) {
        grec *r = gr_new(8);
        if (na) gx_error(at, "stress() takes nothing: `stress` (on a dataset of faults) works it out first");
        if (!fault_have) gx_error(at, "stress(): no stress held -- `stress` on a dataset of faults first");
        gr_set(r, "s1", linev(&fault_last.s1)); gr_set(r, "s2", linev(&fault_last.s2)); gr_set(r, "s3", linev(&fault_last.s3));
        gr_set(r, "phi", fixv(fault_last.phi, 16)); gr_set(r, "misfit", fixv(fault_last.misfit_mean, 16)); gr_set(r, "faults", gv_int(fault_last.n));
        if (fault_last.boot) { gr_set(r, "cone1", fixv(fault_last.c1, 16)); gr_set(r, "cone3", fixv(fault_last.c3, 16)); }
        *out = gv_rec(r); return 1;
    }
    return 0;
}

/* ---- with layer NAME: that layer's data the active ones for a block ---- */
void ss_with_begin(const gnode *at, const gval *layer, int *saved)
{
    const char *nm;
    int i;
    if (layer->t == T_REC) { gval *f = gr_get((grec *)layer->u.o, "name"); if (!f) gx_error(at, "with layer: a layer's name (or a record of layers)"); layer = f; }
    if (layer->t != T_TEXT) gx_need(at, layer, T_TEXT, "with layer: a layer's name");
    nm = gv_s(layer);
    if (!nlayers) {                                 /* (STAR30: the one data set, by its file's name) */
        const char *b = fname[0] ? base(fname) : "(untitled)";
        gval t = gv_text(b, -1);
        int same = tx_equal(&t, layer);
        gv_drop(&t);
        if (!same) gx_error(at, "no layer called \"%s\" (there's one: %s)", nm, b);
        *saved = -1;
        return;
    }
    for (i = 0; i < nlayers; i++) { gval t = gv_text(ds_name[layers[i].ds], -1); int same = tx_equal(&t, layer); gv_drop(&t); if (same) break; }
    if (i == nlayers) gx_error(at, "no layer called \"%s\" (layers lists them)", nm);
    *saved = active;
    doc_select(layers[i].ds);
    if (gcsh.changed) gcsh.changed();
}
void ss_with_end(int saved)
{
    if (saved < 0 || saved >= ndocs) return;
    doc_select(saved);
    if (gcsh.changed) gcsh.changed();
}
