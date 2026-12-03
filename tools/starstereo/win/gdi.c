/*
 * GDI.C -- the GDI canvas: the engine's drawing calls (NET.H's canvas) on a Windows device -- the screen,
 * the printer's page, a metafile -- and the palettes, by role.
 * A part of StarStereo 93 for Windows (MAIN.C's; what the parts share: STAR93.H).
 */
#include <windows.h>
#include <shellapi.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doc.h"
#include "edit.h"
#include "select.h"
#include "export.h"
#include "resource.h"
#include "app.h"
#include "gcs.h"                                     /* (gcs_strict: /STRICT) */
#include "smooth.h"
#include "settings.h"
#include "ssd.h"
#include "ocdata.h"
#include "report.h"
#include "result.h"

#define EndDialog tool_end                               /* (a form ends as a dialog or as a panel: TOOLPAN.C) */
#include "tools.h"
#include "fileio.h"
int file_dialog(OPENFILENAME *of, int save);             /* (WIDE.C: the Open/Save dialogs, Unicode on NT) */
int wide_dropped(HDROP h, UINT k, char *p, int size);
#include "mdrtf.h"
#include "statdata.h"
#include "fault.h"
#include "geom.h"
#include "command.h"
#include "star93.h"

/* the paper palette (the DOS edition's 12h one), by role */
const COLORREF PAL[NCOL] = {
    RGB(255, 255, 255), RGB(0, 0, 0), RGB(190, 190, 190), RGB(200, 0, 0), RGB(0, 70, 200), RGB(0, 130, 60),
    RGB(150, 0, 150), RGB(0, 0, 128), RGB(255, 255, 255), RGB(255, 255, 0), RGB(0, 160, 160), RGB(0, 120, 200),
    RGB(230, 130, 0), RGB(200, 0, 0), RGB(110, 110, 110), RGB(0, 0, 160),
    /* the layers' */ RGB(200, 0, 0), RGB(0, 70, 200), RGB(0, 130, 60), RGB(150, 0, 150), RGB(230, 130, 0), RGB(0, 160, 160), RGB(140, 80, 20), RGB(0, 0, 128),
    /* the kinematic analysis' */ RGB(0, 0, 0), RGB(0, 70, 200), RGB(0, 130, 60), RGB(110, 110, 110), RGB(200, 0, 0), RGB(230, 130, 0) };

/* the same roles in the sixteen colours a VGA card shows without dithering: a 16-colour display (Windows 3.1's own,
   and many a 1993 PC's) dithers a brush of any other colour into a speckle -- chosen per device, never on paper */
static const COLORREF PAL16[NCOL] = {
    RGB(255, 255, 255), RGB(0, 0, 0), RGB(192, 192, 192), RGB(255, 0, 0), RGB(0, 0, 255), RGB(0, 128, 0),
    RGB(128, 0, 128), RGB(0, 0, 128), RGB(255, 255, 255), RGB(255, 255, 0), RGB(0, 128, 128), RGB(0, 0, 255),
    RGB(128, 128, 0), RGB(255, 0, 0), RGB(128, 128, 128), RGB(0, 0, 128),
    RGB(255, 0, 0), RGB(0, 0, 255), RGB(0, 128, 0), RGB(128, 0, 128), RGB(128, 128, 0), RGB(0, 128, 128), RGB(128, 0, 0), RGB(0, 0, 128),
    RGB(0, 0, 0), RGB(0, 0, 255), RGB(0, 128, 0), RGB(128, 128, 128), RGB(255, 0, 0), RGB(128, 128, 0) };
/* high contrast on, the screen's: the paper, the ink, the grid and the dimmed lettering the system's colours (window,
   window text, grey text), the selection ring its highlight; the data's colours kept -- but on a dark paper each mixed
   half-way to white, so a dark blue pole is still seen on black. Printers, figures and the clipboard keep the paper */
static COLORREF PALHC[NCOL];
static const COLORREF *pal_hc(void)
{
    COLORREF bg = GetSysColor(COLOR_WINDOW);
    int k, dark = GetRValue(bg) * 3 + GetGValue(bg) * 6 + GetBValue(bg) < 1280;   /* (luma below a half: 10 * 128) */
    for (k = 0; k < NCOL; k++) {
        COLORREF c = PAL[k];
        PALHC[k] = dark ? RGB((GetRValue(c) + 255) / 2, (GetGValue(c) + 255) / 2, (GetBValue(c) + 255) / 2) : c;
    }
    PALHC[C_BG] = bg; PALHC[C_INK] = GetSysColor(COLOR_WINDOWTEXT);
    PALHC[C_GRID] = GetSysColor(COLOR_GRAYTEXT); PALHC[C_DIM] = GetSysColor(COLOR_GRAYTEXT);
    PALHC[C_HI] = GetSysColor(COLOR_HIGHLIGHT);
    PALHC[C_KFACE] = GetSysColor(COLOR_WINDOWTEXT);      /* (the slope face: drawn in ink) */
    return PALHC;
}
const COLORREF *pal_of(HDC dc)
{
    if (GetDeviceCaps(dc, TECHNOLOGY) != DT_RASDISPLAY) return PAL;
    if (app_high_contrast()) return pal_hc();
    return GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES) <= 4 ? PAL16 : PAL;
}

