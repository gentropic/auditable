/*
 * STARSTER.C -- STARSTER 93, the Professional DOS engine of StarStereo 93.
 *
 *   STARSTER [file] [/X | /12] [/P | /L] [/WULFF] [/KAMB | /PCT] [/PCX out.pcx] [/BATCH]
 *
 * Reads attitudes as text -- wuffle's CSVs (its field log, a desk export) or
 * plain pairs, "dipdir dip" or "trend plunge" a line -- and draws them on an
 * equal-area (Schmidt) or equal-angle (Wulff) net, lower hemisphere, with the
 * orientation tensor's axes, Woodcock's K, and Kamb or 1% contours. /PCX writes
 * the picture and stops (batch); /BATCH prints the report and stops.
 *
 * Design fiction: StarStereo is wuffle's imagined ancestor, written in 2026 as
 * if it shipped in 1993. MIT licence. The arithmetic is integers only (STEREO.C).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stereo.h"
#include "gfx.h"
#include "vga.h"

#define VERSION   "STARSTER 93 v3.0"
#define G         40                     /* the counting grid, as wuffle's */
#define MAXGC     46

/* ---- the data ---- */
static char  fname[80] = "";
static int   kind = 0;                   /* 0 planes, 1 lines */
static long  n = 0, skipped = 0;
static dvec *dv = 0;                     /* poles (planes) or lines */
static s32  *a1 = 0, *a2 = 0;            /* as read: dip direction / dip, or trend / plunge */

/* ---- what is shown ---- */
static int vmode = VM_12, proj = ST_EQUAL_AREA, show_data = 1, show_gc = -1, contour = 0, show_stats = 1;
static char msg[120] = "";

/* ---- the analysis, worked out when the data or the net changes ---- */
static int dirty = 1, cdirty = 1;
static st_eigen E;
static s32 K, rbar;
static int Kinf;
static dvec mean;
static long counts[G * G];

/* ---- colours: the same indices, two palettes -- paper for 12h, a dark preview for Mode X ---- */
enum { C_BG, C_INK, C_GRID, C_POLE, C_LINE, C_GC, C_AXIS, C_BAR, C_BARTXT, C_KEY, C_C1, C_C2, C_C3, C_C4, C_DIM, C_HI };
static unsigned char pal12[256 * 3] = {
    255, 255, 255,   0, 0, 0,   190, 190, 190,   200, 0, 0,   0, 70, 200,   0, 130, 60,   150, 0, 150,   0, 0, 128,
    255, 255, 255,   255, 255, 0,   0, 160, 160,   0, 120, 200,   230, 130, 0,   200, 0, 0,   110, 110, 110,   0, 0, 160 };
static unsigned char palx[256 * 3] = {
    0, 0, 40,   230, 230, 230,   30, 60, 110,   255, 210, 60,   90, 200, 255,   110, 220, 120,   255, 110, 255,   0, 120, 160,
    255, 255, 255,   255, 255, 0,   60, 120, 255,   60, 220, 220,   255, 170, 40,   255, 60, 60,   120, 130, 160,   255, 255, 255 };

/* ---- numbers without floating point ---- */
static void fdeg(char *s, s32 q16, int width)            /* Q16.16 degrees -> "047" (rounded) */
{
    long v = (long)((q16 + 32768L) >> 16);
    sprintf(s, "%0*ld", width, v % 360);
}
static void fdec(char *s, s32 v, int shift, int dec)      /* fixed point -> "0.5883", rounded */
{
    s32 scale = 1, whole, frac;
    int i, neg = v < 0;
    u32 a = neg ? (u32)0 - (u32)v : (u32)v;
    for (i = 0; i < dec; i++) scale *= 10;
    whole = (s32)(a >> shift);
    frac = (mulsh((s32)(a & ((1UL << shift) - 1)), 2 * scale, shift) + 1) / 2;
    if (frac >= scale) { whole++; frac -= scale; }
    sprintf(s, "%s%ld.%0*ld", neg ? "-" : "", (long)whole, dec, (long)frac);
}
static void fatt(char *s, const dvec *v, int plane)       /* a direction as "047/53" */
{
    s32 x, y;
    char t1[8], t2[8];
    if (plane) st_to_plane(v, &x, &y); else st_to_line(v, &x, &y);
    fdeg(t1, x, 3); fdeg(t2, y, 2);
    sprintf(s, "%s/%s", t1, t2);
}

