/*
 * VIEW.C -- the net and its panel; the screen around it (the menu bar, the
 * status line); the arrow-key cursor drawn over it.
 */
#include <string.h>
#include "app.h"
#include "ui.h"
#include "edit.h"
#include "select.h"
#include "kin.h"
#include "rose.h"
#include "result.h"

int vmode = VM_12, view_table = 0;
char msg[120] = "";

unsigned char pal12[256 * 3] = {
    255, 255, 255,   0, 0, 0,   190, 190, 190,   200, 0, 0,   0, 70, 200,   0, 130, 60,   150, 0, 150,   0, 0, 128,
    255, 255, 255,   255, 255, 0,   0, 160, 160,   0, 120, 200,   230, 130, 0,   200, 0, 0,   110, 110, 110,   0, 0, 160 };
unsigned char palx[256 * 3] = {
    0, 0, 40,   230, 230, 230,   30, 60, 110,   255, 210, 60,   90, 200, 255,   110, 220, 120,   255, 110, 255,   0, 0, 128,
    255, 255, 255,   255, 255, 0,   60, 120, 255,   60, 220, 220,   255, 170, 40,   255, 60, 60,   120, 130, 160,   255, 255, 255 };

layout lay_of(const gfx *g)
{
    layout L;
    L.w = g->w; L.h = g->h;
    if (g->w >= 640) { L.lh = 16; L.tall = 1; L.small = 0; L.cx = 238; L.cy = 248; L.r = 200; L.px = 470; }
    else { L.lh = 9; L.tall = 0; L.small = 1; L.cx = 114; L.cy = 122; L.r = 96; L.px = 224; }
    L.top = L.lh; L.bottom = g->h - L.lh;
    return L;
}

/* ---- the net, through the shared engine's canvas: a framebuffer's calls. The screen's sixteen colours are roles 0..15
   themselves (pal12, palx); the roles past them -- the layers', the kinematic analysis' -- borrow one of those ---- */
static const unsigned char DAC[NCOL] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                                         3, 4, 5, 6, 12, 10, 6, 7,      /* the layers' */
                                         1, 4, 5, 14, 13, 12 };         /* face black, friction blue, daylight green, lateral grey, critical red, secondary orange */
#define DC(col) DAC[(unsigned)(col) < NCOL ? (col) : 1]
static void cv_line(canvas *c, int x0, int y0, int x1, int y1, int col) { g_line((gfx *)c->ctx, x0, y0, x1, y1, DC(col)); }
static void cv_dline(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off) { g_dline((gfx *)c->ctx, x0, y0, x1, y1, DC(col), on, off); }
static void cv_circle(canvas *c, int x, int y, int r, int col) { g_circle((gfx *)c->ctx, x, y, r, DC(col)); }
static void cv_fill(canvas *c, int x0, int y0, int x1, int y1, int col) { g_fill((gfx *)c->ctx, x0, y0, x1, y1, DC(col)); }
static void cv_rect(canvas *c, int x0, int y0, int x1, int y1, int col) { g_rect((gfx *)c->ctx, x0, y0, x1, y1, DC(col)); }
static void cv_text(canvas *c, int x, int y, const char *s, int col, int tall) { g_text((gfx *)c->ctx, x, y, s, DC(col), tall); }
static void cv_clip(canvas *c, int cx, int cy, int r) { g_clip((gfx *)c->ctx, cx, cy, r); }
static int poly_col;
static void cv_span(void *ctx, int y, int xa, int xb) { g_fill((gfx *)ctx, xa, y, xb, y, poly_col); }
static void cv_poly(canvas *c, const int *xy, int k, int col) { poly_col = DC(col); net_spans(xy, k, 1, cv_span, c->ctx); }
static void canvas_of(canvas *c, gfx *g, const layout *L)
{
    c->ctx = g; c->cx = L->cx; c->cy = L->cy; c->r = L->r; c->ry = 0; c->u = 1; c->mini = L->small; c->tall = L->tall;
    c->north_dy = L->tall ? 24 : 15;
    c->lh = L->lh; c->cw = 8;
    c->line = cv_line; c->dline = cv_dline; c->circle = cv_circle; c->fill = cv_fill; c->rect = cv_rect; c->text = cv_text; c->clip = cv_clip; c->twidth = 0; c->lineq = 0;
    c->poly = cv_poly;
}
static void dot_at(const layout *L, const dvec *d, int *sx, int *sy)
{
    s32 x, y;
    st_project(d, proj, &x, &y);
    *sx = L->cx + (int)mulsh(x, L->r, 30);
    *sy = L->cy - (int)mulsh(y, L->r, 30);
}
static void counting(void *g, int done, int of) { ui_progress((gfx *)g, "Counting", done, of); }
static void count(gfx *g, int live)
{
    if (!cdirty) return;
    data_count(contour, proj, live ? counting : 0, g);
}

