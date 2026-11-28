/*
 * MAIN.C -- StarStereo 93 for Windows (STAR93.EXE): one 32-bit program for
 * Windows 3.1 with Win32s and every Windows after it.
 *
 * The frame is an MDI window of the day: a menu bar, our own toolbar and
 * status bar (drawn here: 3.1 has no common controls to lend us), and inside
 * it the net's window. The net is drawn by the engine both editions share
 * (core/net.c) through a GDI canvas -- the same calls that draw the DOS
 * edition's VGA screen draw this window, the printer's page and the metafile
 * put on the clipboard.
 *
 * The Win32s rules this file keeps (and the build checks its imports for):
 * no threads, no comctl32, ANSI calls only, no enhanced metafiles, GDI
 * coordinates within 16 bits.
 */
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <string.h>
#include "net.h"
#include "resource.h"

#define PRODUCT  "StarStereo 93"
#define EDITION  "StarStereo 93 for Windows 1.0"
#define BAR_H    28
#define STATUS_H 22

static HINSTANCE hinst;
static HWND frame, mdi, bar, sbar, netwin;
static HMENU menu;
static char status_text[200], hover_text[120];
static int show_bar = 1, show_status = 1;
static char msg[160];

/* the paper palette (the DOS edition's 12h one), by role */
static const COLORREF PAL[16] = {
    RGB(255, 255, 255), RGB(0, 0, 0), RGB(190, 190, 190), RGB(200, 0, 0), RGB(0, 70, 200), RGB(0, 130, 60),
    RGB(150, 0, 150), RGB(0, 0, 128), RGB(255, 255, 255), RGB(255, 255, 0), RGB(0, 160, 160), RGB(0, 120, 200),
    RGB(230, 130, 0), RGB(200, 0, 0), RGB(110, 110, 110), RGB(0, 0, 160) };

/* ---------------------------------------------------------------- the GDI canvas */
typedef struct {
    HDC dc;
    HPEN pen[16];
    HBRUSH brush[16];
    HFONT font;
    int clipping;                /* 0 in a metafile: a region there is in the wrong units */
    int th;                      /* the text's height */
} gdi;

static void g_line(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    gdi *g = (gdi *)c->ctx;
    SelectObject(g->dc, g->pen[col]);
    MoveToEx(g->dc, x0, y0, NULL);
    LineTo(g->dc, x1, y1);
    LineTo(g->dc, x1 + 1, y1);   /* LineTo leaves the last point out: the DOS lines include it */
}
static void g_dline(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off)
{
    long dx = x1 - x0, dy = y1 - y0, len = (long)isqrt32((u32)(dx * dx + dy * dy)), t, t1;
    if (len == 0) { g_line(c, x0, y0, x1, y1, col); return; }
    for (t = 0; t < len; t += on + off) {
        t1 = t + on; if (t1 > len) t1 = len;
        g_line(c, (int)(x0 + dx * t / len), (int)(y0 + dy * t / len), (int)(x0 + dx * t1 / len), (int)(y0 + dy * t1 / len), col);
    }
}
static void g_circle(canvas *c, int x, int y, int r, int col)
{
    gdi *g = (gdi *)c->ctx;
    SelectObject(g->dc, g->pen[col]);
    SelectObject(g->dc, GetStockObject(NULL_BRUSH));
    Ellipse(g->dc, x - r, y - r, x + r + 1, y + r + 1);
}
static void g_fill(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    gdi *g = (gdi *)c->ctx;
    RECT rc;
    rc.left = x0; rc.top = y0; rc.right = x1 + 1; rc.bottom = y1 + 1;
    FillRect(g->dc, &rc, g->brush[col]);
}
static void g_rect(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    gdi *g = (gdi *)c->ctx;
    SelectObject(g->dc, g->pen[col]);
    SelectObject(g->dc, GetStockObject(NULL_BRUSH));
    Rectangle(g->dc, x0, y0, x1 + 1, y1 + 1);
}
static void g_text(canvas *c, int x, int y, const char *s, int col, int tall)
{
    gdi *g = (gdi *)c->ctx;
    (void)tall;
    SelectObject(g->dc, g->font);
    SetTextColor(g->dc, PAL[col]);
    SetBkMode(g->dc, TRANSPARENT);
    TextOut(g->dc, x, y, s, (int)strlen(s));
}
static void g_clip(canvas *c, int cx, int cy, int r)
{
    gdi *g = (gdi *)c->ctx;
    HRGN rg;
    if (!g->clipping) return;
    if (r <= 0) { SelectClipRgn(g->dc, NULL); return; }
    rg = CreateEllipticRgn(cx - r, cy - r, cx + r + 1, cy + r + 1);
    SelectClipRgn(g->dc, rg);
    DeleteObject(rg);
}