/* ---- reading a file ---- */
static int lower_eq(const char *a, const char *b)
{
    while (*a && *b) { char x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (x != y) return 0; a++; b++; }
    return !*a && !*b;
}
/* the fields of a line: if it has commas, semicolons or tabs, only those
   separate (a header's "dip direction" keeps its space); else blanks and /
   do ("045 30", "045/30") */
static int is_end(int c) { return c == 0 || c == '\r' || c == '\n'; }
static int split(char *line, char **f, int max)
{
    int k = 0, csv = strpbrk(line, ",;\t") != 0;
    char *p = line, *e;
    while (*p && k < max) {
        while (*p == ' ' || (!csv && (*p == '/' || *p == '\t'))) p++;
        if (is_end(*p) || *p == '#') break;
        f[k++] = p;
        while (!is_end(*p) && (csv ? (*p != ',' && *p != ';' && *p != '\t') : (*p != ' ' && *p != '/' && *p != '\t'))) p++;
        for (e = p; e > f[k - 1] && e[-1] == ' '; e--) ;
        if (is_end(*p)) { *e = 0; break; }
        p++;
        *e = 0;
    }
    return k;
}
static int has_letter(const char *s) { for (; *s; s++) if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')) return 1; return 0; }

static int load(const char *path, int want)               /* want: -1 from the file, 0 planes, 1 lines */
{
    FILE *f = fopen(path, "r");
    char line[512], *fld[16], typ[16];
    int c1 = 0, c2 = 1, ct = -1, nf, k, hdr = 0, lk, rhr = 0;
    long cap = 1024, m = 0, skip = 0, r;
    dvec *D;
    s32 *A1, *A2, x, y;
    if (!f) { sprintf(msg, "can't open %s", path); return 0; }
    D = (dvec *)malloc(cap * sizeof *D); A1 = (s32 *)malloc(cap * sizeof *A1); A2 = (s32 *)malloc(cap * sizeof *A2);
    lk = want;
    typ[0] = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        if (!hdr && has_letter(line) && !(line[0] >= '0' && line[0] <= '9')) {     /* a header: which columns */
            nf = split(line, fld, 16);
            for (k = 0; k < nf; k++) {
                if (lower_eq(fld[k], "type")) ct = k;
                else if (lower_eq(fld[k], "dip direction") || lower_eq(fld[k], "dipdir") || lower_eq(fld[k], "dip_dir") || lower_eq(fld[k], "dd")
                      || lower_eq(fld[k], "dip dir") || lower_eq(fld[k], "dip_dir_or_trend") || lower_eq(fld[k], "azimuth")) { c1 = k; if (lk < 0) lk = 0; }
                else if (lower_eq(fld[k], "strike")) { if (lk < 0 || c1 == 0) { c1 = k; rhr = 1; lk = 0; } }
                else if (lower_eq(fld[k], "trend")) { c1 = k; if (lk < 0) lk = 1; }
                else if (lower_eq(fld[k], "dip") || lower_eq(fld[k], "dip_or_plunge")) c2 = k;
                else if (lower_eq(fld[k], "plunge")) { c2 = k; if (lk < 0) lk = 1; }
            }
            hdr = 1;
            continue;
        }
        nf = split(line, fld, 16);
        if (nf <= c1 || nf <= c2) continue;
        if (ct >= 0 && nf > ct) {                         /* a field log: planes and lines; the first kind seen is read */
            if (!typ[0]) { strncpy(typ, fld[ct], 15); typ[15] = 0; if (lk < 0) lk = lower_eq(typ, "line"); }
            if (!lower_eq(fld[ct], typ)) { skip++; continue; }
        }
        if (!st_parse_deg(fld[c1], &x) || !st_parse_deg(fld[c2], &y)) { skip++; continue; }
        if (y < 0 || y > (90L << 16)) { skip++; continue; }
        if (rhr) x += 90L << 16;
        if (m == cap) {
            cap *= 2;
            D = (dvec *)realloc(D, cap * sizeof *D); A1 = (s32 *)realloc(A1, cap * sizeof *A1); A2 = (s32 *)realloc(A2, cap * sizeof *A2);
            if (!D || !A1 || !A2) { fclose(f); sprintf(msg, "out of memory at %ld", m); return 0; }
        }
        A1[m] = deg_norm(x); A2[m] = y;
        m++;
    }
    fclose(f);
    if (lk < 0) lk = 0;
    for (r = 0; r < m; r++) { if (lk) st_line(A1[r], A2[r], &D[r]); else st_pole(A1[r], A2[r], &D[r]); }
    free(dv); free(a1); free(a2);
    dv = D; a1 = A1; a2 = A2; n = m; skipped = skip; kind = lk;
    strncpy(fname, path, sizeof fname - 1);
    dirty = cdirty = 1;
    if (show_gc < 0 || show_gc == 2) show_gc = kind == 0 && n <= 60 ? 2 : -1;   /* 2: on by itself, -1: off by itself */
    sprintf(msg, "%s: %ld %s%s", path, n, kind ? "lines" : "planes", skip ? " (some lines skipped)" : "");
    return 1;
}

