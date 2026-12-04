/*
 * DATA.C -- the measurements: reading (wuffle's CSVs, plain pairs), saving
 * (wuffle's own field-log columns, so a file edited here opens there), the
 * rows the table edits, and the set the statistics are of.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "fileio.h"
#include "data.h"
#ifndef FIELD_EDITION
#include "fault.h"
#endif

row  *rows = 0;
long  nrows = 0, nplanes = 0, nlines = 0, skipped = 0;
static long cap = 0;
int   akind = 0;
dvec *dv = 0;
long  n = 0;
char  fname[260] = "";
#ifndef FIELD_EDITION
char  data_hist[HIST] = "";
int   data_wcol = -1;
s32  *dw = 0;
#include "stats.h"
#include "lattice.h"
#define HIST_TAKE(s) (memcpy((s)->hist, data_hist, HIST), data_hist[0] = 0, (s)->wcol = data_wcol, data_wcol = -1)
#define HIST_GIVE(s) (memcpy(data_hist, (s)->hist, HIST), data_wcol = (s)->wcol)
#define HIST_NEW() (data_hist[0] = 0, data_wcol = -1)
#else
#define HIST_TAKE(s) ((void)0)
#define HIST_GIVE(s) ((void)0)
#define HIST_NEW() ((void)0)
#endif
int   changed = 0;
int    ncols = 0;
int    data_conv = 0;
coldef *cols = 0;
void *data_undo = 0;
void (*data_undo_free)(void *) = 0;              /* set by edit.c, which owns the history's shape */

st_eigen E;
s32  K, rbar;
int  Kinf;
dvec mean;
#ifdef FIELD_EDITION
long *counts = 0;
#else
long counts[CNT_MAX];
#endif
int  dirty = 1, cdirty = 1;
int  cnt_method = 0, cnt_proj = 0;               /* what the counts were last computed for */
#ifndef FIELD_EDITION
s32  cnt_kappa = 0;
int  cnt_shift = 0;
int  cnt_grid = 0;
#endif

void analyse(void)
{
    s32 T[6];
    if (!dirty) return;
    dirty = 0;
    if (n < 2) return;
#ifndef FIELD_EDITION
    if (dw) {                                            /* weighted: the tensor, and the mean of the folded set */
        st_fisher F;
        stat_tensor_w(dv, n, dw, T);
        st_eigen3(T, &E);
        stat_shape_tested(&E, n);                        /* (uniform where Bingham's test can't rule it out) */
        K = st_woodcock(&E, &Kinf);
        if (stat_fisher(dv, n, dw, &F)) { mean = F.mean; rbar = F.rbar; }
        return;
    }
#endif
    st_tensor(dv, n, T);
    st_eigen3(T, &E);
#ifndef FIELD_EDITION
    stat_shape_tested(&E, n);                            /* (uniform where Bingham's test can't rule it out) */
#endif
    K = st_woodcock(&E, &Kinf);
    st_mean(dv, n, &mean, &rbar);
}

void (*data_log)(const char *what, int method, int edge) = 0;
static void data_count_(int method, int pj, void (*progress)(void *ctx, int done, int of), void *ctx);
#ifndef FIELD_EDITION
void (*data_progress)(int done, int of) = 0;
int data_cancel = 0;
static void (*kd_prog)(void *ctx, int done, int of);
static void *kd_ctx;
static void hooked(void *ctx, int done, int of) { (void)ctx; data_progress(done, of); }
static int kd_of;
static int kd_tick(int step) { kd_prog(kd_ctx, step < KD_STEPS ? step + 1 : KD_STEPS, kd_of); return data_cancel; }
#define EVERY_ROW(j) 1
#else
#define EVERY_ROW(j) (((j) & 3) == 3)
#endif
void data_count(int method, int pj, void (*progress)(void *ctx, int done, int of), void *ctx)
{
#ifndef FIELD_EDITION
    static int busy = 0;                                 /* (not inside itself: a paint sent while one runs, mid-row) */
    int hook = !progress && data_progress;
    if (busy) return;
    busy = 1;
    if (hook) { progress = hooked; data_progress(0, 1); }
    data_cancel = 0; cnt_shift = 0;
#endif
    if (data_log) data_log("count", method, '<');
    data_count_(method, pj, progress, ctx);
    if (data_log) data_log("count", method, '>');
#ifndef FIELD_EDITION
    if (hook) data_progress(-1, 0);
    busy = 0;
#endif
}
#ifndef FIELD_EDITION
/* a count's work, in items -- the square grid's rows, or the lattice's nodes in runs of LAT_RUN -- each the same
   integer work whichever thread does it, and each writing only its own counts: the counts are the same however many
   threads share them. data_parallel, where the program has threads (StarStereo 93 on Windows NT, more than one
   processor): runs work(ctx, item, slot) for every item, slot 0..data_threads-1 the thread's own (its scratch),
   telling progress as they go; returns when they are all done, or stopped (data_cancel) */
int (*data_parallel)(long items, void (*work)(void *ctx, long item, int slot), void *ctx,
                     void (*progress)(void *pctx, int done, int of), void *pctx, int base, int of) = 0;
int data_threads = 1;
#define LAT_RUN 64
#define MAX_SLOTS 64
/* ---- Kalsbeek counting (1963): the hand counter's net -- on the equal-area net (its radius 1), a hexagon of 1% of its
   area about each node, the poles inside it counted (weighted as any count). A pole near the rim is counted where
   it is and also at its other end, past the rim on the far side (the whole sphere's equal-area projection: the axis'
   upper end), so a hexagon that crosses the rim takes in what's across it -- as the overlapping hexagons of the
   paper net did. The poles, so projected, are kept in buckets; a node looks only in those its hexagon can reach. Each
   count the same integer work whichever thread does it ---- */