static const char *shape_name(void) { return E.shape == ST_GIRDLE ? "girdle" : E.shape == ST_CLUSTER ? "cluster" : "uniform"; }

/* the panel to the right of the net (and of the table) */
static void panel(gfx *g, const layout *L)
{
    char s[96], t1[16], t2[16];
    int k, ty = L->top + (L->small ? 4 : 8);
    static const char *nm[3] = { "S1", "S2", "S3" };
    const char *base;
    if (L->small) {
        sprintf(s, "%ldP %ldL", nplanes, nlines); g_text(g, L->px, ty, s, C_INK, 0); ty += L->lh;
        g_text(g, L->px, ty, proj ? "Wulff" : "Schmidt", C_DIM, 0); ty += L->lh;
    } else {
        base = strrchr(fname, '\\'); base = base ? base + 1 : fname;
        g_text(g, L->px, ty, fname[0] ? base : "(untitled)", C_INK, 1);
        if (changed) g_text(g, L->px + 8 * (int)strlen(fname[0] ? base : "(untitled)"), ty, "*", C_POLE, 1);
        ty += L->lh;
        sprintf(s, "%ld plane%s, %ld line%s", nplanes, nplanes == 1 ? "" : "s", nlines, nlines == 1 ? "" : "s");
        g_text(g, L->px, ty, s, C_INK, 1); ty += L->lh;
        g_text(g, L->px, ty, proj ? "equal-angle (Wulff)" : "equal-area (Schmidt)", C_DIM, 1); ty += L->lh;
        g_text(g, L->px, ty, "lower hemisphere", C_DIM, 1); ty += L->lh + 8;
    }
    if (n > 1 && show_stats) {
        analyse();
        if (!L->small) { g_text(g, L->px, ty, akind ? "of the lines:" : "of the poles:", C_DIM, 1); ty += L->lh; }
        for (k = 0; k < 3; k++) {
            fdec(t1, E.val[k], 30, L->small ? 2 : 4);
            fatt(t2, &E.vec[k], 0);
            sprintf(s, L->small ? "%s %s" : "%s %s  %s", nm[k], t1, t2);
            g_text(g, L->px, ty, s, C_INK, L->tall); ty += L->lh;
            if (L->small) { g_text(g, L->px + 8, ty, t2, C_DIM, 0); ty += L->lh; }
        }
        if (Kinf) strcpy(t1, "inf"); else fdec(t1, K, 16, 2);
        sprintf(s, L->small ? "K %s" : "K %s %s", t1, shape_name());
        g_text(g, L->px, ty, s, C_INK, L->tall); ty += L->lh;
        if (L->small) { g_text(g, L->px + 8, ty, shape_name(), C_DIM, 0); ty += L->lh; }
        else {
            if (E.shape == ST_GIRDLE) { fatt(t1, &E.vec[2], 0); sprintf(s, "beta axis %s", t1); g_text(g, L->px, ty, s, C_AXIS, 1); ty += L->lh; }
            fatt(t1, &mean, akind == 0); fdec(t2, rbar, 30, 3);
            sprintf(s, "mean %s R %s", t1, t2); g_text(g, L->px, ty, s, C_INK, 1); ty += L->lh;
        }
    }
    if (contour && !view_table) {
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        ty += L->small ? 2 : 8;
        g_text(g, L->px, ty, contour == 1 ? (L->small ? "Kamb sigma" : "Kamb, 3 sigma cone") : contour == 3 ? "Right dihedra"
               : contour == 4 ? (L->small ? "Mod. Kamb" : "Modified Kamb") : contour == 5 ? (L->small ? "Kernel" : "Kernel density")
               : contour == 6 ? "Kalsbeek" : "1% counting", C_INK, L->tall); ty += L->lh;
        for (k = 0; k < 4; k++) {
            char lv[16];
            g_fill(g, L->px, ty + (L->tall ? 6 : 2), L->px + 14, ty + (L->tall ? 9 : 4), lc[k]);
            fval(lv, net_level(contour, k));                 /* (the levels in the method's own units, as the net's key: typed ones too) */
            if (contour == 3) sprintf(s, L->small ? "%d %%" : "%d %% compr.", 25 * k + 25);
            else sprintf(s, contour == 2 || contour == 6 ? "%s %%" : contour == 5 ? (L->small ? "%s x" : "%s x unif.") : "%s sigma", lv);
            g_text(g, L->px + 20, ty, s, C_INK, L->tall); ty += L->lh;
        }
    }
    if (res_chart() >= 0 && !show_mohr && !view_table) {   /* the chart in the net's place: its numbers */
        const rose_result *R = (const rose_result *)results[res_chart()].pay;
        char a[16], b[16];
        ty += L->small ? 2 : 8;
        fdec(a, R->s.width, 16, 0);
        if (results[res_chart()].kind == RK_ROSE) {
            g_text(g, L->px, ty, R->s.what == RS_STRIKE ? "Rose: strike" : R->s.what == RS_DIPDIR ? "Rose: dip dir." : "Rose: trend", C_INK, L->tall); ty += L->lh;
            if (!L->small) { sprintf(s, "%s deg, %s", a, R->s.bidir ? "both ways" : "one way"); g_text(g, L->px, ty, s, C_DIM, 1); ty += L->lh; }
            fdec(a, R->mean, 16, 1); fdec(b, R->rbar, 30, 2);
            sprintf(s, L->small ? "m %s R %s" : "mean %s R %s", a, b); g_text(g, L->px, ty, s, DC(C_AXIS), L->tall); ty += L->lh;
            if (R->p < 66) strcpy(b, "<.001"); else fdec(b, R->p, 16, 3);
            sprintf(s, "Rayleigh p %s", b); g_text(g, L->px, ty, s, C_INK, L->tall); ty += L->lh;
        } else {
            g_text(g, L->px, ty, R->s.what == HS_DIP ? "Histogram: dip" : R->s.what == HS_PLUNGE ? "Hist.: plunge" : "Histogram: rake", C_INK, L->tall); ty += L->lh;
            fdec(b, R->hmean, 16, 1);
            sprintf(s, "%s deg, mean %s", a, b); g_text(g, L->px, ty, s, C_DIM, L->tall); ty += L->lh;
        }
    }
    if (res_shown(RK_KIN, 0) >= 0 && !show_mohr && !view_table) {   /* the slope drawn: its mode and its count */
        const kin_result *K = (const kin_result *)results[res_shown(RK_KIN, 0)].pay;
        int kin_show = results[res_shown(RK_KIN, 0)].mode;
        long num = kin_show == KM_PLANAR ? K->planar : kin_show == KM_TOPPLE ? K->topple : K->wedge1;
        long of = kin_show == KM_WEDGE ? K->pairs : K->planes;
        char p1[16];
        ty += L->small ? 2 : 8;
        g_text(g, L->px, ty, kin_show == KM_PLANAR ? "Planar sliding" : kin_show == KM_WEDGE ? "Wedge sliding" : (L->small ? "Toppling" : "Flexural toppling"), C_INK, L->tall); ty += L->lh;
        if (!L->small) { sprintf(s, kin_show == KM_WEDGE ? "of %ld lines" : "of %ld planes", of); g_text(g, L->px, ty, s, C_DIM, 1); ty += L->lh; }
        fdec(p1, of ? divsh((s32)num * 100L, (s32)of, 16) : 0, 16, 1);
        g_line(g, L->px, ty + (L->tall ? 12 : 6), L->px + 8, ty + 2, DC(C_KCRIT)); g_line(g, L->px + 5, ty + (L->tall ? 12 : 6), L->px + 13, ty + 2, DC(C_KCRIT));
        sprintf(s, "%ld  %s%%", num, p1);
        g_text(g, L->px + 20, ty, s, C_INK, L->tall); ty += L->lh;
        if (kin_show == KM_WEDGE && !L->small) {
            fdec(p1, of ? divsh((s32)K->wedge2 * 100L, (s32)of, 16) : 0, 16, 1);
            g_line(g, L->px, ty + 2, L->px + 8, ty + 12, DC(C_KSEC)); g_line(g, L->px + 5, ty + 2, L->px + 13, ty + 12, DC(C_KSEC));
            sprintf(s, "%ld second. %s%%", K->wedge2, p1);
            g_text(g, L->px + 20, ty, s, C_INK, L->tall); ty += L->lh;
        }
    }
}