/* ---- the analysis ---- */
static void analyse(void)
{
    s32 T[6];
    if (!dirty) return;
    dirty = 0;
    if (n < 2) return;
    st_tensor(dv, n, T);
    st_eigen3(T, &E);
    K = st_woodcock(&E, &Kinf);
    st_mean(dv, n, &mean, &rbar);
}

/* ---- the picture ---- */
typedef struct { int cx, cy, r, px, tall, lh, small; } layout;
static layout lay_of(const gfx *g)
{
    layout L;
    if (g->w >= 640) { L.cx = 238; L.cy = 242; L.r = 200; L.px = 470; L.tall = 1; L.lh = 16; L.small = 0; }
    else { L.cx = 114; L.cy = 130; L.r = 96; L.px = 224; L.tall = 0; L.lh = 9; L.small = 1; }
    return L;
}
static void at(const layout *L, s32 x, s32 y, int *sx, int *sy)            /* net (Q2.30) -> pixels */
{
    *sx = L->cx + (int)mulsh(x, L->r, 30);
    *sy = L->cy - (int)mulsh(y, L->r, 30);
}
static void dot_at(const layout *L, const dvec *d, int *sx, int *sy)
{
    s32 x, y;
    st_project(d, proj, &x, &y);
    at(L, x, y, sx, sy);
}
/* a run of directions: the lower-hemisphere stretches only, as lines */
static void path(gfx *g, const layout *L, const dvec *v, int k, int c, int dash)
{
    int i, x0 = 0, y0 = 0, x1, y1, have = 0;
    dvec w;
    for (i = 0; i < k; i++) {
        if (v[i].u > (1L << 22)) { have = 0; continue; }
        w = v[i];
        if (w.u > 0) w.u = 0;          /* on the horizon, give or take a rounding: not the antipode */
        dot_at(L, &w, &x1, &y1);
        if (have) { if (dash) g_dline(g, x0, y0, x1, y1, c, 3, 3); else g_line(g, x0, y0, x1, y1, c); }
        x0 = x1; y0 = y1; have = 1;
    }
}