static void gdi_open(gdi *g, HDC dc, int u, int clipping)
{
    int k;
    g->dc = dc; g->clipping = clipping;
    for (k = 0; k < 16; k++) { g->pen[k] = CreatePen(PS_SOLID, u > 1 ? u : 0, PAL[k]); g->brush[k] = CreateSolidBrush(PAL[k]); }
    g->th = 14 * u;
    g->font = CreateFont(-g->th, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         DEFAULT_QUALITY, VARIABLE_PITCH | FF_SWISS, "Arial");
}
static void gdi_close(gdi *g)
{
    int k;
    SelectObject(g->dc, GetStockObject(BLACK_PEN));
    SelectObject(g->dc, GetStockObject(WHITE_BRUSH));
    SelectObject(g->dc, GetStockObject(SYSTEM_FONT));
    for (k = 0; k < 16; k++) { DeleteObject(g->pen[k]); DeleteObject(g->brush[k]); }
    DeleteObject(g->font);
}

/* ---------------------------------------------------------------- the picture: the net and its panel */
static canvas last;              /* where the net was last drawn on screen (for the mouse) */

static const char *base_name(void)
{
    const char *b = strrchr(fname, '\\'), *c = strrchr(fname, '/');
    if (c > b) b = c;
    return fname[0] ? (b ? b + 1 : fname) : "(untitled)";
}
static const char *shape_name(void) { return E.shape == ST_GIRDLE ? "girdle" : E.shape == ST_CLUSTER ? "cluster" : "uniform"; }

/* the panel beside the net: what is plotted, the statistics, the contour key (as the DOS edition's) */
static void panel(canvas *c, int x, int y, int u)
{
    gdi *g = (gdi *)c->ctx;
    int lh = g->th + 4 * u, k;
    char s[120], t1[16], t2[16];
    static const char *nm[3] = { "S1", "S2", "S3" };
    g_text(c, x, y, base_name(), C_INK, 0);
    if (changed) g_text(c, x + 8 * u * (int)strlen(base_name()), y, "*", C_POLE, 0);
    y += lh;
    sprintf(s, "%ld plane%s, %ld line%s", nplanes, nplanes == 1 ? "" : "s", nlines, nlines == 1 ? "" : "s");
    g_text(c, x, y, s, C_INK, 0); y += lh;
    g_text(c, x, y, proj ? "equal-angle (Wulff)" : "equal-area (Schmidt)", C_DIM, 0); y += lh;
    g_text(c, x, y, "lower hemisphere", C_DIM, 0); y += lh + 8 * u;
    if (n > 1 && show_stats) {
        analyse();
        g_text(c, x, y, akind ? "of the lines:" : "of the poles:", C_DIM, 0); y += lh;
        for (k = 0; k < 3; k++) {
            fdec(t1, E.val[k], 30, 4); fatt(t2, &E.vec[k], 0);
            sprintf(s, "%s  %s   %s", nm[k], t1, t2);
            g_text(c, x, y, s, C_INK, 0); y += lh;
        }
        if (Kinf) strcpy(t1, "inf"); else fdec(t1, K, 16, 2);
        sprintf(s, "K  %s   %s", t1, shape_name()); g_text(c, x, y, s, C_INK, 0); y += lh;
        if (E.shape == ST_GIRDLE) { fatt(t1, &E.vec[2], 0); sprintf(s, "beta axis %s", t1); g_text(c, x, y, s, C_AXIS, 0); y += lh; }
        fatt(t1, &mean, akind == 0); fdec(t2, rbar, 30, 3);
        sprintf(s, "mean %s   R %s", t1, t2); g_text(c, x, y, s, C_INK, 0); y += lh;
    }
    if (contour && n) {
        static const int lc[4] = { C_C1, C_C2, C_C3, C_C4 };
        y += 8 * u;
        g_text(c, x, y, contour == 1 ? "Kamb, 3 sigma cone" : "1% counting", C_INK, 0); y += lh;
        for (k = 0; k < 4; k++) {
            g_fill(c, x, y + lh / 2 - 2 * u, x + 16 * u, y + lh / 2 + u, lc[k]);
            if (contour == 1) sprintf(s, "%d sigma", 2 * k + 2); else sprintf(s, "%d %%", 1 << k);
            g_text(c, x + 22 * u, y, s, C_INK, 0); y += lh;
        }
    }
    if (!nrows) { y += 8 * u; g_text(c, x, y, "File > Open (F2)", C_DIM, 0); }
}

/* the net and its panel in a rectangle, at u device units a "pixel" */
static void picture(HDC dc, const RECT *rc, int u, int clipping, canvas *out)
{
    gdi g;
    canvas c;
    int w = rc->right - rc->left, h = rc->bottom - rc->top, pw = 230 * u, nw, r;
    gdi_open(&g, dc, u, clipping);
    c.ctx = &g;
    {   RECT all = *rc; FillRect(dc, &all, g.brush[C_BG]); }
    if (w < 2 * pw) pw = w / 3;
    nw = w - pw;
    r = (nw < h ? nw : h) / 2 - 30 * u;
    if (r < 20) r = 20;
    c.cx = rc->left + nw / 2; c.cy = rc->top + h / 2 + 6 * u; c.r = r; c.u = u; c.mini = 0; c.tall = 0;
    c.north_dy = g.th + 10 * u;
    c.line = g_line; c.dline = g_dline; c.circle = g_circle; c.fill = g_fill; c.rect = g_rect; c.text = g_text; c.clip = g_clip;
    net_draw(&c);
    panel(&c, rc->left + nw + 6 * u, rc->top + 16 * u, u);
    if (out) *out = c;
    gdi_close(&g);
}

