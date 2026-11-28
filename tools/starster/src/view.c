/*
 * VIEW.C -- the net and its panel; the screen around it (the menu bar, the
 * status line); the arrow-key cursor drawn over it.
 */
#include <string.h>
#include "app.h"
#include "ui.h"

int vmode = VM_12, proj = ST_EQUAL_AREA, show_data = 1, show_gc = -1, contour = 0, show_stats = 1, view_table = 0;
char msg[120] = "";

st_eigen E;
s32  K, rbar;
int  Kinf;
dvec mean;
long counts[G * G];
int  dirty = 1, cdirty = 1;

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

void analyse(void)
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

/* ---- the net ---- */
static void at(const layout *L, s32 x, s32 y, int *sx, int *sy)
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
    for (k = 1; k <= 9; k++) {
        for (s = 0; s < (k < 9 ? 2 : 1); s++) {
            st_pole((s ? 270L : 90L) << 16, (long)(k * 10) << 16, &pole);
            st_gcircle(&pole, pts, MAXGC);
            path(g, L, pts, MAXGC, C_GRID, 0);
        }
    }
    for (k = 1; k <= 9; k++) {
        for (s = 0; s < (k < 9 ? 2 : 1); s++) {
            ax.e = 0; ax.n = s ? -FRAC_ONE : FRAC_ONE; ax.u = 0;
            st_scircle(&ax, (long)(k * 10) << 16, pts, 73);
            path(g, L, pts, 73, C_GRID, 0);
        }
    }
    g_circle(g, L->cx, L->cy, L->r, C_INK);
    g_line(g, L->cx, L->cy - L->r, L->cx, L->cy - L->r - 6, C_INK);
    g_text(g, L->cx - 3, L->cy - L->r - (L->tall ? 24 : 15), "N", C_INK, L->tall);
}

/* marching squares over the counts: a level's crossings, interpolated in counts */
static void level(gfx *g, const layout *L, s32 thr, int c)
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
        for (k = 0; k < 4; k++) {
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

static void count(gfx *g, int live)
{
    s32 cosc;
    int j;
    if (!cdirty) return;
    cosc = contour == 1 ? st_kamb_cos(n) : st_percent_cos(1L << 16);
    for (j = 0; j < G; j++) {
        st_counts_row(dv, n, proj, G, cosc, j, counts + (long)j * G);
        if (live && (j & 3) == 3) ui_progress(g, "Counting", j + 1, G);
    }
    cdirty = 0;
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
        g_text(g, L->px, ty, contour == 1 ? (L->small ? "Kamb sigma" : "Kamb, 3 sigma cone") : "1% counting", C_INK, L->tall); ty += L->lh;
        for (k = 0; k < 4; k++) {
            g_fill(g, L->px, ty + (L->tall ? 6 : 2), L->px + 14, ty + (L->tall ? 9 : 4), lc[k]);
            if (contour == 1) sprintf(s, "%d sigma", 2 * k + 2); else sprintf(s, "%d %%", 1 << k);
            g_text(g, L->px + 20, ty, s, C_INK, L->tall); ty += L->lh;
        }
    }
}

static void net(gfx *g, const layout *L, int live)
{
    int i, x, y, k;
    dvec pts[MAXGC];
    static const char *nm[3] = { "1", "2", "3" };
    if (n && contour && cdirty) count(g, live);
    graticule(g, L);
    if (n && contour) {
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        g_clip(g, L->cx, L->cy, L->r);                  /* the rim's nodes reach a little past it */
        for (k = 0; k < 4; k++) {
            s32 thr;
            if (contour == 1) thr = (s32)((2 * k + 2 + 3) * (long)divsh((s32)(3 * n), (s32)(n + 9), 16));   /* (L+3) sd */
            else thr = divsh((s32)((1L << k) * n), 100, 16);                                                   /* 1 2 4 8 % */
            level(g, L, thr, lc[k]);
        }
        g_clip(g, 0, 0, 0);
    }
    if (show_gc > 0)
        for (i = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i])) { st_gcircle(&rows[i].d, pts, MAXGC); path(g, L, pts, MAXGC, C_GC, 0); }
    if (show_data)
        for (i = 0; i < nrows; i++) {
            if (!data_valid(&rows[i])) continue;
            dot_at(L, &rows[i].d, &x, &y);
            if (rows[i].kind == 0) g_fill(g, x - (L->small ? 0 : 1), y - (L->small ? 0 : 1), x + 1, y + 1, C_POLE);
            else g_circle(g, x, y, L->small ? 1 : 2, C_LINE);
        }
    if (n > 1 && show_stats) {
        analyse();
        if (E.shape != ST_UNIFORM) {
            if (E.shape == ST_GIRDLE) { st_gcircle(&E.vec[2], pts, MAXGC); path(g, L, pts, MAXGC, C_AXIS, 1); }
            for (k = 0; k < 3; k++) {
                dot_at(L, &E.vec[k], &x, &y);
                g_rect(g, x - 3, y - 3, x + 3, y + 3, C_AXIS);
                g_text(g, x + 5, y - 9, nm[k], C_AXIS, 0);
            }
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
    net(g, &L, live);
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
    ui_status(g, view_table ? "Enter Edit  Ins Add  Del Delete  Tab Net  F2 Open  F10 Menu"
                            : "F1 Help  F2 Open  F10 Menu  Tab Table  Arrows Cursor  Alt-X Exit");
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
    if (akind == 0) sprintf(s, "%s: plane %s (pole %s)   Space %s  Enter Add  Esc Hide", cur_mode ? "ATTITUDE" : "CURSOR", t1, t2, cur_mode ? "projected" : "attitude");
    else sprintf(s, "%s: line %s (normal plane %s)   Space %s  Enter Add  Esc Hide", cur_mode ? "ATTITUDE" : "CURSOR", t2, t1, cur_mode ? "projected" : "attitude");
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
    r = data_insert(nrows - 1, akind);
    if (r < 0) { strcpy(msg, "out of memory"); return; }
    data_set(r, a1, a2);
    strcpy(rows[r].label, "cursor");
    data_refresh();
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