static void graticule(gfx *g, const layout *L)
{
    dvec pole, ax, pts[73];
    int k, s;
    /* every 10 degrees, up to and INCLUDING 90: the vertical N-S plane (the meridian of dip 90) and the E-W great
       circle (the parallel of 90) are the net's two diameters, drawn once each */
    for (k = 1; k <= 9; k++) {                      /* meridians: planes striking north, dipping east and west */
        for (s = 0; s < (k < 9 ? 2 : 1); s++) {
            st_pole((s ? 270L : 90L) << 16, (long)(k * 10) << 16, &pole);
            st_gcircle(&pole, pts, MAXGC);
            path(g, L, pts, MAXGC, C_GRID, 0);
        }
    }
    for (k = 1; k <= 9; k++) {                      /* parallels: small circles about the north-south axis */
        for (s = 0; s < (k < 9 ? 2 : 1); s++) {
            ax.e = 0; ax.n = s ? -FRAC_ONE : FRAC_ONE; ax.u = 0;
            st_scircle(&ax, (long)(k * 10) << 16, pts, 73);
            path(g, L, pts, 73, C_GRID, 0);
        }
    }
    g_circle(g, L->cx, L->cy, L->r, C_INK);
    g_line(g, L->cx, L->cy - L->r, L->cx, L->cy - L->r - 6, C_INK);
    g_text(g, L->cx - 3, L->cy - L->r - (L->tall ? 24 : 15), "N", C_INK, L->tall);
    g_line(g, L->cx - 4, L->cy, L->cx + 4, L->cy, C_INK);
    g_line(g, L->cx, L->cy - 4, L->cx, L->cy + 4, C_INK);
}

/* marching squares over the counts: a level's crossings, interpolated in counts */
static void level(gfx *g, const layout *L, s32 thr, int c)          /* thr: counts, Q16.16 */
{
    s32 step = divsh(2, G - 1, 30), v[4], px[4], py[4], t, ex[4], ey[4];
    int i, j, k, m, e, sx0, sy0, sx1, sy1;
    long q[4];
    for (j = 0; j < G - 1; j++) for (i = 0; i < G - 1; i++) {
        q[0] = counts[j * G + i]; q[1] = counts[j * G + i + 1]; q[2] = counts[(j + 1) * G + i + 1]; q[3] = counts[(j + 1) * G + i];
        if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
        px[0] = -FRAC_ONE + i * step; py[0] = FRAC_ONE - j * step;
        px[1] = px[0] + step; py[1] = py[0];
        px[2] = px[1]; py[2] = py[0] - step;
        px[3] = px[0]; py[3] = py[2];
        m = 0;
        for (k = 0; k < 4; k++) { v[k] = (s32)(q[k] << 16); if (v[k] >= thr) m |= 1 << k; }
        if (m == 0 || m == 15) continue;
        e = 0;
        for (k = 0; k < 4; k++) {                   /* each edge the level crosses */
            int a = k, b = (k + 1) & 3;
            if (((m >> a) & 1) == ((m >> b) & 1)) continue;
            t = divsh(thr - v[a], v[b] - v[a], 16);
            ex[e] = px[a] + mulsh(px[b] - px[a], t, 16);
            ey[e] = py[a] + mulsh(py[b] - py[a], t, 16);
            e++;
        }
        for (k = 0; k + 1 < e; k += 2) {
            at(L, ex[k], ey[k], &sx0, &sy0); at(L, ex[k + 1], ey[k + 1], &sx1, &sy1);
            g_line(g, sx0, sy0, sx1, sy1, c);
        }
    }
}

static void progress(gfx *g, const layout *L, int done, int total)
{
    int w = L->small ? 120 : 240, x = L->cx - w / 2, y = L->cy - 6;
    g_fill(g, x - 2, y - 2, x + w + 2, y + 10, C_BG);
    g_rect(g, x - 2, y - 2, x + w + 2, y + 10, C_INK);
    g_fill(g, x, y, x + w * done / total, y + 8, C_HI);
    vga_show(g);
}