void render_plot(gfx *g, int live)
{
    layout L = lay_of(g);
    char s[100];
    const char *base;
    analyse();
    if (n && contour && cdirty) count(g, live);          /* the progress bar over the last picture, then a new one */
    g_clear(g, C_BG);
    g_fill(g, 0, 0, g->w - 1, L.top - 1, C_BAR);
    base = strrchr(fname, '\\'); base = base ? base + 1 : fname;
    sprintf(s, L.small ? "%s" : "%s  -  %s", PRODUCT, base[0] ? base : "untitled");
    g_text(g, 4, 0, s, C_BARTXT, L.tall);
    {   canvas c;
        canvas_of(&c, g, &L);
        net_draw(&c);
    }
    panel(g, &L);
}

void render_base(gfx *g, int live)
{
    layout L = lay_of(g);
    if (view_table) {
        g_clear(g, C_BG);
        table_draw(g, &L);
        panel(g, &L);
    } else {
        render_plot(g, live);
    }
    ui_menubar(g, -1);
    if (g->w >= 640)
        ui_status(g, view_table ? "Enter Edit  Ins Add  Del Delete  Tab Net  F2 Open  F10 Menu"
                                : "F1 Help  F2 Open  F10 Menu  Tab Table  Arrows Cursor  Alt-X Exit");
    else                                                 /* (the 320x240 preview: 40 columns) */
        ui_status(g, view_table ? "Enter Edit  Ins Add  Del Del  Tab Net" : "F1 Help  F2 Open  F10 Menu  Tab Table");
}