/* ---------------------------------------------------------------- the net's window */
static void net_title(void)
{
    char t[120];
    if (!netwin) return;
    sprintf(t, "Net - %s", base_name());
    SetWindowText(netwin, t);
}
static void refresh(void)
{
    if (netwin) InvalidateRect(netwin, NULL, FALSE);
    if (bar) InvalidateRect(bar, NULL, FALSE);
    net_title();
}
static void set_status(const char *s) { strncpy(status_text, s, sizeof status_text - 1); if (sbar) InvalidateRect(sbar, NULL, FALSE); }

static LRESULT CALLBACK NetProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps), mem;
        HBITMAP bm, old;
        RECT rc;
        GetClientRect(w, &rc);
        mem = CreateCompatibleDC(dc);                 /* drawn off screen, then copied: no flicker */
        bm = CreateCompatibleBitmap(dc, rc.right > 0 ? rc.right : 1, rc.bottom > 0 ? rc.bottom : 1);
        old = (HBITMAP)SelectObject(mem, bm);
        picture(mem, &rc, 1, 1, &last);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteObject(bm); DeleteDC(mem);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: InvalidateRect(w, NULL, FALSE); break;
    case WM_MOUSEMOVE: {
        dvec d;
        char t1[16], t2[16];
        if (net_dir(&last, (short)LOWORD(lp), (short)HIWORD(lp), &d)) {
            fatt(t1, &d, 1); fatt(t2, &d, 0);
            sprintf(hover_text, "plane %s   pole %s   (as a line: %s)", t1, t2, t2);
        } else hover_text[0] = 0;
        if (sbar) InvalidateRect(sbar, NULL, FALSE);
        return 0;
    }
    case WM_DESTROY: netwin = 0; break;
    }
    return DefMDIChildProc(w, m, wp, lp);
}
static void open_net(void)
{
    MDICREATESTRUCT mc;
    if (netwin) { SendMessage(mdi, WM_MDIACTIVATE, (WPARAM)netwin, 0); return; }
    memset(&mc, 0, sizeof mc);
    mc.szClass = "StarStereoNet"; mc.szTitle = "Net"; mc.hOwner = hinst;
    mc.x = mc.y = mc.cx = mc.cy = CW_USEDEFAULT;
    mc.style = WS_MAXIMIZE;
    netwin = (HWND)SendMessage(mdi, WM_MDICREATE, 0, (LPARAM)&mc);
    net_title();
}

/* ---------------------------------------------------------------- our toolbar and status bar (3.1 lends none) */
typedef struct { int id; const char *tip; int glyph; } button;
enum { GL_OPEN, GL_PRINT, GL_COPY, GL_SCHMIDT, GL_WULFF, GL_POINTS, GL_CIRCLES, GL_KAMB, GL_PCT, GL_STATS, GL_GAP };
static const button BTN[] = {
    { IDM_OPEN, "Open a file (F2)", GL_OPEN }, { IDM_PRINT, "Print the net (Ctrl+P)", GL_PRINT }, { IDM_COPY, "Copy the net (Ctrl+C)", GL_COPY },
    { 0, 0, GL_GAP },
    { IDM_SCHMIDT, "Equal-area (Schmidt)", GL_SCHMIDT }, { IDM_WULFF, "Equal-angle (Wulff)", GL_WULFF },
    { 0, 0, GL_GAP },
    { IDM_POINTS, "Points (F4)", GL_POINTS }, { IDM_CIRCLES, "Great circles (F5)", GL_CIRCLES },
    { IDM_KAMB, "Kamb contours", GL_KAMB }, { IDM_PCT, "1% contours", GL_PCT }, { IDM_STATS, "Statistics (F7)", GL_STATS },
};
#define NBTN (int)(sizeof BTN / sizeof BTN[0])
static int pressed = -1, hot = -1;