static void count(gfx *g, const layout *L, int live)
{
    s32 cosc;
    int j;
    if (!cdirty) return;
    cosc = contour == 1 ? st_kamb_cos(n) : st_percent_cos(1L << 16);
    for (j = 0; j < G; j++) {
        st_counts_row(dv, n, proj, G, cosc, j, counts + (long)j * G);
        if (live && (j & 3) == 3) progress(g, L, j + 1, G);
    }
    cdirty = 0;
}

static void keybar(gfx *g, const layout *L)
{
    static const char *lab[10] = { "Help", "Open", "Net", "Data", "Circle", "Contr", "Stats", "PCX", "Mode", "Quit" };
    int k, x = 0, y = g->h - L->lh;
    char t[4];
    g_fill(g, 0, y, g->w - 1, g->h - 1, C_BAR);
    if (L->small) { g_text(g, 4, y + 1, "F1 help  F9 640x480  F10 quit", C_BARTXT, 0); return; }
    for (k = 0; k < 10; k++) {
        sprintf(t, "%d", k + 1);
        x = g_text(g, x + (k ? 8 : 0), y, t, C_KEY, 1);
        g_fill(g, x, y, x + 47, y + 15, C_GC);
        g_text(g, x, y, lab[k], C_BARTXT, 1);
        x += 48;
    }
}