/* ---- the cursor: projected (the arrows move a point over the net) or attitude (they turn the
   dip direction or trend, and tilt the dip or plunge, a degree at a time) ---- */
int cur_on = 0, cur_mode = 0;
static s32 cx_ = 0, cy_ = 0;                             /* projected: net coordinates, Q2.30 */
static s32 ca1 = 0, ca2 = 45L << 16;                     /* attitude: Q16.16 degrees */

static void cursor_dir(dvec *d)                          /* the direction under the cursor (a pole, or a line) */
{
    if (cur_mode == 0) { if (!st_inverse(cx_, cy_, proj, d)) { d->e = 0; d->n = 0; d->u = -FRAC_ONE; } st_lower(d); }
    else if (akind) st_line(ca1, ca2, d); else st_pole(ca1, ca2, d);
}
void cursor_key(int c, int fast)
{
    dvec d;
    s32 s;
    if (!cur_on) {
        cur_on = 1;                                      /* the first arrow shows it, where it was */
        return;
    }
    if (c == ' ') {                                      /* switch modes, the direction kept */
        cursor_dir(&d);
        if (cur_mode == 0) { if (akind) st_to_line(&d, &ca1, &ca2); else st_to_plane(&d, &ca1, &ca2); cur_mode = 1; }
        else { st_project(&d, proj, &cx_, &cy_); cur_mode = 0; }
        return;
    }
    if (cur_mode == 0) {
        s = (FRAC_ONE / 200) * (fast ? 10 : 1);         /* a pixel of the 640x480 net, or ten */
        if (c == K_LEFT) cx_ -= s; else if (c == K_RIGHT) cx_ += s; else if (c == K_UP) cy_ += s; else if (c == K_DOWN) cy_ -= s;
        if (cx_ > FRAC_ONE) cx_ = FRAC_ONE; if (cx_ < -FRAC_ONE) cx_ = -FRAC_ONE;
        if (cy_ > FRAC_ONE) cy_ = FRAC_ONE; if (cy_ < -FRAC_ONE) cy_ = -FRAC_ONE;
        if (mulsh(cx_, cx_, 31) + mulsh(cy_, cy_, 31) > FRAC_ONE / 2) {   /* off the net: back onto its rim */
            st_inverse(cx_, cy_, proj, &d); d.u = 0; st_unit(&d); st_project(&d, proj, &cx_, &cy_);
        }
    } else {
        s = (fast ? 10L : 1L) << 16;
        if (c == K_LEFT) ca1 -= s; else if (c == K_RIGHT) ca1 += s; else if (c == K_UP) ca2 += s; else if (c == K_DOWN) ca2 -= s;
        ca1 = deg_norm(ca1);
        if (ca2 > (90L << 16)) ca2 = 90L << 16; if (ca2 < 0) ca2 = 0;
    }
}
void cursor_status(char *s)
{
    dvec d;
    char t1[12], t2[12];
    cursor_dir(&d);
    fatt(t1, &d, 1); fatt(t2, &d, 0);
    if (akind == 0) sprintf(s, "%s: plane %s (pole %s)  Space %s  Enter Add  C Cone  Esc Hide", cur_mode ? "ATTITUDE" : "CURSOR", t1, t2, cur_mode ? "projected" : "attitude");
    else sprintf(s, "%s: line %s (normal plane %s)  Space %s  Enter Add  C Cone  Esc Hide", cur_mode ? "ATTITUDE" : "CURSOR", t2, t1, cur_mode ? "projected" : "attitude");
}
/* the rows within `deg` degrees of the cursor's direction, added to the selection */
void cursor_cone(int deg)
{
    dvec d;
    long k;
    cursor_dir(&d);
    k = sel_cone(&d, (s32)deg << 16, SEL_ADD);
    sprintf(msg, "a cone of %d degrees round the cursor: %ld of %ld selected", deg, k, nrows);
}
void cursor_add(void)
{
    dvec d;
    s32 a1, a2;
    long r;
    char t[12];
    cursor_dir(&d);
    if (akind) st_to_line(&d, &a1, &a2); else st_to_plane(&d, &a1, &a2);
    a1 = ((a1 + 3277) / 6554) * 6554;                    /* to a tenth of a degree, as a compass is read */
    a2 = ((a2 + 3277) / 6554) * 6554;
    ed_begin("add at the cursor");                       /* (one step: Ctrl+Z takes it back) */
    r = ed_insert(nrows - 1, akind);
    if (r < 0) { ed_end(); strcpy(msg, "out of memory"); return; }
    ed_attitude(r, akind, a1, a2);
    ed_label(r, "cursor");
    ed_end();
    fatt(t, &rows[r].d, akind == 0);
    sprintf(msg, "row %ld: %s %s, from the cursor", r + 1, akind ? "line" : "plane", t);
}
/* the cursor as line segments: the plane's great circle (dashed), the crosshair, a ring at its centre. One
   list, drawn two ways: into a framebuffer (Mode X), or XORed straight onto a 12h screen (and XORed off again) */