/* ---------------------------------------------------------------- the GDI canvas */
void g_line(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    gdi *g = (gdi *)c->ctx;
    SelectObject(g->dc, g->pen[col]);
    MoveToEx(g->dc, x0, y0, NULL);
    LineTo(g->dc, x1, y1);
    LineTo(g->dc, x1 + 1, y1);   /* LineTo leaves the last point out: the DOS lines include it */
}
void g_dline(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off)
{
    long dx = x1 - x0, dy = y1 - y0, len = (long)isqrt32((u32)(dx * dx + dy * dy)), t, t1;
    if (len == 0) { g_line(c, x0, y0, x1, y1, col); return; }
    for (t = 0; t < len; t += on + off) {
        t1 = t + on; if (t1 > len) t1 = len;
        g_line(c, (int)(x0 + dx * t / len), (int)(y0 + dy * t / len), (int)(x0 + dx * t1 / len), (int)(y0 + dy * t1 / len), col);
    }
}
void g_circle(canvas *c, int x, int y, int r, int col)
{
    gdi *g = (gdi *)c->ctx;
    SelectObject(g->dc, g->pen[col]);
    SelectObject(g->dc, GetStockObject(NULL_BRUSH));
    Ellipse(g->dc, x - r, y - r, x + r + 1, y + r + 1);
}
void g_fill(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    gdi *g = (gdi *)c->ctx;
    RECT rc;
    rc.left = x0; rc.top = y0; rc.right = x1 + 1; rc.bottom = y1 + 1;
    FillRect(g->dc, &rc, g->brush[col]);
}
void g_poly(canvas *c, const int *xy, int k, int col)
{
    gdi *g = (gdi *)c->ctx;
    POINT p[64];
    int i;
    if (k > 64) k = 64;
    for (i = 0; i < k; i++) { p[i].x = xy[2 * i]; p[i].y = xy[2 * i + 1]; }
    SelectObject(g->dc, g->pen[col]);
    SelectObject(g->dc, g->brush[col]);
    Polygon(g->dc, p, k);
}
void g_rect(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    gdi *g = (gdi *)c->ctx;
    SelectObject(g->dc, g->pen[col]);
    SelectObject(g->dc, GetStockObject(NULL_BRUSH));
    Rectangle(g->dc, x0, y0, x1 + 1, y1 + 1);
}
void g_text(canvas *c, int x, int y, const char *s, int col, int tall)
{
    gdi *g = (gdi *)c->ctx;
    (void)tall;
    SelectObject(g->dc, g->font);
    SetTextColor(g->dc, g->pal[col]);
    SetBkMode(g->dc, TRANSPARENT);
    if (g->meta) {                                      /* a metafile (WMF): its lettering is 8-bit -- the code page's */
        static int dx[256];
        char m[300];
        strncpy(m, s, sizeof m - 1); m[sizeof m - 1] = 0; ui_codepage(m);
        if (strlen(m) <= 256) {                         /* each character's advance with it: Word then sets the text as drawn */
            helv_advances(m, g->th, dx);
            ExtTextOutA(g->dc, x, y, 0, NULL, m, (UINT)strlen(m), dx);
        } else TextOutA(g->dc, x, y, m, (int)strlen(m));
        return;
    }
    s = ui_copy(s);                                     /* (3.1, 95: the code page's; NT: as it is -- UNI.C) */
    TextOut(g->dc, x, y, s, (int)strlen(s));
}
int g_twidth(canvas *c, const char *s)       /* Arial is proportional: measured, not counted */
{
    gdi *g = (gdi *)c->ctx;
    SIZE z;
    if (g->meta) { char m[300]; strncpy(m, s, sizeof m - 1); m[sizeof m - 1] = 0; ui_codepage(m); return (int)helv_advances(m, g->th, 0); }   /* (a metafile has no metrics: Arial's own widths, of its 8-bit text) */
    SelectObject(g->dc, g->font);
    s = ui_copy(s);                                     /* (measured as it is drawn) */
    return GetTextExtentPoint(g->dc, s, (int)strlen(s), &z) ? z.cx : c->cw * (int)strlen(s);
}
void g_clip(canvas *c, int cx, int cy, int r)
{
    gdi *g = (gdi *)c->ctx;
    HRGN rg;
    if (!g->clipping) return;
    if (r <= 0) { SelectClipRgn(g->dc, NULL); return; }
    rg = CreateEllipticRgn(cx - r, cy - r, cx + r + 1, cy + r + 1);
    SelectClipRgn(g->dc, rg);
    DeleteObject(rg);
}

void gdi_open(gdi *g, HDC dc, int u, int clipping)
{
    int k;
    g->dc = dc; g->clipping = clipping;
    g->meta = GetDeviceCaps(dc, TECHNOLOGY) == DT_METAFILE;
    g->pal = pal_of(dc);
    for (k = 0; k < NCOL; k++) { g->pen[k] = CreatePen(PS_SOLID, u > 1 ? u : 0, g->pal[k]); g->brush[k] = CreateSolidBrush(g->pal[k]); }
    g->th = GetDeviceCaps(dc, TECHNOLOGY) == DT_RASDISPLAY ? DPX(14) : 14 * u;   /* (the screen's by its DPI; paper's by u) */
    g->font = CreateFont(-g->th, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         app_quality(), VARIABLE_PITCH | FF_SWISS, "Arial");
}
void gdi_close(gdi *g)
{
    int k;
    SelectObject(g->dc, GetStockObject(BLACK_PEN));
    SelectObject(g->dc, GetStockObject(WHITE_BRUSH));
    SelectObject(g->dc, GetStockObject(SYSTEM_FONT));
    for (k = 0; k < NCOL; k++) { DeleteObject(g->pen[k]); DeleteObject(g->brush[k]); }
    DeleteObject(g->font);
}