static void render(gfx *g, int live)
{
    layout L = lay_of(g);
    char s[96], t1[16];
    int i, x, y, ty, k;
    dvec pts[MAXGC];
    static const char *nm[3] = { "S1", "S2", "S3" };
    analyse();
    if (n && contour && cdirty) count(g, &L, live);      /* the progress bar over the last picture, then a new one */
    g_clear(g, C_BG);
    g_fill(g, 0, 0, g->w - 1, L.lh - 1, C_BAR);
    g_text(g, 4, 0, L.small ? "STARSTER 93" : VERSION "  -  Professional DOS engine", C_BARTXT, L.tall);
    if (!L.small) g_text(g, g->w - 8 * 14 - 4, 0, "StarStereo 93", C_KEY, 1);
    graticule(g, &L);
    if (n && contour) {                               /* contours under the data */
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        for (k = 0; k < 4; k++) {
            s32 thr;
            if (contour == 1) thr = (s32)((2 * k + 2 + 3) * (long)divsh((s32)(3 * n), (s32)(n + 9), 16));     /* (L+3) sd */
            else thr = divsh((s32)((1L << k) * n), 100, 16);                                                     /* 1 2 4 8 % */
            g_clip(g, L.cx, L.cy, L.r);               /* the rim's nodes reach a little past it */
            level(g, &L, thr, lc[k]);
            g_clip(g, 0, 0, 0);
        }
    }
    if (n && show_gc > 0 && kind == 0)
        for (i = 0; i < n; i++) { st_gcircle(&dv[i], pts, MAXGC); path(g, &L, pts, MAXGC, C_GC, 0); }
    if (n && show_data)
        for (i = 0; i < n; i++) {
            dot_at(&L, &dv[i], &x, &y);
            if (kind == 0) g_fill(g, x - (L.small ? 0 : 1), y - (L.small ? 0 : 1), x + 1, y + 1, C_POLE);
            else g_circle(g, x, y, L.small ? 1 : 2, C_LINE);
        }
    if (n > 1 && show_stats && E.shape != ST_UNIFORM) {   /* the axes, and a girdle's great circle */
        if (E.shape == ST_GIRDLE) { st_gcircle(&E.vec[2], pts, MAXGC); path(g, &L, pts, MAXGC, C_AXIS, 1); }
        for (k = 0; k < 3; k++) {
            dot_at(&L, &E.vec[k], &x, &y);
            g_rect(g, x - 3, y - 3, x + 3, y + 3, C_AXIS);
            g_text(g, x + 5, y - 9, nm[k] + 1, C_AXIS, 0);
        }
    }
    /* the panel */
    ty = L.lh + 6;
    if (L.small) {
        sprintf(s, "%ld %s", n, kind ? "lines" : "planes"); g_text(g, L.px, ty, s, C_INK, 0); ty += L.lh;
        g_text(g, L.px, ty, proj ? "Wulff" : "Schmidt", C_DIM, 0); ty += L.lh;
    } else {
        g_text(g, L.px, ty, fname[0] ? fname : "(no file)", C_INK, 1); ty += L.lh;
        sprintf(s, "%ld %s", n, kind ? "lines" : "planes (poles)"); g_text(g, L.px, ty, s, C_INK, 1); ty += L.lh;
        g_text(g, L.px, ty, proj ? "equal-angle (Wulff)" : "equal-area (Schmidt)", C_DIM, 1); ty += L.lh;
        g_text(g, L.px, ty, "lower hemisphere", C_DIM, 1); ty += L.lh + 8;
    }
    if (n > 1 && show_stats) {
        for (k = 0; k < 3; k++) {
            fdec(t1, E.val[k], 30, L.small ? 2 : 4);
            fatt(s + 40, &E.vec[k], 0);
            sprintf(s, L.small ? "%s %s" : "%s %s  %s", nm[k], t1, s + 40);
            g_text(g, L.px, ty, s, C_INK, L.tall); ty += L.lh;
            if (L.small) { g_text(g, L.px + 8, ty, s + 40, C_DIM, 0); ty += L.lh; }
        }
        if (Kinf) strcpy(t1, "inf"); else fdec(t1, K, 16, 2);
        sprintf(s, L.small ? "K %s" : "K %s %s", t1, E.shape == ST_GIRDLE ? "girdle" : E.shape == ST_CLUSTER ? "cluster" : "uniform");
        g_text(g, L.px, ty, s, C_INK, L.tall); ty += L.lh;
        if (L.small) { g_text(g, L.px + 8, ty, E.shape == ST_GIRDLE ? "girdle" : E.shape == ST_CLUSTER ? "cluster" : "uniform", C_DIM, 0); ty += L.lh; }
        if (!L.small) {
            if (E.shape == ST_GIRDLE) { fatt(t1, &E.vec[2], 0); sprintf(s, "beta axis %s", t1); g_text(g, L.px, ty, s, C_AXIS, 1); ty += L.lh; }
            fatt(t1, &mean, kind == 0); fdec(s + 60, rbar, 30, 3);
            sprintf(s, "mean %s R %s", t1, s + 60); g_text(g, L.px, ty, s, C_INK, 1); ty += L.lh;
        }
    }
    if (contour) {
        ty += L.small ? 2 : 8;
        g_text(g, L.px, ty, contour == 1 ? (L.small ? "Kamb sigma" : "Kamb, 3 sigma cone") : "1% counting", C_INK, L.tall); ty += L.lh;
        for (k = 0; k < 4; k++) {
            static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
            g_fill(g, L.px, ty + (L.tall ? 6 : 2), L.px + 14, ty + (L.tall ? 9 : 4), lc[k]);
            if (contour == 1) sprintf(s, "%d sigma", 2 * k + 2); else sprintf(s, "%d %%", 1 << k);
            g_text(g, L.px + 20, ty, s, C_INK, L.tall); ty += L.lh;
        }
    }
    if (msg[0]) {                                     /* 12h: a line under the net; Mode X: the panel's foot */
        if (L.small) { strncpy(s, msg, 12); s[12] = 0; g_text(g, L.px, g->h - 2 * L.lh, s, C_DIM, 0); }
        else g_text(g, 4, g->h - L.lh - 10, msg, C_DIM, 0);
    }
    keybar(g, &L);
}