static int btn_x(int i) { int x = 4, k; for (k = 0; k < i; k++) x += BTN[k].glyph == GL_GAP ? 8 : 25; return x; }
static int btn_at(int x, int y)
{
    int i;
    if (y < 3 || y > 3 + 22) return -1;
    for (i = 0; i < NBTN; i++) if (BTN[i].glyph != GL_GAP && x >= btn_x(i) && x < btn_x(i) + 23) return i;
    return -1;
}
static int btn_down(int i)       /* shown pushed in: a toggle that is on */
{
    switch (BTN[i].id) {
    case IDM_SCHMIDT: return proj == ST_EQUAL_AREA;
    case IDM_WULFF: return proj == ST_EQUAL_ANGLE;
    case IDM_POINTS: return show_data;
    case IDM_CIRCLES: return show_gc > 0;
    case IDM_KAMB: return contour == 1;
    case IDM_PCT: return contour == 2;
    case IDM_STATS: return show_stats;
    }
    return 0;
}
static void bevel(HDC dc, int x0, int y0, int x1, int y1, int in)
{
    HPEN hi = CreatePen(PS_SOLID, 0, in ? RGB(128, 128, 128) : RGB(255, 255, 255));
    HPEN lo = CreatePen(PS_SOLID, 0, in ? RGB(255, 255, 255) : RGB(128, 128, 128));
    HPEN old = (HPEN)SelectObject(dc, hi);
    MoveToEx(dc, x0, y1 - 1, NULL); LineTo(dc, x0, y0); LineTo(dc, x1, y0);
    SelectObject(dc, lo);
    MoveToEx(dc, x1 - 1, y0 + 1, NULL); LineTo(dc, x1 - 1, y1 - 1); LineTo(dc, x0, y1 - 1);
    SelectObject(dc, old); DeleteObject(hi); DeleteObject(lo);
}
/* the glyphs, 16x16, drawn with the same pens as everything else */
static void glyph(HDC dc, int g, int x, int y)
{
    HPEN ink = CreatePen(PS_SOLID, 0, RGB(0, 0, 0)), navy = CreatePen(PS_SOLID, 0, RGB(0, 0, 128)), red = CreatePen(PS_SOLID, 0, RGB(200, 0, 0));
    HPEN teal = CreatePen(PS_SOLID, 0, RGB(0, 128, 128)), orange = CreatePen(PS_SOLID, 0, RGB(230, 130, 0)), old;
    HBRUSH yellow = CreateSolidBrush(RGB(255, 255, 0)), white = CreateSolidBrush(RGB(255, 255, 255)), oldb;
    old = (HPEN)SelectObject(dc, ink);
    oldb = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
    switch (g) {
    case GL_OPEN:                                    /* a folder, opening */
        SelectObject(dc, yellow); Rectangle(dc, x + 1, y + 4, x + 14, y + 14);
        MoveToEx(dc, x + 1, y + 4, NULL); LineTo(dc, x + 4, y + 2); LineTo(dc, x + 7, y + 2); LineTo(dc, x + 8, y + 4); break;
    case GL_PRINT:                                   /* a printer, a page in it */
        SelectObject(dc, white); Rectangle(dc, x + 4, y + 1, x + 12, y + 7);
        SelectObject(dc, GetStockObject(LTGRAY_BRUSH)); Rectangle(dc, x + 1, y + 6, x + 15, y + 13);
        SelectObject(dc, white); Rectangle(dc, x + 4, y + 10, x + 12, y + 15); break;
    case GL_COPY:                                    /* two pages */
        SelectObject(dc, white); Rectangle(dc, x + 1, y + 1, x + 9, y + 11); Rectangle(dc, x + 6, y + 5, x + 14, y + 15); break;
    case GL_SCHMIDT: case GL_WULFF:                  /* a net: the rim, a cross, a great circle */
        Ellipse(dc, x + 1, y + 1, x + 15, y + 15);
        MoveToEx(dc, x + 8, y + 1, NULL); LineTo(dc, x + 8, y + 15);
        SelectObject(dc, navy);
        if (g == GL_SCHMIDT) { Arc(dc, x + 3, y + 1, x + 13, y + 15, x + 8, y + 1, x + 8, y + 15); }
        else { Arc(dc, x + 5, y + 1, x + 11, y + 15, x + 8, y + 1, x + 8, y + 15); }
        SetTextColor(dc, RGB(0, 0, 0)); break;
    case GL_POINTS:                                  /* poles */
        SelectObject(dc, red);
        Rectangle(dc, x + 3, y + 4, x + 5, y + 6); Rectangle(dc, x + 9, y + 3, x + 11, y + 5); Rectangle(dc, x + 6, y + 9, x + 8, y + 11);
        Rectangle(dc, x + 11, y + 11, x + 13, y + 13); Rectangle(dc, x + 2, y + 12, x + 4, y + 14); break;
    case GL_CIRCLES:                                 /* great circles */
        Ellipse(dc, x + 1, y + 1, x + 15, y + 15);
        SelectObject(dc, teal); Arc(dc, x - 4, y + 1, x + 10, y + 15, x + 3, y + 1, x + 3, y + 15);
        Arc(dc, x + 6, y + 1, x + 20, y + 15, x + 13, y + 15, x + 13, y + 1); break;
    case GL_KAMB: case GL_PCT:                       /* contours */
        SelectObject(dc, g == GL_KAMB ? teal : orange);
        Ellipse(dc, x + 1, y + 2, x + 15, y + 14);
        SelectObject(dc, red); Ellipse(dc, x + 5, y + 5, x + 11, y + 11); break;
    case GL_STATS:                                   /* the eigenvectors: three squares */
        SelectObject(dc, navy);
        Rectangle(dc, x + 1, y + 1, x + 6, y + 6); Rectangle(dc, x + 10, y + 4, x + 15, y + 9); Rectangle(dc, x + 4, y + 10, x + 9, y + 15); break;
    }
    SelectObject(dc, old); SelectObject(dc, oldb);
    DeleteObject(ink); DeleteObject(navy); DeleteObject(red); DeleteObject(teal); DeleteObject(orange);
    DeleteObject(yellow); DeleteObject(white);
}
static LRESULT CALLBACK BarProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT rc;
        int i, x, in;
        GetClientRect(w, &rc);
        FillRect(dc, &rc, (HBRUSH)GetStockObject(LTGRAY_BRUSH));
        bevel(dc, 0, 0, rc.right, rc.bottom, 0);
        for (i = 0; i < NBTN; i++) {
            if (BTN[i].glyph == GL_GAP) continue;
            x = btn_x(i);
            in = (i == pressed && i == hot) || btn_down(i);
            {   RECT b; b.left = x; b.top = 3; b.right = x + 23; b.bottom = 25;
                FillRect(dc, &b, (HBRUSH)GetStockObject(in && btn_down(i) ? WHITE_BRUSH : LTGRAY_BRUSH)); }
            bevel(dc, x, 3, x + 23, 25, in);
            glyph(dc, BTN[i].glyph, x + 3 + in, 6 + in);
        }
        EndPaint(w, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
        pressed = hot = btn_at((short)LOWORD(lp), (short)HIWORD(lp));
        if (pressed >= 0) { SetCapture(w); InvalidateRect(w, NULL, FALSE); }
        return 0;
    case WM_MOUSEMOVE: {
        int h = btn_at((short)LOWORD(lp), (short)HIWORD(lp));
        if (h != hot) { hot = h; InvalidateRect(w, NULL, FALSE); }
        if (h >= 0 && BTN[h].tip) { strcpy(hover_text, BTN[h].tip); if (sbar) InvalidateRect(sbar, NULL, FALSE); }
        return 0;
    }
    case WM_LBUTTONUP: {
        int i = pressed;
        ReleaseCapture();
        pressed = -1;
        InvalidateRect(w, NULL, FALSE);
        if (i >= 0 && i == btn_at((short)LOWORD(lp), (short)HIWORD(lp))) PostMessage(frame, WM_COMMAND, BTN[i].id, 0);
        return 0;
    }
    }
    return DefWindowProc(w, m, wp, lp);
}
static LRESULT CALLBACK StatusProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT rc, in;
        HFONT f = CreateFont(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, VARIABLE_PITCH | FF_SWISS, "Arial"), old;
        GetClientRect(w, &rc);
        FillRect(dc, &rc, (HBRUSH)GetStockObject(LTGRAY_BRUSH));
        in.left = 3; in.top = 3; in.right = rc.right - 3; in.bottom = rc.bottom - 2;
        bevel(dc, in.left, in.top, in.right, in.bottom, 1);
        old = (HFONT)SelectObject(dc, f);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(0, 0, 0));
        in.left += 6; in.top += 1;
        DrawText(dc, hover_text[0] ? hover_text : status_text, -1, &in, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, old); DeleteObject(f);
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProc(w, m, wp, lp);
}