#define KS   118072528L                                 /* the hexagon's side, Q2.30: (3 sqrt 3 / 2) s^2 = pi / 100 */
#define KH   102253809L                                 /* its half-height, s sqrt 3 / 2 */
#define KS3  204507618L                                 /* sqrt 3 s */
#define KR3  1859775393L                                /* sqrt 3 */
#define KC   (KS / 2)                                   /* a bucket's side */
#define KN   41                                         /* buckets a side: -1.127 .. 1.127 (the far ends reach 1.118) */
#define KLO  (-(s32)(KN * (KC / 2)))                    /* (KN KC / 2 -- not KN KC first: past 2^31) */
typedef struct { s32 x, y, q; } kpt;
static kpt *kp;                                         /* the projected poles, bucket by bucket */
static long *kstart;                                    /* bucket b's run: kstart[b] .. kstart[b + 1] */
static int k_proj(const dvec *d, int other, s32 *x, s32 *y)   /* d on the equal-area net (its other end: other); 0 off it */
{
    s32 e = d->e, nn = d->n, c = d->u, r;
    if (c > 0) { e = -e; nn = -nn; c = -c; }
    c = -c;                                              /* (the cosine from straight down) */
    if (other) { if (c >= FRAC_ONE / 4) return 0; r = frac_sqrt(FRAC_ONE - c); e = -e; nn = -nn; }   /* (past 1.118 out: no hexagon there) */
    else r = frac_sqrt(c >= FRAC_ONE ? 0x7FFFFFFFL : FRAC_ONE + c);
    *x = divsh(e, r, 30); *y = divsh(nn, r, 30);
    return 1;
}
static int k_cell(s32 v) { long c = ((long)(v >> 1) - KLO / 2) / (KC / 2); return c < 0 ? 0 : c >= KN ? KN - 1 : (int)c; }   /* (halved: v - KLO can pass 2^31) */
static void kal_free(void) { free(kp); free(kstart); kp = 0; kstart = 0; }
static int kal_build(const s32 *q)                      /* 0: no memory */
{
    long i, *at;
    int k;
    kal_free();
    if (!(kp = (kpt *)malloc((size_t)(2 * n + 1) * sizeof *kp)) || !(kstart = (long *)calloc(KN * KN + 1, sizeof *kstart))) { kal_free(); return 0; }
    for (i = 0; i < n; i++) for (k = 0; k < 2; k++) {   /* (counted per bucket first: a counting sort) */
        s32 x, y;
        if (k_proj(&dv[i], k, &x, &y)) kstart[k_cell(y) * KN + k_cell(x) + 1]++;
    }
    for (k = 0; k < KN * KN; k++) kstart[k + 1] += kstart[k];
    if (!(at = (long *)malloc((size_t)KN * KN * sizeof *at))) { kal_free(); return 0; }
    memcpy(at, kstart, (size_t)KN * KN * sizeof *at);
    for (i = 0; i < n; i++) for (k = 0; k < 2; k++) {
        s32 x, y;
        if (k_proj(&dv[i], k, &x, &y)) { kpt *p = &kp[at[k_cell(y) * KN + k_cell(x)]++]; p->x = x; p->y = y; p->q = q ? q[i] : FIX(1); }
    }
    free(at);
    return 1;
}
static long kal_count(const dvec *node)                 /* the poles in the hexagon about node */
{
    s32 nx, ny;
    int i, j, i0, i1, j0, j1;
    acc64 c;
    long k;
    k_proj(node, 0, &nx, &ny);
    i0 = k_cell(nx - KS); i1 = k_cell(nx + KS); j0 = k_cell(ny - KH); j1 = k_cell(ny + KH);
    acc_zero(&c);
    acc_add(&c, 32768L);                                 /* (to the nearest) */
    for (j = j0; j <= j1; j++) for (i = i0; i <= i1; i++)
        for (k = kstart[j * KN + i]; k < kstart[j * KN + i + 1]; k++) {
            s32 ax = kp[k].x - nx, ay = kp[k].y - ny;    /* (a bucket or two away: well inside Q2.30) */
            if (ax < 0) ax = -ax;
            if (ay < 0) ay = -ay;
            if (ay <= KH && mulsh(ax, KR3, 30) + ay <= KS3) acc_add(&c, kp[k].q);   /* (a hexagon, corners on the x axis) */
        }
    return acc_div(&c, 65536L);
}

typedef struct {
    int exp, pj, fsh, lat, kal;
    s32 cosc, f;
    const s32 *q;
    dvec *nodes;                                         /* the lattice's directions, in the view as turned */
    long nn;
    long *vis[MAX_SLOTS];                                /* each thread's scratch for the bins */
} cwork;
static void count_item(void *ctx, long it, int slot)
{
    cwork *w = (cwork *)ctx;
    long *vis = w->vis[slot];
    if (!w->lat) {
        dvec node;
        long *row = counts + it * G;
        int i;
        for (i = 0; i < G; i++)
            row[i] = !st_grid_node(w->pj, G, i, (int)it, &node) ? -1 : w->kal ? kal_count(&node)
                : w->exp ? st_count_exp(dv, w->q, n, &node, w->f, w->fsh, vis) : st_count_cone(dv, w->q, n, &node, w->cosc, vis);
    } else {
        long k = it * LAT_RUN, k1 = k + LAT_RUN > w->nn ? w->nn : k + LAT_RUN;
        for (; k < k1; k++)
            counts[k] = w->kal ? kal_count(&w->nodes[k]) : w->exp ? st_count_exp(dv, w->q, n, &w->nodes[k], w->f, w->fsh, vis)
                : st_count_cone(dv, w->q, n, &w->nodes[k], w->cosc, vis);
    }
}
static int count_run(cwork *w, long items, void (*progress)(void *ctx, int done, int of), void *ctx, int base)
{
    long it;
    int k, ok = 1, slots = data_parallel && data_threads > 1 ? (data_threads > MAX_SLOTS ? MAX_SLOTS : data_threads) : 1;
    for (k = 0; k < slots; k++) w->vis[k] = st_bins_scratch();
    if (slots > 1) ok = data_parallel(items, count_item, w, progress, ctx, base, base + (int)items) && !data_cancel;
    else for (it = 0; it < items && ok; it++) {
        count_item(w, it, 0);
        if (progress) progress(ctx, base + (int)it + 1, base + (int)items);
        if (data_cancel) ok = 0;
    }
    for (k = 0; k < slots; k++) free(w->vis[k]);
    return ok;
}
#endif