/* ---- the report ---- */
static void report(FILE *o)
{
    char s[40], t[16];
    int k;
    analyse();
    fprintf(o, "%s - Professional DOS engine\n", VERSION);
    fprintf(o, "%s: %ld %s", fname, n, kind ? "lines" : "planes");
    if (skipped) fprintf(o, " (%ld rows skipped)", skipped);
    fprintf(o, "\n");
    if (n < 2) return;
    fprintf(o, "orientation tensor of the %s\n", kind ? "lines" : "poles");
    for (k = 0; k < 3; k++) { fdec(t, E.val[k], 30, 4); fatt(s, &E.vec[k], 0); fprintf(o, "  S%d %s  axis %s\n", k + 1, t, s); }
    if (Kinf) strcpy(t, "inf"); else fdec(t, K, 16, 3);
    fprintf(o, "  K  %s  %s\n", t, E.shape == ST_GIRDLE ? "girdle" : E.shape == ST_CLUSTER ? "cluster" : "no preferred orientation");
    if (E.shape == ST_GIRDLE) { fatt(s, &E.vec[2], 0); fprintf(o, "  girdle axis (beta) %s\n", s); }
    fatt(s, &mean, kind == 0); fdec(t, rbar, 30, 4);
    fprintf(o, "  mean %s %s  R %s\n", kind ? "line" : "plane", s, t);
}

static int save_pcx(const gfx *g, const char *path)
{
    FILE *f = fopen(path, "wb");
    int ok;
    if (!f) { sprintf(msg, "can't write %s", path); return 0; }
    ok = g_pcx(g, g->w >= 640 ? pal12 : palx, f);
    fclose(f);
    sprintf(msg, ok ? "saved %s" : "couldn't write %s", path);
    return ok;
}

/* a line typed in the key bar's place */
static int ask(gfx *g, const char *q, char *buf, int max)
{
    layout L = lay_of(g);
    int len = (int)strlen(buf), c, y = g->h - L.lh;
    for (;;) {
        g_fill(g, 0, y, g->w - 1, g->h - 1, C_BAR);
        g_text(g, g_text(g, 4, y, q, C_KEY, L.tall), y, buf, C_BARTXT, L.tall);
        g_fill(g, 4 + 8 * (int)(strlen(q) + len), y + (L.tall ? 13 : 6), 4 + 8 * (int)(strlen(q) + len) + 7, y + (L.tall ? 14 : 7), C_BARTXT);
        vga_show(g);
        c = vga_key();
        if (c == K_ENTER) return len > 0;
        if (c == K_ESC) return 0;
        if (c == K_BKSP) { if (len) buf[--len] = 0; }
        else if (c >= 32 && c < 127 && len < max - 1) { buf[len++] = (char)c; buf[len] = 0; }
    }
}

static void help(gfx *g)
{
    static const char *lines[] = {                 /* 39 columns: it fits 320x240 too */
        "STARSTER 93 - Professional DOS engine", "",
        "F1 help           F6  contours",
        "F2 open a file    F7  statistics",
        "F3 Schmidt/Wulff  F8  save a .PCX",
        "F4 points         F9  320x240/640x480",
        "F5 great circles  F10 quit (or Esc)", "",
        "A file: dipdir dip (planes) or",
        "trend plunge (lines), a pair a line;",
        "or a CSV from wuffle.", "",
        "STARSTER F.DAT /L /WULFF /PCX OUT.PCX", "",
        "386SX or better. Math coprocessor",
        "NOT required: every number in here",
        "is an integer.", "",
        "         any key to go back", 0 };
    layout L = lay_of(g);
    int i, w = 39, h, x, y;
    for (h = 0; lines[h]; h++) ;
    x = (g->w - w * 8) / 2; y = (g->h - h * L.lh) / 2;
    g_fill(g, x - 8, y - 8, x + w * 8 + 8, y + h * L.lh + 8, C_BAR);
    g_rect(g, x - 6, y - 6, x + w * 8 + 6, y + h * L.lh + 6, C_BARTXT);
    for (i = 0; lines[i]; i++) g_text(g, x, y + i * L.lh, lines[i], i ? C_BARTXT : C_KEY, L.tall);
    vga_show(g);
    vga_key();
}