typedef struct { short x0, y0, x1, y1; char dash; } seg;
static int cursor_segs(const layout *L, seg *sg, int max)
{
    dvec d, pts[MAXGC], w;
    int x, y, i, k = 0, x0 = 0, y0 = 0, x1, y1, have = 0;
    cursor_dir(&d);
    if (akind == 0) {                                    /* the plane it is */
        st_gcircle(&d, pts, MAXGC);
        for (i = 0; i < MAXGC && k < max - 8; i++) {
            if (pts[i].u > (1L << 22)) { have = 0; continue; }
            w = pts[i]; if (w.u > 0) w.u = 0;
            dot_at(L, &w, &x1, &y1);
            if (have) { sg[k].x0 = (short)x0; sg[k].y0 = (short)y0; sg[k].x1 = (short)x1; sg[k].y1 = (short)y1; sg[k].dash = 1; k++; }
            x0 = x1; y0 = y1; have = 1;
        }
    }
    dot_at(L, &d, &x, &y);
    {
        static const short c[8][4] = { { -9, 0, -3, 0 }, { 3, 0, 9, 0 }, { 0, -9, 0, -3 }, { 0, 3, 0, 9 },
                                       { -1, -1, 1, -1 }, { -1, 1, 1, 1 }, { -1, 0, -1, 0 }, { 1, 0, 1, 0 } };
        for (i = 0; i < 8; i++) { sg[k].x0 = (short)(x + c[i][0]); sg[k].y0 = (short)(y + c[i][1]); sg[k].x1 = (short)(x + c[i][2]); sg[k].y1 = (short)(y + c[i][3]); sg[k].dash = 0; k++; }
    }
    return k;
}

void draw_cursor(gfx *g)                                 /* into a framebuffer */
{
    layout L = lay_of(g);
    seg sg[MAXGC + 8];
    int i, k;
    if (!cur_on || view_table) return;
    k = cursor_segs(&L, sg, MAXGC + 8);
    for (i = 0; i < k; i++) {
        if (sg[i].dash) g_dline(g, sg[i].x0, sg[i].y0, sg[i].x1, sg[i].y1, C_HI, 3, 3);
        else g_line(g, sg[i].x0, sg[i].y0, sg[i].x1, sg[i].y1, C_HI);
    }
}

/* the 12h cursor, on the screen itself: cursor_xor(1) draws it where it is now, cursor_xor(0) takes off what
   was drawn (the same lines XORed again) */
static seg xs[MAXGC + 8];
static int nxs = 0;
void cursor_xor(int on)
{
    gfx dims;
    layout L;
    int i;
    if (!vga_direct()) return;
    if (on) {
        if (nxs || !cur_on || view_table) return;
        dims.w = 640; dims.h = 480;
        L = lay_of(&dims);
        nxs = cursor_segs(&L, xs, MAXGC + 8);
    }
    for (i = 0; i < nxs; i++) vga_xor_line(xs[i].x0, xs[i].y0, xs[i].x1, xs[i].y1, C_HI, xs[i].dash ? 3 : 1, xs[i].dash ? 3 : 0);
    vga_xor_end();
    if (!on) nxs = 0;
}
int cursor_xored(void) { return nxs > 0; }