/* ---------------------------------------------------------------- the commands */
static void auto_circles(void) { if (show_gc < 0 || show_gc == 2) show_gc = nplanes && nplanes <= 60 ? 2 : -1; }

static void load(const char *p)
{
    if (data_load(p, -1, msg)) { auto_circles(); sprintf(status_text, "%s: %ld planes, %ld lines", base_name(), nplanes, nlines); }
    else strcpy(status_text, msg);
    set_status(status_text);
    open_net();
    refresh();
}
static void do_open(void)
{
    OPENFILENAME of;
    char p[260] = "";
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Measurements (*.csv;*.dat;*.txt)\0*.csv;*.dat;*.txt\0All files (*.*)\0*.*\0";
    of.lpstrFile = p; of.nMaxFile = sizeof p;
    of.lpstrTitle = "Open a file";
    of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    if (GetOpenFileName(&of)) load(p);
}

/* the net as a picture: a bitmap of w x h, drawn as the window draws it */
static HBITMAP net_bitmap(int w, int h)
{
    HDC sc = GetDC(NULL), mem = CreateCompatibleDC(sc);
    HBITMAP bm = CreateCompatibleBitmap(sc, w, h), old;
    RECT rc;
    old = (HBITMAP)SelectObject(mem, bm);
    rc.left = 0; rc.top = 0; rc.right = w; rc.bottom = h;
    picture(mem, &rc, 1, 1, NULL);
    SelectObject(mem, old);
    DeleteDC(mem); ReleaseDC(NULL, sc);
    return bm;
}
static void do_copy(void)
{
    HDC mf = CreateMetaFile(NULL);
    HMETAFILE hm;
    HGLOBAL g;
    METAFILEPICT *mp;
    RECT rc;
    int W = 1400, H = 1000;                        /* the metafile's own units: twice a screen's (u = 2) */
    SetMapMode(mf, MM_ANISOTROPIC);
    SetWindowOrgEx(mf, 0, 0, NULL);
    SetWindowExtEx(mf, W, H, NULL);
    rc.left = 0; rc.top = 0; rc.right = W; rc.bottom = H;
    picture(mf, &rc, 2, 0, NULL);
    hm = CloseMetaFile(mf);
    if (!OpenClipboard(frame)) { DeleteMetaFile(hm); return; }
    EmptyClipboard();
    g = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, sizeof(METAFILEPICT));
    mp = (METAFILEPICT *)GlobalLock(g);
    mp->mm = MM_ANISOTROPIC; mp->xExt = 14000; mp->yExt = 10000; mp->hMF = hm;   /* 14 x 10 cm */
    GlobalUnlock(g);
    SetClipboardData(CF_METAFILEPICT, g);
    SetClipboardData(CF_BITMAP, net_bitmap(700, 500));
    CloseClipboard();
    set_status("the net is on the clipboard (a picture, and a bitmap)");
}
static int write_bmp(const char *path, HBITMAP bm, int w, int h)
{
    BITMAPINFO bi;
    BITMAPFILEHEADER fh;
    long stride = ((long)w * 3 + 3) & ~3L, size = stride * h;
    unsigned char *px = (unsigned char *)GlobalAlloc(GMEM_FIXED, (DWORD)size);
    HDC sc;
    FILE *f;
    int ok;
    if (!px) return 0;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 24; bi.bmiHeader.biCompression = BI_RGB;
    sc = GetDC(NULL);
    GetDIBits(sc, bm, 0, (UINT)h, px, &bi, DIB_RGB_COLORS);
    ReleaseDC(NULL, sc);
    memset(&fh, 0, sizeof fh);
    fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof bi.bmiHeader; fh.bfSize = fh.bfOffBits + (DWORD)size;
    f = fopen(path, "wb");
    ok = f && fwrite(&fh, sizeof fh, 1, f) == 1 && fwrite(&bi.bmiHeader, sizeof bi.bmiHeader, 1, f) == 1 && fwrite(px, 1, (size_t)size, f) == (size_t)size;
    if (f) fclose(f);
    GlobalFree((HGLOBAL)px);
    return ok;
}
static void do_savebmp(void)
{
    OPENFILENAME of;
    char p[260] = "NET.BMP";
    HBITMAP bm;
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Bitmap (*.bmp)\0*.bmp\0";
    of.lpstrFile = p; of.nMaxFile = sizeof p; of.lpstrDefExt = "bmp";
    of.lpstrTitle = "Save the net as a picture";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    if (!GetSaveFileName(&of)) return;
    bm = net_bitmap(1000, 700);
    set_status(write_bmp(p, bm, 1000, 700) ? "the net is saved as a bitmap" : "couldn't write the picture");
    DeleteObject(bm);
}
static void do_print(void)
{
    PRINTDLG pd;
    DOCINFO di;
    RECT rc;
    int pw, ph, u;
    memset(&pd, 0, sizeof pd);
    pd.lStructSize = sizeof pd; pd.hwndOwner = frame; pd.Flags = PD_RETURNDC | PD_NOPAGENUMS | PD_NOSELECTION;
    if (!PrintDlg(&pd)) return;
    memset(&di, 0, sizeof di);
    di.cbSize = sizeof di; di.lpszDocName = "StarStereo 93 - the net";
    pw = GetDeviceCaps(pd.hDC, HORZRES); ph = GetDeviceCaps(pd.hDC, VERTRES);
    u = GetDeviceCaps(pd.hDC, LOGPIXELSX) / 96; if (u < 1) u = 1;
    if (StartDoc(pd.hDC, &di) > 0 && StartPage(pd.hDC) > 0) {
        rc.left = pw / 12; rc.top = ph / 12; rc.right = pw - pw / 12; rc.bottom = rc.top + (rc.right - rc.left) * 7 / 10;
        picture(pd.hDC, &rc, u, 1, NULL);
        EndPage(pd.hDC); EndDoc(pd.hDC);
        set_status("the net went to the printer");
    } else set_status("the printer refused the page");
    DeleteDC(pd.hDC);
    if (pd.hDevMode) GlobalFree(pd.hDevMode);
    if (pd.hDevNames) GlobalFree(pd.hDevNames);
}
static void do_report(void)
{
    char out[1200], s[40], t[16], *o = out;
    int k;
    analyse();
    o += sprintf(o, "%s\r\n%ld planes, %ld lines\r\n", base_name(), nplanes, nlines);
    if (skipped) o += sprintf(o, "%ld rows skipped\r\n", skipped);
    if (n < 2) sprintf(o, "\r\ntoo few %s for statistics\r\n", akind ? "lines" : "planes");
    else {
        o += sprintf(o, "\r\norientation tensor of the %s\r\n", akind ? "lines" : "poles");
        for (k = 0; k < 3; k++) { fdec(t, E.val[k], 30, 4); fatt(s, &E.vec[k], 0); o += sprintf(o, "  S%d  %s   axis %s\r\n", k + 1, t, s); }
        if (Kinf) strcpy(t, "inf"); else fdec(t, K, 16, 3);
        o += sprintf(o, "  K  %s   %s\r\n", t, E.shape == ST_GIRDLE ? "girdle" : E.shape == ST_CLUSTER ? "cluster" : "no preferred orientation");
        if (E.shape == ST_GIRDLE) { fatt(s, &E.vec[2], 0); o += sprintf(o, "  girdle axis (beta) %s\r\n", s); }
        fatt(s, &mean, akind == 0); fdec(t, rbar, 30, 4);
        sprintf(o, "  mean %s %s   R %s\r\n", akind ? "line" : "plane", s, t);
    }
    MessageBox(frame, out, "Report - " PRODUCT, MB_OK | MB_ICONINFORMATION);
}
static void command(int id)
{
    switch (id) {
    case IDM_OPEN: do_open(); break;
    case IDM_SAVEBMP: do_savebmp(); break;
    case IDM_PRINT: do_print(); break;
    case IDM_EXIT: PostMessage(frame, WM_CLOSE, 0, 0); break;
    case IDM_COPY: do_copy(); break;
    case IDM_POINTS: show_data = !show_data; break;
    case IDM_CIRCLES: show_gc = show_gc > 0 ? 0 : 1; break;
    case IDM_STATS: show_stats = !show_stats; break;
    case IDM_SCHMIDT: proj = ST_EQUAL_AREA; cdirty = 1; break;
    case IDM_WULFF: proj = ST_EQUAL_ANGLE; cdirty = 1; break;
    case IDM_PROJ: proj = proj == ST_EQUAL_AREA ? ST_EQUAL_ANGLE : ST_EQUAL_AREA; cdirty = 1; break;
    case IDM_COFF: contour = 0; break;
    case IDM_KAMB: contour = contour == 1 ? 0 : 1; cdirty = 1; break;
    case IDM_PCT: contour = contour == 2 ? 0 : 2; cdirty = 1; break;
    case IDM_CNEXT: contour = (contour + 1) % 3; cdirty = 1; break;
    case IDM_OFPLANES: akind = 0; data_refresh(); break;
    case IDM_OFLINES: akind = 1; data_refresh(); break;
    case IDM_REPORT: do_report(); break;
    case IDM_TOOLBAR: show_bar = !show_bar; ShowWindow(bar, show_bar ? SW_SHOW : SW_HIDE); SendMessage(frame, WM_SIZE, 0, 0); break;
    case IDM_STATUSBAR: show_status = !show_status; ShowWindow(sbar, show_status ? SW_SHOW : SW_HIDE); SendMessage(frame, WM_SIZE, 0, 0); break;
    case IDM_NET: open_net(); break;
    case IDM_CASCADE: SendMessage(mdi, WM_MDICASCADE, 0, 0); break;
    case IDM_TILE: SendMessage(mdi, WM_MDITILE, MDITILE_VERTICAL, 0); break;
    case IDM_ARRANGE: SendMessage(mdi, WM_MDIICONARRANGE, 0, 0); break;
    case IDM_KEYS:
        MessageBox(frame,
            "F1\tthese keys\r\nF2\topen a file\r\nF3\tSchmidt / Wulff\r\nF4\tpoints\r\nF5\tgreat circles\r\n"
            "F6\tcontours: off, Kamb, 1%\r\nF7\tstatistics\r\nCtrl+P\tprint the net\r\nCtrl+C\tcopy the net\r\n"
            "Shift+F5\tcascade the windows\r\nShift+F4\ttile them\r\n\r\nOver the net, the status bar reads the attitude under the mouse.",
            "Keys - " PRODUCT, MB_OK);
        break;
    case IDM_ABOUT:
        MessageBox(frame,
            EDITION "\r\n\r\nStereographic projection for structural geology.\r\n"
            "One 32-bit program for Windows 3.1 (with Win32s) and every Windows after it.\r\n"
            "Its sibling, the Professional DOS Engine (STARSTER.EXE), is on the same disk.\r\n\r\n"
            "Every number here is an integer: no maths coprocessor needed.\r\n\r\n"
            "(c) 1989-1993 Geoscientific Chaos Union.\r\n\r\n"
            "A design fiction, written in 2026: wuffle's imagined ancestor (gentropic.org/wuffle). MIT licence.",
            "About " PRODUCT, MB_OK | MB_ICONINFORMATION);
        break;
    default: return;
    }
    refresh();
}
static void check(UINT id, int on) { CheckMenuItem(menu, id, MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED)); }
static void menu_state(void)
{
    check(IDM_POINTS, show_data); check(IDM_CIRCLES, show_gc > 0); check(IDM_STATS, show_stats);
    check(IDM_TOOLBAR, show_bar); check(IDM_STATUSBAR, show_status);
    check(IDM_SCHMIDT, proj == ST_EQUAL_AREA); check(IDM_WULFF, proj == ST_EQUAL_ANGLE);
    check(IDM_COFF, contour == 0); check(IDM_KAMB, contour == 1); check(IDM_PCT, contour == 2);
    check(IDM_OFPLANES, akind == 0); check(IDM_OFLINES, akind == 1);
    EnableMenuItem(menu, IDM_OFPLANES, MF_BYCOMMAND | (nplanes > 1 ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(menu, IDM_OFLINES, MF_BYCOMMAND | (nlines > 1 ? MF_ENABLED : MF_GRAYED));
}

/* ---------------------------------------------------------------- the frame */
static LRESULT CALLBACK FrameProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CREATE: {
        CLIENTCREATESTRUCT cc;
        cc.hWindowMenu = GetSubMenu(GetMenu(w), 5);
        cc.idFirstChild = IDM_FIRSTCHILD;
        mdi = CreateWindow("MDICLIENT", NULL, WS_CHILD | WS_CLIPCHILDREN | WS_VSCROLL | WS_HSCROLL | WS_VISIBLE,
                           0, 0, 0, 0, w, (HMENU)0xCAC, hinst, &cc);
        bar = CreateWindow("StarStereoBar", NULL, WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, w, NULL, hinst, NULL);
        sbar = CreateWindow("StarStereoStatus", NULL, WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, w, NULL, hinst, NULL);
        return 0;
    }
    case WM_SIZE: {
        RECT rc;
        int top, bottom;
        GetClientRect(w, &rc);
        top = show_bar ? BAR_H : 0; bottom = rc.bottom - (show_status ? STATUS_H : 0);
        if (bar) MoveWindow(bar, 0, 0, rc.right, BAR_H, TRUE);
        if (sbar) MoveWindow(sbar, 0, rc.bottom - STATUS_H, rc.right, STATUS_H, TRUE);
        if (mdi) MoveWindow(mdi, 0, top, rc.right, bottom - top, TRUE);
        return 0;                                    /* (not DefFrameProc: it would size the MDI client over our bars) */
    }
    case WM_INITMENUPOPUP: menu_state(); break;
    case WM_MENUSELECT: hover_text[0] = 0; break;
    case WM_COMMAND:
        if (LOWORD(wp) >= IDM_OPEN && LOWORD(wp) < IDM_FIRSTCHILD) { command(LOWORD(wp)); return 0; }
        break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefFrameProc(w, mdi, m, wp, lp);
}

static int reg(const char *name, WNDPROC proc, HBRUSH bg, HICON icon)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = proc; wc.hInstance = hinst; wc.hIcon = icon;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.hbrBackground = bg; wc.lpszClassName = name;
    return RegisterClass(&wc) != 0;
}

