/*
 * SMOOTH.C -- the net drawn smooth: StarStereo 93's own canvas, antialiased
 * lines (Xiaolin Wu's, 1991, in integers -- nothing here may use the maths
 * coprocessor) into a 24-bit buffer that is then copied to the window. The
 * text goes on top through GDI, so it gets ClearType where Windows has it.
 *
 * Used only where it is worth it: a screen of more than 256 colours, and (by
 * default) a Windows of the XP years or later -- a 1993 machine keeps plain GDI,
 * which its display driver does fast. View > Smooth lines turns it on or off.
 * Paper and the clipboard always get plain GDI.
 */
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "net.h"
#include "smooth.h"

#define MAXT 160
typedef struct {
    unsigned char *px;                   /* BGR, top-down */
    int w, h, ox, oy;                    /* the buffer, and where its corner is in the window */
    long stride;
    const COLORREF *pal;
    HDC dc;                              /* for measuring and, at the end, the text */
    HFONT font;
    int nt;
    struct { int x, y, col; char s[96]; } t[MAXT];   /* (UTF-8: a CJK name is 3 bytes a character) */
} smooth;

/* one pixel, a = 0..256 of the colour over what is there */
static void blend(smooth *s, int x, int y, COLORREF c, int a)
{
    unsigned char *p;
    x -= s->ox; y -= s->oy;
    if (x < 0 || y < 0 || x >= s->w || y >= s->h || a <= 0) return;
    p = s->px + y * s->stride + x * 3;
    if (a >= 256) { p[0] = GetBValue(c); p[1] = GetGValue(c); p[2] = GetRValue(c); return; }
    p[0] = (unsigned char)(p[0] + ((GetBValue(c) - p[0]) * a >> 8));
    p[1] = (unsigned char)(p[1] + ((GetGValue(c) - p[1]) * a >> 8));
    p[2] = (unsigned char)(p[2] + ((GetRValue(c) - p[2]) * a >> 8));
}
/* Wu: along the long axis one step a pixel; across it, the line's exact place split between the two pixels it
   falls between. on/off: a dash pattern, in steps along the line (off 0: solid) */
static void wu(smooth *s, int x0, int y0, int x1, int y1, COLORREF c, int on, int off)
{
    int steep = (y1 > y0 ? y1 - y0 : y0 - y1) > (x1 > x0 ? x1 - x0 : x0 - x1), t, x, k = 0;
    long dx, dy, grad, ip;
    if (steep) { t = x0; x0 = y0; y0 = t; t = x1; x1 = y1; y1 = t; }
    if (x0 > x1) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    dx = x1 - x0; dy = y1 - y0;
    grad = dx ? (dy << 16) / dx : 0;
    ip = (long)y0 << 16;
    for (x = x0; x <= x1; x++, ip += grad, k++) {
        int y = (int)(ip >> 16), f = (int)((ip >> 8) & 255);
        if (off && k % (on + off) >= on) continue;
        if (steep) { blend(s, y, x, c, 256 - f); blend(s, y + 1, x, c, f); }
        else { blend(s, x, y, c, 256 - f); blend(s, x, y + 1, c, f); }
    }
}
/* a line u pixels thick: u Wu lines side by side, across the long axis */
static void thick(smooth *s, int u, int x0, int y0, int x1, int y1, COLORREF c, int on, int off)
{
    int k, steep = (y1 > y0 ? y1 - y0 : y0 - y1) > (x1 > x0 ? x1 - x0 : x0 - x1);
    for (k = 0; k < u; k++) {
        int d = k - (u - 1) / 2;
        if (steep) wu(s, x0 + d, y0, x1 + d, y1, c, on, off); else wu(s, x0, y0 + d, x1, y1 + d, c, on, off);
    }
}

/* Wu between points in 16ths of a pixel: the curves' vertices unrounded, so a great circle bends where it bends and
   not where a rounding put it */