static void data_count_(int method, int pj, void (*progress)(void *ctx, int done, int of), void *ctx)
{
    s32 cosc;
#ifdef FIELD_EDITION
    int j;
    cosc = method == 1 ? st_kamb_cos(n) : st_percent_cos(1L << 16);
    if (!counts && !(counts = (long *)malloc(COUNTS_SIZE))) return;   /* (no memory: no contours -- HAVE_COUNTS says so) */
    for (j = 0; j < G; j++) {
        st_counts_row(dv, n, pj, G, cosc, j, counts + (long)j * G);
        if (progress && EVERY_ROW(j)) progress(ctx, j + 1, G);
    }
    cdirty = 0; cnt_method = method; cnt_proj = pj;
#else
    s32 *q = 0;
    cwork w;
    long items, i;
    int lat = CNT_WANT(method), base = 0;
    if (method == 3) {                                    /* right dihedra: the faults, not the poles (FAULT.H) */
        fault_nd = fault_dihedra(pj, counts);
        cdirty = 0; cnt_method = method; cnt_proj = pj; cnt_grid = 0;
        return;
    }
    memset(&w, 0, sizeof w);
    w.pj = pj;
    w.cosc = cosc = method == 1 ? st_kamb_cos(n) : st_percent_cos(1L << 16);
    if (dw && n > 0 && (q = (s32 *)malloc((size_t)n * sizeof *q)) != 0) {   /* weighted: each weight scaled so they total n */
        acc64 sw;
        s32 mean;
        acc_zero(&sw);
        for (i = 0; i < n; i++) acc_add(&sw, dw[i]);
        mean = acc_div(&sw, (s32)n);                       /* the mean weight, Q16.16 */
        for (i = 0; i < n; i++) q[i] = mean > 0 ? divsh(dw[i], mean, 16) : FIX(1);
    }
    w.q = q;
    if (lat && (!lat_build(lat) || (w.nodes = (dvec *)malloc((size_t)lat_count() * sizeof(dvec))) == 0)) lat = 0;   /* (no memory: the square grid) */
    if (lat) { w.nn = lat_count(); for (i = 0; i < w.nn; i++) lat_dir(i, &w.nodes[i]); }
    w.lat = lat;
    items = lat ? (w.nn + LAT_RUN - 1) / LAT_RUN : G;
    st_bins_build(dv, n);                                /* (a large dataset: the directions in cells, the nodes quicker) */
    if (method == 6) {                                   /* Kalsbeek: the hexagons on the equal-area net (no memory: none drawn) */
        if (!kal_build(q)) goto stopped;
        w.kal = 1;
    }
    if (method == 4 || method == 5) {                    /* modified Kamb (Vollmer 1995): f = 2 (1 + n / 9); kernel density: kappa cross-validated */
        w.exp = 1;
        if (method == 4) {                               /* (past 147 000 directions f outgrows Q16.16: held shifted) */
            while (w.fsh < 12 && 2 * n / 9 >= (32765L << w.fsh)) w.fsh++;   /* (fsh 0 just where 2 + 2n/9 fits, as ever) */
            w.f = w.fsh ? (FIX(2) >> w.fsh) + divsh((s32)(2 * n), 9, 16 - w.fsh) : FIX(2) + divsh((s32)(2 * n), 9, 16);
        } else {
            base = KD_STEPS;                             /* (the kernel's cross-validation reported first) */
            kd_prog = progress; kd_ctx = ctx; kd_of = KD_STEPS + (int)items; stat_tick = progress ? kd_tick : 0;
            w.f = stat_kernel_kappa(dv, n);
            stat_tick = 0;
            if (data_cancel) goto stopped;               /* (the counts stale, the kappa not kept) */
            cnt_kappa = w.f;
        }
    }
    if (!count_run(&w, items, progress, ctx, base)) goto stopped;
    if (w.exp) {    /* a node's sum past 2^22 256ths (16 384 directions' worth, under the kernel's few degrees: a million
                       planes and more) would outgrow the tracing's Q16.16 (net.c): the counts shifted down until the
                       largest fits, the thresholds with them. Every dataset short of that: 0, the counts as they were */
        long mx = 0, nc = lat ? w.nn : (long)G * G;
        for (i = 0; i < nc; i++) if (counts[i] > mx) mx = counts[i];
        while (cnt_shift < 16 && (mx >> cnt_shift) >= (1L << 22)) cnt_shift++;
        if (cnt_shift) for (i = 0; i < nc; i++) if (counts[i] > 0) counts[i] >>= cnt_shift;
    }
    free(w.nodes); free(q); st_bins_free(); kal_free();
    cdirty = 0; cnt_method = method; cnt_proj = pj; cnt_grid = lat;
    return;
stopped:
    free(w.nodes); free(q); st_bins_free(); kal_free();
#endif
}

/* ---- numbers without floating point ---- */
void fdeg(char *s, s32 q16, int width)
{
    long v = (long)((q16 + 32768L) >> 16);
    sprintf(s, "%0*ld", width, ((v % 360) + 360) % 360);
}
void fdec(char *s, s32 v, int shift, int dec)
{
    s32 scale = 1, whole, frac;
    int i, neg = v < 0;
    u32 a = neg ? (u32)0 - (u32)v : (u32)v;
    for (i = 0; i < dec; i++) scale *= 10;
    whole = (s32)(a >> shift);
    frac = (mulsh((s32)(a & ((1UL << shift) - 1)), 2 * scale, shift) + 1) / 2;
    if (frac >= scale) { whole++; frac -= scale; }
    if (!dec) sprintf(s, "%s%ld", neg && whole ? "-" : "", (long)whole);   /* (no decimals asked: none printed -- "30", not "30.0") */
    else sprintf(s, "%s%ld.%0*ld", neg ? "-" : "", (long)whole, dec, (long)frac);
}
void fval(char *s, s32 q16)
{
    int k;
    fdec(s, q16, 16, 3);
    k = (int)strlen(s);
    while (k > 0 && s[k - 1] == '0') s[--k] = 0;
    if (k > 0 && s[k - 1] == '.') s[--k] = 0;
}
void fatt(char *s, const dvec *v, int plane)
{
    s32 x, y;
    char t1[8], t2[8];
    if (plane) st_to_plane(v, &x, &y); else st_to_line(v, &x, &y);
    fdeg(t1, x, 3); fdeg(t2, y, 2);
    sprintf(s, "%s/%s", t1, t2);
}
int lower_eq(const char *a, const char *b)
{
    while (*a && *b) { char x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; a++; b++; }
    return !*a && !*b;
}

/* ---- rows ---- */
int data_valid(const row *w) { return w->a1 != NOVAL && w->a2 != NOVAL; }

void data_take(data_state *s)
{
    s->rows = rows; s->nrows = nrows; s->cap = cap; s->nplanes = nplanes; s->nlines = nlines; s->skipped = skipped;
    s->akind = akind; s->changed = changed;
    s->ncols = ncols; s->cols = cols; s->undo = data_undo; s->conv = data_conv;
    memcpy(s->fname, fname, sizeof s->fname);
    HIST_TAKE(s);
    rows = 0; nrows = cap = nplanes = nlines = skipped = 0; changed = 0; fname[0] = 0;
    ncols = 0; cols = 0; data_undo = 0; data_conv = 0;
    data_refresh();
}
void data_give(const data_state *s)
{
    rows = s->rows; nrows = s->nrows; cap = s->cap; skipped = s->skipped;
    akind = s->akind; changed = s->changed;
    ncols = s->ncols; cols = s->cols; data_undo = s->undo; data_conv = s->conv;
    memcpy(fname, s->fname, sizeof fname);
    HIST_GIVE(s);
    data_refresh();                                      /* (the analysed set, nplanes/nlines; dirty, cdirty set) */
    if (s->counts && s->cvalid && HAVE_COUNTS) {
        memcpy(counts, s->counts, COUNTS_SIZE); cdirty = 0; cnt_method = s->cmethod; cnt_proj = s->cproj;
#ifndef FIELD_EDITION
        cnt_kappa = s->ckappa; cnt_shift = s->cshift; cnt_grid = s->cgrid;
#endif
    }
}
void data_keep_counts(data_state *s, int method, int pj)
{
    if (!s->counts) s->counts = (long *)malloc(COUNTS_SIZE);
    if (!s->counts || !HAVE_COUNTS) return;
    memcpy(s->counts, counts, COUNTS_SIZE);
    s->cmethod = method; s->cproj = pj; s->cvalid = 1;
#ifndef FIELD_EDITION
    s->ckappa = cnt_kappa; s->cshift = cnt_shift; s->cgrid = cnt_grid;
#endif
}