/* STAR_TRACE builds only (STAR93T.EXE, for finding where a Windows stops it): started with /T<n>, the program
   stops at stage n with a box saying it got there */
#ifdef STAR_TRACE
static int stop_at = 0;
#define STAGE(k, what) do { if (stop_at == (k)) { MessageBox(NULL, "reached: " what, "StarStereo trace", MB_OK); ExitProcess(0); } } while (0)
#else
#define STAGE(k, what) do { } while (0)
#endif

int PASCAL WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    MSG mg;
    HACCEL acc;
    HICON icon;
    char file[260];
    (void)prev;
    hinst = inst;
#ifdef STAR_TRACE
    while (*cmd == ' ') cmd++;
    if ((cmd[0] == '/' || cmd[0] == '-') && (cmd[1] == 'T' || cmd[1] == 't')) { stop_at = cmd[2] - '0'; cmd += 3; }
#endif
    STAGE(7, "WinMain");
    icon = LoadIcon(inst, MAKEINTRESOURCE(IDI_STAR));
    STAGE(8, "the icon");
    if (!reg("StarStereoFrame", FrameProc, (HBRUSH)(COLOR_APPWORKSPACE + 1), icon) ||
        !reg("StarStereoNet", NetProc, NULL, icon) ||
        !reg("StarStereoBar", BarProc, NULL, NULL) || !reg("StarStereoStatus", StatusProc, NULL, NULL)) return 1;
    STAGE(1, "the window classes");
    menu = LoadMenu(inst, MAKEINTRESOURCE(IDR_MENU));
    acc = LoadAccelerators(inst, MAKEINTRESOURCE(IDR_ACCEL));
    LoadString(inst, IDS_READY, status_text, sizeof status_text);
    STAGE(2, "the menu and the keys");
    frame = CreateWindow("StarStereoFrame", PRODUCT, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                         CW_USEDEFAULT, CW_USEDEFAULT, 820, 600, NULL, menu, inst, NULL);
    if (!frame) return 1;
    STAGE(3, "the frame created");
    ShowWindow(frame, show);
    UpdateWindow(frame);
    STAGE(4, "the frame shown");
    data_new();
    /* the command line: a file to open (quotes allowed) */
    while (*cmd == ' ') cmd++;
    if (*cmd) {
        strncpy(file, *cmd == '"' ? cmd + 1 : cmd, sizeof file - 1); file[sizeof file - 1] = 0;
        file[strcspn(file, "\"")] = 0;
        load(file);
    } else open_net();
    STAGE(5, "the net window");
    while (GetMessage(&mg, NULL, 0, 0)) {
#ifdef STAR_TRACE
        if (stop_at == 6 && mg.message == WM_PAINT) { static int np = 0; if (++np > 20) STAGE(6, "twenty paints"); }
#endif
        if (!TranslateMDISysAccel(mdi, &mg) && !TranslateAccelerator(frame, acc, &mg)) {
            TranslateMessage(&mg);
            DispatchMessage(&mg);
        }
    }
    return (int)mg.wParam;
}