static void wuq(smooth *s, long x0, long y0, long x1, long y1, COLORREF c)
{
    int steep = (y1 > y0 ? y1 - y0 : y0 - y1) > (x1 > x0 ? x1 - x0 : x0 - x1);
    long t, dx, dy, grad, ip, x, xs, xe;
    if (steep) { t = x0; x0 = y0; y0 = t; t = x1; x1 = y1; y1 = t; }
    if (x0 > x1) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    dx = x1 - x0; dy = y1 - y0;
    if (!dx) return;
    grad = (dy << 16) / dx;                              /* (rise a pixel, Q16: |grad| <= 1) */
    xs = (x0 + 15) >> 4; xe = x1 >> 4;                   /* the pixel columns whose centres it crosses */
    ip = (y0 << 12) + ((((xs << 4) - x0) * grad) >> 4);
    for (x = xs; x <= xe; x++, ip += grad) {
        int y = (int)(ip >> 16), f = (int)((ip >> 8) & 255);
        if (steep) { blend(s, y, (int)x, c, 256 - f); blend(s, y + 1, (int)x, c, f); }
        else { blend(s, (int)x, y, c, 256 - f); blend(s, (int)x, y + 1, c, f); }
    }
}
static unsigned long isqrt(unsigned long v)
{
    unsigned long r = 0, b = 1UL << 30;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}

/* ---- the canvas ---- */
static smooth *S_(canvas *c) { return (smooth *)c->ctx; }
static void s_line(canvas *c, int x0, int y0, int x1, int y1, int col) { thick(S_(c), c->u, x0, y0, x1, y1, S_(c)->pal[col], 1, 0); }
static void s_dline(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off) { thick(S_(c), c->u, x0, y0, x1, y1, S_(c)->pal[col], on * c->u, off * c->u); }
static void s_lineq(canvas *c, long x0, long y0, long x1, long y1, int col)
{
    int k, u = c->u, steep = (y1 > y0 ? y1 - y0 : y0 - y1) > (x1 > x0 ? x1 - x0 : x0 - x1);
    for (k = 0; k < u; k++) {                            /* (u pixels thick: side by side, across the long axis) */
        long d = (long)(k - (u - 1) / 2) << 4;
        if (steep) wuq(S_(c), x0 + d, y0, x1 + d, y1, S_(c)->pal[col]); else wuq(S_(c), x0, y0 + d, x1, y1 + d, S_(c)->pal[col]);
    }
}
/* a circle from each pixel's own distance to the centre (in 16ths): round all the way round, u pixels thick */
static void ring(canvas *c, int xc, int yc, int r, int col)
{
    smooth *s = S_(c);
    int u = c->u, y;
    long out = r + u + 1, in = r - u - 1 > 0 ? r - u - 1 : 0;
    for (y = -(int)out; y <= (int)out; y++) {
        long y2 = (long)y * y, xo, xi, x;
        xo = (long)isqrt((unsigned long)(out * out - y2));
        xi = in * in > y2 ? (long)isqrt((unsigned long)(in * in - y2)) : 0;
        for (x = -xo; x <= xo; x++) {
            long d, a;
            if (x > -xi && x < xi) { x = xi - 1; continue; }   /* (inside the ring: nothing) */
            d = (long)isqrt((unsigned long)((x * x + y2) << 8)) - ((long)r << 4);   /* off the circle, 16ths */
            if (d < 0) d = -d;
            a = ((long)u * 8 + 8 - d) * 16;              /* full within half the width, fading over a pixel */
            if (a > 0) blend(s, xc + (int)x, yc + y, s->pal[col], a > 256 ? 256 : (int)a);
        }
    }
}
static void s_circle(canvas *c, int xc, int yc, int r, int col)
{
    int k, n = r < 8 ? 16 : r < 60 ? 48 : 180, x0 = xc + r, y0 = yc, x1, y1;
    s32 co, si;
    if (r >= 8) { ring(c, xc, yc, r, col); return; }
    for (k = 1; k <= n; k++) {
        cordic_rot((s32)((360L << 16) / n * k), &co, &si);
        x1 = xc + (int)mulsh(co, r, 30); y1 = yc - (int)mulsh(si, r, 30);
        thick(S_(c), c->u, x0, y0, x1, y1, S_(c)->pal[col], 1, 0);
        x0 = x1; y0 = y1;
    }
}
static void s_fill(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    int x, y;
    for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) blend(S_(c), x, y, S_(c)->pal[col], 256);
}
static canvas *poly_c;                                   /* (the span callback's canvas and colour) */
static int poly_col;
static void s_span(void *ctx, int y, int xa, int xb) { (void)ctx; s_fill(poly_c, xa, y, xb, y, poly_col); }
static void s_poly(canvas *c, const int *xy, int k, int col) { poly_c = c; poly_col = col; net_spans(xy, k, 1, s_span, 0); }
static void s_rect(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    s_line(c, x0, y0, x1, y0, col); s_line(c, x1, y0, x1, y1, col); s_line(c, x1, y1, x0, y1, col); s_line(c, x0, y1, x0, y0, col);
}
static void s_text(canvas *c, int x, int y, const char *str, int col, int tall)
{
    smooth *s = S_(c);
    (void)tall;
    if (s->nt == MAXT) return;
    s->t[s->nt].x = x; s->t[s->nt].y = y; s->t[s->nt].col = col;
    strncpy(s->t[s->nt].s, str, sizeof s->t[0].s - 1); s->t[s->nt].s[sizeof s->t[0].s - 1] = 0; ui_trunc(s->t[s->nt].s); ui_text(s->t[s->nt].s);
    s->nt++;
}
static int s_twidth(canvas *c, const char *str)
{
    SIZE z;
    SelectObject(S_(c)->dc, S_(c)->font);
    str = ui_copy(str);                                  /* (measured as it is drawn) */
    return GetTextExtentPoint(S_(c)->dc, str, (int)strlen(str), &z) ? z.cx : c->cw * (int)strlen(str);
}