/* ---- a row's cells ---- */
void cell_clear(row *w, int c)
{
    if (cols[c].type == CT_TEXT) { free(w->x[c].s); w->x[c].s = 0; } else w->x[c].v = NOVAL;
}
static void cells_free(row *w)
{
    int c;
    if (!w->x) return;
    for (c = 0; c < ncols; c++) if (cols[c].type == CT_TEXT) free(w->x[c].s);
    free(w->x); w->x = 0;
}
static int cells_new(row *w)                        /* ncols empty cells */
{
    int c;
    w->x = 0;
    if (!ncols) return 1;
    if (!(w->x = (cell *)malloc(ncols * sizeof(cell)))) return 0;
    for (c = 0; c < ncols; c++) if (cols[c].type == CT_TEXT) w->x[c].s = 0; else w->x[c].v = NOVAL;
    return 1;
}
static void rows_clear(void)                         /* no rows, no columns, no history */
{
    long i;
    for (i = 0; i < nrows; i++) cells_free(&rows[i]);
    nrows = 0;
    free(cols); cols = 0; ncols = 0;
    if (data_undo && data_undo_free) data_undo_free(data_undo);
    data_undo = 0;
}
#ifndef FIELD_EDITION
void text_copy(char *dst, const char *src, unsigned size)
{
    unsigned n, b, want;
    const unsigned char *u = (const unsigned char *)dst;
    strncpy(dst, src, size - 1); dst[size - 1] = 0;
    n = (unsigned)strlen(dst);
    if (((const unsigned char *)src)[n] < 0x80 || (((const unsigned char *)src)[n] & 0xC0) != 0x80) return;   /* (nothing cut inside a character) */
    b = n;
    while (b > 0 && (u[b - 1] & 0xC0) == 0x80 && n - b < 3) b--;
    if (b < 1 || u[b - 1] < 0xC2 || u[b - 1] > 0xF4) return;
    want = u[b - 1] >= 0xF0 ? 4 : u[b - 1] >= 0xE0 ? 3 : 2;
    if (want > n - b + 1) dst[b - 1] = 0;
}
#endif

/* a dataset kept as a value, freed: its rows, their cells, its columns, its history, its counts */
void data_free(data_state *s)
{
    long i;
    int c;
    for (i = 0; i < s->nrows; i++) {
        row *w = &s->rows[i];
        if (!w->x) continue;
        for (c = 0; c < s->ncols; c++) if (s->cols[c].type == CT_TEXT) free(w->x[c].s);
        free(w->x);
    }
    free(s->rows); free(s->cols); free(s->counts);
    if (s->undo && data_undo_free) data_undo_free(s->undo);
    memset(s, 0, sizeof *s);
}

/* room for `want` rows. Half again more at a time; 1.9 sixty-four at a time -- growing holds the old table and the
   new at once, and on a 128 KB PCjr that is the difference between 163 rows and all of them */
#ifdef FIELD_EDITION
#define ROOM(w) ((w) + 64)
#else
#define ROOM(w) ((w) + (w) / 2 + 64)
#endif
static int grow(long want)
{
    row *r;
    if (want <= cap) return 1;
    r = (row *)realloc(rows, (size_t)ROOM(want) * sizeof *rows);
    if (!r) return 0;
    rows = r; cap = ROOM(want);
    return 1;
}
void data_set(long r, s32 a1, s32 a2)
{
    row *w = &rows[r];
    w->a1 = a1 == NOVAL ? NOVAL : deg_norm(a1);
    w->a2 = a2;
    if (data_valid(w)) { if (w->kind) st_line(w->a1, w->a2, &w->d); else st_pole(w->a1, w->a2, &w->d); }
}
long data_insert(long at, int kind)
{
    long r = at + 1;
    if (!grow(nrows + 1)) return -1;
    if (!cells_new(&rows[nrows])) return -1;          /* (made in the spare slot, then moved into place) */
    {   row fresh = rows[nrows];
        memmove(rows + r + 1, rows + r, (size_t)(nrows - r) * sizeof *rows);
        rows[r] = fresh; }
    nrows++;
    rows[r].kind = (char)kind; rows[r].flags = 0; rows[r].a1 = rows[r].a2 = NOVAL; rows[r].label[0] = 0;
    changed = 1;
    return r;
}
void data_delete(long r)
{
    if (r < 0 || r >= nrows) return;
    cells_free(&rows[r]);
    memmove(rows + r, rows + r + 1, (size_t)(nrows - r - 1) * sizeof *rows);
    nrows--;
    changed = 1;
}
void data_new(void) { rows_clear(); fname[0] = 0; HIST_NEW(); changed = 0; skipped = 0; data_refresh(); }

/* the analysed set: the valid rows of akind, their directions side by side */
void data_refresh(void)
{
    long i;
    dvec *d;
    nplanes = nlines = 0;
    for (i = 0; i < nrows; i++) if (data_valid(&rows[i])) { if (rows[i].kind) nlines++; else nplanes++; }
    if (akind == 0 && !nplanes && nlines) akind = 1;
    if (akind == 1 && !nlines && nplanes) akind = 0;
    d = (dvec *)realloc(dv, (size_t)(akind ? nlines : nplanes) * sizeof *dv + sizeof *dv);
    if (!d) { n = 0; return; }
    dv = d; n = 0;
    for (i = 0; i < nrows; i++) if (data_valid(&rows[i]) && rows[i].kind == akind) dv[n++] = rows[i].d;
#ifndef FIELD_EDITION
    if (data_wcol >= 0 && data_wcol < ncols && cols[data_wcol].type == CT_NUM) {   /* the weights, beside */
        s32 *nw = (s32 *)realloc(dw, (size_t)(n + 1) * sizeof *dw), p10 = 1;
        long k = 0;
        int j;
        for (j = 0; j < cols[data_wcol].dec; j++) p10 *= 10;
        if (nw) {
            dw = nw;
            for (i = 0; i < nrows; i++) if (data_valid(&rows[i]) && rows[i].kind == akind) {
                s32 v = rows[i].x[data_wcol].v;
                dw[k++] = !CELL_FINITE(v) ? FIX(1) : v <= 0 ? 0 : divsh(v, p10, 16);   /* (empty, inf: as unweighted) */
            }
        }
    } else { free(dw); dw = 0; }
#endif
    dirty = cdirty = 1;
}