static int screen(gfx *g, int m)
{
    if (g->px) g_close(g);
    if (!g_open(g, m == VM_X ? 320 : 640, m == VM_X ? 240 : 480)) return 0;
    if (!vga_mode(m)) return 0;
    vga_palette(m == VM_X ? palx : pal12, 16);
    return 1;
}

int main(int argc, char **argv)
{
    gfx g;
    int i, want = -1, batch = 0, c, quit = 0;
    const char *file = 0, *pcx = 0;
    char buf[80];
    g.px = 0;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a[0] == '/' || (a[0] == '-' && a[1])) {
            a++;
            if (lower_eq(a, "x")) vmode = VM_X;
            else if (lower_eq(a, "12")) vmode = VM_12;
            else if (lower_eq(a, "p")) want = 0;
            else if (lower_eq(a, "l")) want = 1;
            else if (lower_eq(a, "wulff")) proj = ST_EQUAL_ANGLE;
            else if (lower_eq(a, "schmidt")) proj = ST_EQUAL_AREA;
            else if (lower_eq(a, "kamb") || lower_eq(a, "contour")) contour = 1;
            else if (lower_eq(a, "pct")) contour = 2;
            else if (lower_eq(a, "batch")) batch = 1;
            else if (lower_eq(a, "pcx") && i + 1 < argc) pcx = argv[++i];
            else if (lower_eq(a, "?") || lower_eq(a, "h")) {
                printf("%s\nSTARSTER [file] [/X | /12] [/P | /L] [/WULFF] [/KAMB | /PCT] [/PCX out.pcx] [/BATCH]\n", VERSION);
                return 0;
            } else { printf("STARSTER: unknown switch %s (STARSTER /? for help)\n", argv[i]); return 1; }
        } else file = a;
    }
    if (file && !load(file, want)) { printf("STARSTER: %s\n", msg); return 1; }
    if (pcx || batch) {                                 /* batch: the report, and the picture if asked */
        if (!g_open(&g, vmode == VM_X ? 320 : 640, vmode == VM_X ? 240 : 480)) { printf("STARSTER: no memory for the picture\n"); return 1; }
        report(stdout);
        msg[0] = 0;
        if (pcx) { render(&g, 0); if (!save_pcx(&g, pcx)) { printf("STARSTER: %s\n", msg); return 1; } printf("%s\n", msg); }
        g_close(&g);
        return 0;
    }
    if (!screen(&g, vmode)) { vga_mode(VM_TEXT); printf("STARSTER: no VGA, or no memory\n"); return 1; }
    if (!file) strcpy(msg, "F2 opens a file  -  F1 for help");
    while (!quit) {
        render(&g, 1);
        vga_show(&g);
        c = vga_key();
        msg[0] = 0;
        switch (c) {
        case K_F1: help(&g); break;
        case K_F2: strcpy(buf, fname); if (ask(&g, "Open: ", buf, sizeof buf)) load(buf, -1); break;
        case K_F3: proj = !proj; cdirty = 1; break;
        case K_F4: show_data = !show_data; break;
        case K_F5: show_gc = show_gc > 0 ? 0 : 1; if (kind) strcpy(msg, "great circles are for planes"); break;
        case K_F6: contour = (contour + 1) % 3; cdirty = 1; break;
        case K_F7: show_stats = !show_stats; break;
        case K_F8: strcpy(buf, "STARSTER.PCX"); if (ask(&g, "Save as: ", buf, sizeof buf)) save_pcx(&g, buf); break;
        case K_F9: vmode = vmode == VM_X ? VM_12 : VM_X; if (!screen(&g, vmode)) quit = 1; break;
        case K_F10: case K_ESC: case 'q': case 'Q': quit = 1; break;
        default: break;
        }
    }
    g_close(&g);
    vga_mode(VM_TEXT);
    printf("%s - thank you for using StarStereo.\n", VERSION);
    return 0;
}