/* the net and its panel, smooth, into rc of dc (a memory DC the caller copies to the window). 0: no memory */
int smooth_picture(HDC dc, const RECT *rc, int u, const char *name, const char *hint, const COLORREF *pal, canvas *out)
{
    smooth *s = (smooth *)malloc(sizeof *s);
    canvas c;
    BITMAPINFO bi;
    TEXTMETRIC tm;
    HFONT old;
    int k;
    if (!s) return 0;
    memset(s, 0, sizeof *s);
    s->ox = rc->left; s->oy = rc->top; s->w = rc->right - rc->left; s->h = rc->bottom - rc->top;
    s->stride = ((long)s->w * 3 + 3) & ~3L;
    if (s->w <= 0 || s->h <= 0 || !(s->px = (unsigned char *)malloc((size_t)(s->stride * s->h)))) { free(s); return 0; }
    memset(s->px, 255, (size_t)(s->stride * s->h));     /* white paper */
    s->pal = pal; s->dc = dc;
    s->font = CreateFont(-DPX(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, "Arial");
    old = (HFONT)SelectObject(dc, s->font);
    GetTextMetrics(dc, &tm);
    memset(&c, 0, sizeof c);
    c.ctx = s; c.u = u; c.lh = tm.tmHeight + 4 * u; c.cw = 8 * u;
    c.line = s_line; c.dline = s_dline; c.circle = s_circle; c.fill = s_fill; c.rect = s_rect; c.text = s_text; c.twidth = s_twidth;
    c.lineq = s_lineq;                                   /* (the curves unrounded) */
    c.clip = 0;                                          /* the engine cuts the contours at the rim itself */
    c.poly = s_poly;
    net_figure(&c, rc->left, rc->top, s->w, s->h, name, hint);
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = s->w; bi.bmiHeader.biHeight = -s->h;   /* top-down */
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 24; bi.bmiHeader.biCompression = BI_RGB;
    SetDIBitsToDevice(dc, rc->left, rc->top, (DWORD)s->w, (DWORD)s->h, 0, 0, 0, (UINT)s->h, s->px, &bi, DIB_RGB_COLORS);
    SetBkMode(dc, TRANSPARENT);
    for (k = 0; k < s->nt; k++) { SetTextColor(dc, pal[s->t[k].col]); TextOut(dc, s->t[k].x, s->t[k].y, s->t[k].s, (int)strlen(s->t[k].s)); }
    SelectObject(dc, old);
    DeleteObject(s->font);
    if (out) { *out = c; out->ctx = 0; }
    free(s->px); free(s);
    return 1;
}