/* ---- the extra columns ---- */
int col_add(int at, const char *name, int type, int dec)
{
    coldef *nc;
    long i;
    if (ncols >= MAXCOL) return 0;
    if (at < 0 || at > ncols) at = ncols;
#ifndef FIELD_EDITION
    if (data_wcol >= at) data_wcol++;                    /* (the weight column keeps its place) */
#endif
    for (i = 0; i < nrows; i++) {                        /* every row one cell wider (empty, at `at`) */
        cell *x = (cell *)realloc(rows[i].x, (ncols + 1) * sizeof(cell));
        if (!x) return 0;                                /* (rows already widened keep a spare cell: harmless) */
        rows[i].x = x;
        memmove(x + at + 1, x + at, (size_t)(ncols - at) * sizeof(cell));
        if (type == CT_TEXT) x[at].s = 0; else x[at].v = NOVAL;
    }
    if (!(nc = (coldef *)realloc(cols, (ncols + 1) * sizeof(coldef)))) return 0;
    cols = nc;
    memmove(cols + at + 1, cols + at, (size_t)(ncols - at) * sizeof(coldef));
    memset(&cols[at], 0, sizeof cols[at]);
    strncpy(cols[at].name, name, CNAME - 1);
    cols[at].type = (char)type; cols[at].dec = (char)dec;
    ncols++;
    changed = 1;
    return 1;
}
void col_delete(int c)
{
    long i;
    if (c < 0 || c >= ncols) return;
#ifndef FIELD_EDITION
    if (data_wcol == c) data_wcol = -1; else if (data_wcol > c) data_wcol--;
#endif
    for (i = 0; i < nrows; i++) {
        cell_clear(&rows[i], c);
        memmove(rows[i].x + c, rows[i].x + c + 1, (size_t)(ncols - c - 1) * sizeof(cell));
    }
    memmove(cols + c, cols + c + 1, (size_t)(ncols - c - 1) * sizeof(coldef));
    if (!--ncols) { for (i = 0; i < nrows; i++) { free(rows[i].x); rows[i].x = 0; } free(cols); cols = 0; }
    changed = 1;
}

/* a number as typed: an optional sign, digits, a decimal point (or comma) and more digits. Its decimals, or -1 */
int num_decimals(const char *s)
{
    int digits = 0, dec = -1;
    while (*s == ' ') s++;
    if (*s == '-' || *s == '+') s++;
    for (; *s && *s != ' '; s++) {
        if (*s >= '0' && *s <= '9') { digits++; if (dec >= 0) dec++; }
        else if ((*s == '.' || *s == ',') && dec < 0) dec = 0;
        else if ((unsigned char)*s == 0xB0 && digits) { s++; break; }   /* (a degree sign after it: 120 deg, as a spreadsheet writes it) */
        else if ((unsigned char)*s == 0xC2 && (unsigned char)s[1] == 0xB0 && digits) { s += 2; break; }
        else return -1;
    }
    while (*s == ' ') s++;
    if (*s || !digits) return -1;
    return dec < 0 ? 0 : dec;
}
/* a number cell's words (GCS 1's special values): inf, infinity, -inf, nan -- any case. nan is NOVAL: empty */
int num_word(const char *s, s32 *v)
{
    int neg = 0, k;
    char w[12];
    while (*s == ' ') s++;
    if (*s == '-' || *s == '+') { neg = *s == '-'; s++; }
    for (k = 0; k < 11 && ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')); s++) w[k++] = (char)(*s | 0x20);
    w[k] = 0;
    while (*s == ' ') s++;
    if (*s) return 0;
    if (!strcmp(w, "inf") || !strcmp(w, "infinity")) { *v = neg ? VNINF : VINF; return 1; }
    if (!strcmp(w, "nan")) { *v = NOVAL; return 1; }
    return 0;
}
/* ... counted in `dec` decimals (rounded half up past them); 0 if it isn't a number or doesn't fit (finite: the
   range stops at +-0x7FFFFFFE: past it are the infinities, and NOVAL below them) */
int parse_num(const char *s, int dec, s32 *v)
{
    unsigned long a = 0;
    int neg = 0, seen = -1, round = 0;
    if (num_decimals(s) < 0) return 0;
    while (*s == ' ') s++;
    if (*s == '-' || *s == '+') { neg = *s == '-'; s++; }
    for (; (*s >= '0' && *s <= '9') || *s == '.' || *s == ','; s++) {
        if (*s == '.' || *s == ',') { seen = 0; continue; }
        if (seen >= dec) { if (seen == dec && *s >= '5') round = 1; seen++; continue; }
        if (a > (2147483647UL - 9) / 10) return 0;
        a = a * 10 + (unsigned long)(*s - '0');
        if (seen >= 0) seen++;
    }
    if (seen < 0) seen = 0;
    for (; seen < dec; seen++) { if (a > 214748364UL) return 0; a *= 10; }
    a += (unsigned long)round;
    if (a > 2147483646UL) return 0;
    *v = neg ? -(s32)a : (s32)a;
    return 1;
}
/* a date: 2026-11-28 (year first), or 28/11/2026, 28.11.1991, 28-11-91 (day first; two-digit years 50..99 are 19..) */
int parse_date(const char *s, s32 *ymd)
{
    long f[3] = { 0, 0, 0 };
    int k = 0, len[3] = { 0, 0, 0 };
    char sep = 0;
    while (*s == ' ') s++;
    for (; *s && *s != ' '; s++) {
        if (*s >= '0' && *s <= '9') { if (len[k] >= 4) return 0; f[k] = f[k] * 10 + (*s - '0'); len[k]++; }
        else if ((*s == '-' || *s == '/' || *s == '.') && k < 2 && len[k] && (!sep || *s == sep)) { sep = *s; k++; }
        else return 0;
    }
    if (k != 2 || !len[2]) return 0;
    if (len[0] == 4) { long t = f[0]; f[0] = f[2]; f[2] = t; t = len[0]; len[0] = len[2]; len[2] = (int)t; }   /* now d m y */
    if (len[2] == 2) f[2] += f[2] >= 50 ? 1900 : 2000;
    else if (len[2] != 4) return 0;
    if (f[1] < 1 || f[1] > 12 || f[0] < 1 || f[0] > 31) return 0;
    *ymd = (s32)(f[2] * 10000L + f[1] * 100 + f[0]);
    return 1;
}
int cell_put(row *w, int c, const char *t)
{
    s32 v;
    while (*t == ' ') t++;
    if (!*t) { cell_clear(w, c); return 1; }
    switch (cols[c].type) {
    case CT_NUM: if (!num_word(t, &v) && !parse_num(t, cols[c].dec, &v)) return 0; w->x[c].v = v; return 1;
    case CT_DATE: if (!parse_date(t, &v)) return 0; w->x[c].v = v; return 1;
    default: {
        char *s = (char *)malloc(strlen(t) + 1);
        if (!s) return 0;
        strcpy(s, t);
        free(w->x[c].s); w->x[c].s = s;
        return 1;
    }
    }
}
void cell_text(char *s, int size, const row *w, int c)
{
    char t[24];
    s32 v;
    s[0] = 0;
    if (!w->x) return;
    if (cols[c].type == CT_TEXT) { if (w->x[c].s) { strncpy(s, w->x[c].s, size - 1); s[size - 1] = 0; } return; }
    if ((v = w->x[c].v) == NOVAL) return;
    if (cols[c].type == CT_NUM && !CELL_FINITE(v)) { strncpy(s, v == VINF ? "inf" : "-inf", size - 1); s[size - 1] = 0; return; }
    if (cols[c].type == CT_DATE) sprintf(t, "%04ld-%02ld-%02ld", (long)(v / 10000), (long)(v / 100 % 100), (long)(v % 100));
    else {
        long p = 1, a = v < 0 ? -(long)v : (long)v;
        int d;
        for (d = 0; d < cols[c].dec; d++) p *= 10;
        if (cols[c].dec) sprintf(t, "%s%ld.%0*ld", v < 0 ? "-" : "", a / p, (int)cols[c].dec, a % p);
        else sprintf(t, "%ld", (long)v);
    }
    strncpy(s, t, size - 1); s[size - 1] = 0;
}

/* ---- reading ---- */
static int is_end(int c) { return c == 0 || c == '\r' || c == '\n'; }
/* the fields of a line: if it has semicolons, only they separate -- a Brazilian or European spreadsheet's ("120;35,5;J1":
   its commas are decimal marks); else tabs, if it has them; else commas (a header's "dip direction" keeps its space,
   and a "quoted, field" keeps its comma -- "" inside is a quote). With none of them, blanks and / do ("045 30",
   "045/30"). A UTF-8 byte-order mark (Excel's "CSV UTF-8") is skipped */
static char line_sep(const char *s)                      /* ';' if the line has one outside quotes; else tab; else ','; else 0 */
{
    int q = 0, semi = 0, tab = 0, comma = 0;
    for (; *s; s++) {
        if (*s == '"') q = !q;
        else if (!q) { if (*s == ';') semi = 1; else if (*s == '\t') tab = 1; else if (*s == ',') comma = 1; }
    }
    return semi ? ';' : tab ? '\t' : comma ? ',' : 0;
}
static int split(char *line, char **f, int max)
{
    int k = 0;
    char sep = line_sep(line);                           /* (a quoted "J1; north" doesn't make the file a ';' one) */
    int csv = sep != 0;
    char *p = line, *e, *o;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    while (*p && k < max) {
        while (*p == ' ' || (!csv && (*p == '/' || *p == '\t'))) p++;
        if (is_end(*p) || (*p == '#' && !csv)) break;
        if (csv && *p == '"') {
            f[k++] = o = ++p;
            while (!is_end(*p)) {
                if (*p == '"') { if (p[1] == '"') { *o++ = '"'; p += 2; continue; } p++; break; }
                *o++ = *p++;
            }
            while (*p == ' ') p++;
            if (*p == sep) { *o = 0; p++; continue; }
            *o = 0;
            break;
        }
        f[k++] = p;
        while (!is_end(*p) && (csv ? *p != sep : (*p != ' ' && *p != '/' && *p != '\t'))) p++;
        for (e = p; e > f[k - 1] && e[-1] == ' '; e--) ;
        if (is_end(*p)) { *e = 0; break; }
        p++;
        *e = 0;
    }
    return k;
}
#ifndef FIELD_EDITION
int data_split(char *line, char **f, int max) { return split(line, f, max); }
#endif
static int has_letter(const char *s) { for (; *s; s++) if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')) return 1; return 0; }
static int is_any(const char *s, const char *const *names) { for (; *names; names++) if (lower_eq(s, *names)) return 1; return 0; }

/* a number written with its thousands grouped -- 7.123.456,78, 1,234,567, 12.345,6 -- which StarStereo won't guess at:
   two marks of one kind, or a different one after them, with three digits between (28.11.1991 is a date, not this) */
static int grouped(const char *s)
{
    char mark = 0;
    int marks = 0, run = 0, first = 1;
    while (*s == ' ') s++;
    if (*s == '-' || *s == '+') s++;
    for (; *s && *s != ' '; s++) {
        if (*s >= '0' && *s <= '9') { run++; continue; }
        if (*s != '.' && *s != ',') return 0;
        if (mark && *s != mark) {                        /* the other mark: the decimals follow -- after a group of three */
            if (run != 3) return 0;
            for (s++; *s >= '0' && *s <= '9'; s++) ;
            while (*s == ' ') s++;
            return !*s;
        }
        if (first ? (run < 1 || run > 3) : run != 3) return 0;
        mark = *s; marks++; run = 0; first = 0;
    }
    return marks >= 2 && run == 3;
}
static char grouped_note[80];                            /* (a column of them: said when the file opens) */

/* an extra column read as text, given its type now that all of it is in: numbers if every value is one (in as many
   decimals as the most precise, up to 4), dates if every value is one, else text. A column that would be numbers but
   for thousands separators stays text, and is named, rather than misread */
static void settle_type(int c)
{
    long i;
    int dec = 0, d, any = 0, nums = 1, dates = 1, nearly = 1;
    const char *one = 0;                                 /* (the first value with its thousands grouped) */
    s32 v;
    for (i = 0; i < nrows; i++) {
        const char *t = rows[i].x[c].s;
        if (!t) continue;
        any = 1;
        if (nums && !num_word(t, &v)) { d = num_decimals(t); if (d < 0 || d > 4) nums = 0; else if (d > dec) dec = d; }
        if (dates && !parse_date(t, &v)) dates = 0;
        if (nearly && num_decimals(t) < 0 && !num_word(t, &v)) { if (grouped(t)) { if (!one) one = t; } else nearly = 0; }
    }
    if (one && nearly && !grouped_note[0]) sprintf(grouped_note, "%.12s has thousands separators (%.14s): text, not numbers", cols[c].name, one);
    if (!any || (!nums && !dates)) return;
    if (nums) for (i = 0; i < nrows; i++) if (rows[i].x[c].s && !num_word(rows[i].x[c].s, &v) && !parse_num(rows[i].x[c].s, dec, &v)) { nums = 0; break; }
    if (!nums && !dates) return;
    for (i = 0; i < nrows; i++) {
        char *t = rows[i].x[c].s;
        v = NOVAL;
        if (t) { if (nums) { if (!num_word(t, &v)) parse_num(t, dec, &v); } else parse_date(t, &v); free(t); }
        rows[i].x[c].v = v;
    }
    cols[c].type = (char)(nums ? CT_NUM : CT_DATE);
    cols[c].dec = (char)(nums ? dec : 0);
}

#define MAXF 40
/* the next line of f: one put back first (GeoEAS needs to look ahead), or 0 at the end */
static char back[1024];
static int has_back;
/* a line read, a UTF-8 byte-order mark (Excel's "CSV UTF-8") taken off its start -- before anything looks at its first
   character: a comment (# or ;) right after one is still a comment, skipped whole */
static char *read_line(FILE *f, char *line, int size)
{
    if (!fgets(line, size, f)) return 0;
    if ((unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF) memmove(line, line + 3, strlen(line + 3) + 1);
    return line;
}
static char *next_line(FILE *f, char *line, int size)
{
    if (has_back) { has_back = 0; strcpy(line, back); return line; }
    return read_line(f, line, size);
}
static int all_digits(const char *s)
{
    int k = 0;
    while (*s == ' ' || *s == '\t') s++;
    for (; *s >= '0' && *s <= '9'; s++) k++;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    return k && !*s;
}

/* a dataset's rows from f (open), into the active dataset. map: the columns chosen by hand (dd, dip, type, label: -1 none;
   then strike-not-dip-direction, and the kind when there is no type), or 0 to find them by the header. stop: in a
   document, the line that starts the next [section] is put here and reading stops; 0: read to the end */
int data_read(FILE *f, int want, const int *map, char *stop, char *m)
{
    static const char *const DD[] = { "dip direction", "dipdir", "dip_dir", "dd", "dip dir", "dip_dir_or_trend", "azimuth",
                                      "dip azimuth", "dipazimuth", "dip_azimuth", "dip-direction", "dip_direction", "azi", "az", "ddir", 0 };
    static const char *const DIP[] = { "dip", "dip_or_plunge", "inclination", 0 };
    static const char *const LB[] = { "label", "name", "id", "station", "note", "comment", 0 };
    char line[1024], *fld[MAXF];
    signed char xmap[MAXF];
    int c1 = 0, c2 = 1, ct = -1, cl = -1, cs = -1, nf, k, hdr = 0, deflt = want < 0 ? -1 : want, rhr = 0, kd, first = 1, tk = -1, pk = -1;
#ifndef FIELD_EDITION
    int corelog = 0;
#endif
    long skip = 0;
    s32 x, y;
    rows_clear();
#ifdef FIELD_EDITION
    {   /* 1.9: the lines counted first and the table made once, at that size -- growing it holds the old table and the
           new at once, and other blocks sit after it, so it can't grow in place: on a small machine, half the rows */
        long at = ftell(f), nl = 1;
        int ch;
        while ((ch = getc(f)) != EOF) if (ch == '\n') nl++;
        fseek(f, at, SEEK_SET);
        if (nl > cap && nl < 1600) { row *r = (row *)realloc(rows, (size_t)nl * sizeof *rows); if (r) { rows = r; cap = nl; } }
    }
#endif
    has_back = 0;
    if (stop) stop[0] = 0;
    memset(xmap, -1, sizeof xmap);
    while (next_line(f, line, sizeof line)) {
        if (stop && line[0] == '[') { strcpy(stop, line); break; }
        if (line[0] == '#' || line[0] == ';') continue;
        if (first) {                                     /* GeoEAS: a title, the number of variables, their names a line each */
            char second[1024];
            first = 0;
            if (fgets(second, sizeof second, f)) {
                if (all_digits(second) && atoi(second) >= 2 && atoi(second) <= MAXF) {
                    int nv = atoi(second);
                    line[0] = 0;
                    for (k = 0; k < nv && fgets(second, sizeof second, f); k++) {
                        second[strcspn(second, "\r\n")] = 0;
                        if (k) strcat(line, ",");
                        if (strlen(line) + strlen(second) < sizeof line - 2) strcat(line, second);
                    }
                    strcat(line, "\n");                  /* -- now a header like any other */
                } else { strcpy(back, second); has_back = 1; }
            }
        }
        if (!hdr && has_letter(line) && !(line[0] >= '0' && line[0] <= '9')) {      /* a header: which columns */
            nf = split(line, fld, MAXF);
            c1 = c2 = -1;                                /* (found by name below; else the first two, as without a header) */
            for (k = 0; k < nf; k++) {
                if (lower_eq(fld[k], "type") || lower_eq(fld[k], "kind")) ct = k;
                else if (is_any(fld[k], DD)) { c1 = k; if (deflt < 0) deflt = 0; }
                else if (lower_eq(fld[k], "strike")) { if (deflt < 0 || c1 == 0) { c1 = k; rhr = 1; deflt = 0; } else cs = k; }
                else if (lower_eq(fld[k], "trend")) tk = k;
                else if (is_any(fld[k], DIP)) c2 = k;
                else if (lower_eq(fld[k], "plunge")) pk = k;
                else if (cl < 0 && is_any(fld[k], LB)) cl = k;
            }
            /* trend and plunge are the attitude only where there is no plane's (a dip direction or strike, a dip);
               beside one, a fault file's slip line: the dataset's own columns (FAULT.H) */
            if (c1 < 0 && c2 < 0 && tk >= 0 && pk >= 0) { c1 = tk; c2 = pk; if (deflt < 0) deflt = 1; }
            if (c1 < 0) c1 = 0;
            if (c2 < 0) c2 = 1;
#ifndef FIELD_EDITION
            {                                            /* a core log (alpha, beta): every column its own, attitudes to come */
                int ka = 0, kb = 0;
                for (k = 0; k < nf; k++) { if (lower_eq(fld[k], "alpha")) ka = 1; if (lower_eq(fld[k], "beta")) kb = 1; }
                if (ka && kb && !map) { corelog = 1; c1 = c2 = ct = cs = -1; }
            }
#endif
            if (map) { c1 = map[0]; c2 = map[1]; ct = map[2]; cl = map[3]; rhr = map[4]; deflt = map[5]; cs = -1; }   /* by hand */
            /* the rest: the dataset's own -- but not a strike beside a dip direction (wuffle's logs carry both): it is
               derived, and kept it would go stale the first time the dip direction is edited */
            for (k = 0; k < nf; k++)
                if (k != ct && k != c1 && k != c2 && k != cl && (k != cs || c1 == cs) && fld[k][0] && col_add(ncols, fld[k], CT_TEXT, 0)) xmap[k] = (signed char)(ncols - 1);
            hdr = 1;
            continue;
        }
        if (!hdr && map) { c1 = map[0]; c2 = map[1]; ct = map[2]; cl = map[3]; rhr = map[4]; deflt = map[5]; }
        hdr = 1;
        nf = split(line, fld, MAXF);
        if (!nf) continue;
#ifndef FIELD_EDITION
        if (corelog) {                                   /* (a row of the log: no attitude yet) */
            if (!grow(nrows + 1) || !cells_new(&rows[nrows])) { sprintf(m, "out of memory at %ld rows", nrows); return 0; }
            rows[nrows].kind = 0; rows[nrows].flags = 0; rows[nrows].a1 = rows[nrows].a2 = NOVAL;
            rows[nrows].label[0] = 0;
            if (cl >= 0 && nf > cl) { text_copy(rows[nrows].label, fld[cl], LBL); }
            for (k = 0; k < nf; k++) if (xmap[k] >= 0) cell_put(&rows[nrows], xmap[k], fld[k]);
            nrows++;
            continue;
        }
#endif
        if (nf <= c1 || nf <= c2) { skip++; continue; }
        kd = deflt < 0 ? 0 : deflt;
        if (ct >= 0 && nf > ct) kd = (lower_eq(fld[ct], "line") || lower_eq(fld[ct], "l") || lower_eq(fld[ct], "lineation")) ? 1 : 0;
        if (!st_parse_deg(fld[c1], &x) || !st_parse_deg(fld[c2], &y) || y < 0 || y > (90L << 16)) { skip++; continue; }
        if (rhr && kd == 0) x += 90L << 16;
        if (!grow(nrows + 1) || !cells_new(&rows[nrows])) { sprintf(m, "out of memory at %ld rows", nrows); return 0; }
        rows[nrows].kind = (char)kd;
        rows[nrows].flags = 0;
        rows[nrows].label[0] = 0;
        if (cl >= 0 && nf > cl) { text_copy(rows[nrows].label, fld[cl], LBL); }
        for (k = 0; k < nf; k++) if (xmap[k] >= 0) cell_put(&rows[nrows], xmap[k], fld[k]);
        data_set(nrows, x, y);
        nrows++;
    }
    grouped_note[0] = 0;
    for (k = 0; k < ncols; k++) settle_type(k);
    skipped = skip; changed = 0;
    akind = 0;
    data_refresh();
    if (nplanes < nlines) { akind = 1; data_refresh(); }
#ifndef FIELD_EDITION
    if (corelog) sprintf(m, "%ld rows of a core log (alpha, beta): Oriented core makes them planes", nrows);
    else
#endif
    sprintf(m, "%ld plane%s, %ld line%s%s", nplanes, nplanes == 1 ? "" : "s", nlines, nlines == 1 ? "" : "s", skip ? " (rows skipped)" : "");
    if (grouped_note[0]) { strcat(m, "; "); strcat(m, grouped_note); }
    return 1;
}
int data_load_map(const char *path, int want, const int *map, char *m)
{
    FILE *f = file_open(path, "r");
    char t[120];
    int ok;
    if (!f) { sprintf(m, "can't open %s", path); return 0; }
    if (fgets(t, sizeof t, f) && strstr(t, "StarStereo") && (strstr(t, "document") || !strncmp(t, "[StarStereo]", 12))) {
        fclose(f);                                       /* (a .SSD: STAR93 opens it; read as data, it would be nonsense) */
        sprintf(m, "%.60s is a StarStereo 93 document: open it in Windows (or save its data as CSV there)", path);
        return 0;
    }
    rewind(f);
    ok = data_read(f, want, map, 0, t);
    fclose(f);
    if (!ok) { strcpy(m, t); return 0; }
    text_copy(fname, path, sizeof fname);
    sprintf(m, "%s: %s", path, t);
    return 1;
}
int data_load(const char *path, int want, char *m) { return data_load_map(path, want, 0, m); }

#ifndef FIELD_EDITION                                    /* (the 16-bit field edition has no mapping dialog) */
/* which of a file's columns hold numbers, judged on the first row of data under its header (comments skipped):
   isnum[k] 1 or 0; the row's fields, or 0 -- the column-mapping dialog's first guess (the first two numeric columns:
   a station name in the first column is no direction) */
int data_first_numbers(const char *path, int *isnum, int max)
{
    FILE *f = file_open(path, "r");
    char line[1024], *fld[MAXF];
    int nf = 0, k, rowsseen = 0;
    if (!f) return 0;
    while (read_line(f, line, sizeof line)) {
        if (line[0] == '#' || line[0] == ';' || line[0] == '\r' || line[0] == '\n') continue;
        if (!rowsseen++) continue;                       /* (the header) */
        nf = split(line, fld, MAXF);
        for (k = 0; k < nf && k < max; k++) isnum[k] = num_decimals(fld[k]) >= 0;
        break;
    }
    fclose(f);
    return nf < max ? nf : max;
}
/* a file's column names, as the mapping dialog offers them: its header's fields (GeoEAS: its variable names); 0 if
   it has no header */
int data_header(const char *path, char names[][CNAME], int max)
{
    FILE *f = file_open(path, "r");
    char line[1024], second[1024], *fld[MAXF];
    int nf = 0, k;
    if (!f) return 0;
    while (read_line(f, line, sizeof line) && (line[0] == '#' || line[0] == ';')) ;
    if (read_line(f, second, sizeof second) && all_digits(second)) {      /* GeoEAS */
        int nv = atoi(second);
        for (k = 0; k < nv && k < max && fgets(second, sizeof second, f); k++) {
            second[strcspn(second, "\r\n")] = 0;
            text_copy(names[k], second, CNAME);
        }
        fclose(f);
        return k;
    }
    fclose(f);
    if (!has_letter(line) || (line[0] >= '0' && line[0] <= '9')) return 0;
    nf = split(line, fld, MAXF);
    for (k = 0; k < nf && k < max; k++) { text_copy(names[k], fld[k], CNAME); }
    return k;
}
#endif

/* ---- saving: wuffle's field-log columns, so a file edited here opens in wuffle; then the dataset's own ---- */
/* the separator and decimal mark: ',' and '.' for the field-log CSV (and an .SSD's copy of the data); data_write_as
   asks for others -- ';' and ',' for a Brazilian or European spreadsheet, a tab and Windows' own mark for the
   clipboard -- and for the selected rows only */
#ifndef FIELD_EDITION
static char csep = ',', cdec = '.';
static int csel = 0;
static void eu_num(char *t) { if (cdec != '.') for (; *t; t++) if (*t == '.') *t = cdec; }
#else
#define csep ','
#define eu_num(t) ((void)0)
#endif
static void put_field(FILE *f, const char *s)
{
    fputc(csep, f);
    if (!strpbrk(s, ",;\"\t")) { fputs(s, f); return; }
    fputc('"', f);
    for (; *s; s++) { if (*s == '"') fputc('"', f); fputc(*s, f); }
    fputc('"', f);
}
long data_write(FILE *f)                                 /* the rows (with an attitude) written; how many */
{
    long i, w = 0;
    int c;
    char v1[16], v2[16], t[256];
    fprintf(f, "type%cdip_dir_or_trend%cdip_or_plunge", csep, csep);
    put_field(f, "label");
    for (c = 0; c < ncols; c++) put_field(f, cols[c].name);
    fputc('\n', f);
    for (i = 0; i < nrows; i++) {
        if (!data_valid(&rows[i])) continue;
#ifndef FIELD_EDITION
        if (csel && !(rows[i].flags & ROW_SEL)) continue;
#endif
        fval(v1, rows[i].a1); fval(v2, rows[i].a2); eu_num(v1); eu_num(v2);
        fprintf(f, "%s%c%s%c%s", rows[i].kind ? "line" : "plane", csep, v1, csep, v2);
        put_field(f, rows[i].label);
        for (c = 0; c < ncols; c++) { cell_text(t, sizeof t, &rows[i], c); if (cols[c].type != CT_TEXT && cols[c].type != CT_DATE) eu_num(t); put_field(f, t); }
        fputc('\n', f);
        w++;
    }
    return w;
}
int data_save(const char *path, char *m)
{
    FILE *f = file_open(path, "w");
    long w;
    if (!f) { sprintf(m, "can't write %s", path); return 0; }
    w = data_write(f);
    if (ferror(f)) { fclose(f); sprintf(m, "couldn't write %s", path); return 0; }
    fclose(f);
    text_copy(fname, path, sizeof fname);
    changed = 0;
    sprintf(m, "saved %s: %ld rows", path, w);
    return 1;
}
#ifndef FIELD_EDITION
int data_save_eu(const char *path, char *m)              /* ... for a Brazilian or European spreadsheet: ';' and decimal commas */
{
    int ok;
    csep = ';'; cdec = ',';
    ok = data_save(path, m);
    csep = ','; cdec = '.';
    if (ok) strcat(m, " (';' and decimal commas)");
    return ok;
}
long data_write_as(FILE *f, char sep, char dec, int selonly)
{
    long w;
    csep = sep; cdec = dec; csel = selonly;
    w = data_write(f);
    csep = ','; cdec = '.'; csel = 0;
    return w;
}
#endif
