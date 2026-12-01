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

#define PRODUCT  "StarStereo 93"
#define EDITION  "StarStereo 93 for Windows 1.0"
#define BAR_H    (28 * KS)
#define STATUS_H DPX(22)

HINSTANCE hinst;
HWND frame;
int dpi = 96;
/* ClearType on NT 5.1 (XP) and later; elsewhere (3.1 + Win32s, 95, 98) the default -- an unknown quality there is
   left to chance */
int app_quality(void)
{
    DWORD v = GetVersion();
    int major = LOBYTE(LOWORD(v)), minor = HIBYTE(LOWORD(v));
    return !(v & 0x80000000UL) && (major > 5 || (major == 5 && minor >= 1)) ? 5 /* CLEARTYPE_QUALITY */ : DEFAULT_QUALITY;
}
static HWND bar, sbar, netwin, list, treewin;
static HMENU menu;
static char status_text[200], hover_text[200];
static int show_bar = 1, show_status = 1;
static char msg[160];

/* the paper palette (the DOS edition's 12h one), by role */
static const COLORREF PAL[NCOL] = {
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
static const COLORREF *pal_of(HDC dc)
{
    return GetDeviceCaps(dc, TECHNOLOGY) == DT_RASDISPLAY && GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES) <= 4 ? PAL16 : PAL;
}

/* ---------------------------------------------------------------- the GDI canvas */
typedef struct {
    HDC dc;
    HPEN pen[NCOL];
    HBRUSH brush[NCOL];
    HFONT font;
    int clipping;                /* 0 in a metafile: a region there is in the wrong units */
    int th;                      /* the text's height */
    int meta;                    /* drawing into a metafile: it can't measure text, so Arial's widths are given */
    const COLORREF *pal;         /* PAL, or PAL16 on a 16-colour display */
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
static void g_poly(canvas *c, const int *xy, int k, int col)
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
    SetTextColor(g->dc, g->pal[col]);
    SetBkMode(g->dc, TRANSPARENT);
    s = ui_copy(s);                                     /* (a name in UTF-8: the screen's code page) */
    if (g->meta && strlen(s) <= 256) {                  /* each character's advance with it: Word then sets the text as drawn */
        static int dx[256];
        helv_advances(s, g->th, dx);
        ExtTextOut(g->dc, x, y, 0, NULL, s, (int)strlen(s), dx);
        return;
    }
    TextOut(g->dc, x, y, s, (int)strlen(s));
}
static int g_twidth(canvas *c, const char *s)       /* Arial is proportional: measured, not counted */
{
    gdi *g = (gdi *)c->ctx;
    SIZE z;
    if (g->meta) return (int)helv_advances(ui_copy(s), g->th, 0);   /* (a metafile has no metrics: Arial's own widths) */
    SelectObject(g->dc, g->font);
    return GetTextExtentPoint(g->dc, s, (int)strlen(s), &z) ? z.cx : c->cw * (int)strlen(s);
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
    g->meta = GetDeviceCaps(dc, TECHNOLOGY) == DT_METAFILE;
    g->pal = pal_of(dc);
    for (k = 0; k < NCOL; k++) { g->pen[k] = CreatePen(PS_SOLID, u > 1 ? u : 0, g->pal[k]); g->brush[k] = CreateSolidBrush(g->pal[k]); }
    g->th = GetDeviceCaps(dc, TECHNOLOGY) == DT_RASDISPLAY ? DPX(14) : 14 * u;   /* (the screen's by its DPI; paper's by u) */
    g->font = CreateFont(-g->th, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         app_quality(), VARIABLE_PITCH | FF_SWISS, "Arial");
}
static void gdi_close(gdi *g)
{
    int k;
    SelectObject(g->dc, GetStockObject(BLACK_PEN));
    SelectObject(g->dc, GetStockObject(WHITE_BRUSH));
    SelectObject(g->dc, GetStockObject(SYSTEM_FONT));
    for (k = 0; k < NCOL; k++) { DeleteObject(g->pen[k]); DeleteObject(g->brush[k]); }
    DeleteObject(g->font);
}

/* ---------------------------------------------------------------- the picture: the net and its panel */
static canvas last;              /* where the net was last drawn on screen (for the mouse) */
static int net_tool = 0;         /* what a drag on the net does: 0 select (the lasso), 1 measure, 2 rotate (NET.H's meas) */
static int measuring = 0;        /* a measurement being dragged */
#define LIST_W DPX(190)          /* the layer list, left of the net */

/* the layer showing the active dataset: what the toolbar's toggles and the panel speak of */
static layer *cur(void) { int i = doc_layer_of(active); return i >= 0 ? &layers[i] : 0; }
static int circles_on(const layer *L) { return L->circles > 0 || (L->circles < 0 && nplanes && nplanes <= 60); }
void app_sync(int to_layer)
{
    layer *L = cur();
    if (!L) return;
    if (to_layer) {
        L->points = show_data; L->circles = show_gc == 2 || show_gc < 0 ? -1 : show_gc;
        L->contour = contour; L->stats = show_stats; L->faults = show_faults;
    } else {
        show_data = L->points; show_gc = L->circles < 0 ? (nplanes && nplanes <= 60 ? 2 : -1) : L->circles;
        contour = L->contour; show_stats = L->stats; show_faults = L->faults;
    }
}

static const char *base_name(void)
{
    const char *b = strrchr(fname, '\\'), *c = strrchr(fname, '/');
    if (c > b) b = c;
    return fname[0] ? (b ? b + 1 : fname) : active >= 0 && ds_name[active][0] ? ds_name[active] : "(untitled)";   /* (a made layer: its name) */
}

/* the panel's key and statistics: the active layer's */
static void prepare(void) { if (cur()) { contour = cur()->contour; show_stats = cur()->stats; } }
/* the net drawn smooth (smooth.c)? -1 by itself: where Windows is of the XP years or later; 0 / 1 as View says. Only on a
   screen of more than 256 colours, whatever is chosen */
static int smooth_lines = -1;
static int smooth_on(HDC dc)
{
    if (GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES) <= 8) return 0;
    return smooth_lines < 0 ? app_quality() != DEFAULT_QUALITY : smooth_lines;
}
/* the net and its panel in a rectangle, at u device units a "pixel" */
static void picture(HDC dc, const RECT *rc, int u, int clipping, canvas *out)
{
    gdi g;
    canvas c;
    gdi_open(&g, dc, u, clipping);
    c.ctx = &g;
    {   RECT all = *rc; FillRect(dc, &all, g.brush[C_BG]); }
    prepare();
    c.u = u; c.mini = 0; c.tall = 0; c.lh = g.th + 4 * u; c.cw = 8 * u;
    c.line = g_line; c.dline = g_dline; c.circle = g_circle; c.fill = g_fill; c.rect = g_rect; c.text = g_text; c.clip = g_clip; c.twidth = g_twidth; c.lineq = 0;
    c.poly = g_poly;
    net_figure(&c, rc->left, rc->top, rc->right - rc->left, rc->bottom - rc->top, base_name(), "File > Open (F2)");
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
    if (!ssd_path[0]) { sprintf(t, "%s - %s", PRODUCT, base_name()); ui_text(t); SetWindowText(frame, t); }   /* (a document: frame_title names it) */
}
static void list_fill(void);
static int net_dirty = 1;                /* the net's picture (kept in a bitmap) needs drawing again */
static void refresh(void)
{
    list_fill();
    table_refresh();
    net_dirty = 1;
    if (netwin) InvalidateRect(netwin, NULL, FALSE);
    if (bar) InvalidateRect(bar, NULL, FALSE);
    net_title();
    chart_sync();                                        /* (the charts' tabs follow the results) */
    lprops_sync();                                       /* (a layer gone: its properties window with it) */
}
static void set_status(const char *s) { strncpy(status_text, s, sizeof status_text - 1); ui_text(status_text); if (sbar) InvalidateRect(sbar, NULL, FALSE); }
/* app.h: what the table (table.c) needs from here */
void app_refresh(void) { refresh(); }
void app_tree_refresh(void) { list_fill(); }
void app_status(const char *s) { set_status(s); }
int measure = 0;
long t_net = 0;
void app_timing(void)
{
    char t[80];
    (void)t;
    if (sbar) InvalidateRect(sbar, NULL, FALSE);
}
const char *app_dataset_name(void) { return base_name(); }
const COLORREF *app_palette(HDC dc) { return pal_of(dc); }

/* ---------------------------------------------------------------- the layer list (left of the net) */
#define IDC_LIST 3001
static WNDPROC list_old;
static void layer_menu(HWND w, LPARAM lp);
static void group_menu(HWND w, LPARAM lp);
static void layer_props(void);

/* the list is the layer tree (DOC.H groups), top first: a row a group or a layer, indented by its depth. cur_group:
   the group whose row is the selection (-1: a layer's -- the active one's) */
#define MAXROW (MAXDS + MAXGRP + MAXRES)
static tree_row trow[MAXROW];                /* (isgroup: 0 a layer, 1 a group, 2 a result -- index: a result's) */
static int ntrow, cur_group = -1;
#define TREE_IN DPX(14)                  /* a level's indent */
static void list_fill(void)
{
    int i, sel = -1, li = doc_layer_of(active);
    if (!list) return;
    if (cur_group >= ngroups) cur_group = -1;
    {   /* the tree, with each layer's results under it (RESULT.H) -- and those of no dataset at the end */
        tree_row t[MAXDS + MAXGRP];
        int nt = doc_tree(t, MAXDS + MAXGRP), k, r;
        ntrow = 0;
        for (k = 0; k < nt && ntrow < MAXROW; k++) {
            trow[ntrow++] = t[k];
            if (t[k].isgroup) continue;
            for (r = 0; r < nres && ntrow < MAXROW; r++) if (results[r].ds == layers[t[k].index].ds) {
                trow[ntrow].isgroup = 2; trow[ntrow].index = r; trow[ntrow].depth = t[k].depth + 1; ntrow++;
            }
        }
        for (r = 0; r < nres && ntrow < MAXROW; r++) if (results[r].ds < 0 || results[r].ds >= ndocs) {
            trow[ntrow].isgroup = 2; trow[ntrow].index = r; trow[ntrow].depth = 0; ntrow++;
        }
    }
    SendMessage(list, WM_SETREDRAW, FALSE, 0);
    SendMessage(list, LB_RESETCONTENT, 0, 0);
    for (i = 0; i < ntrow; i++) {
        SendMessage(list, LB_ADDSTRING, 0, (LPARAM)(long)i);
        if (cur_group >= 0 ? trow[i].isgroup == 1 && trow[i].index == cur_group : !trow[i].isgroup && trow[i].index == li) sel = i;
    }
    SendMessage(list, LB_SETCURSEL, (WPARAM)sel, 0);
    SendMessage(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, NULL, TRUE);
}
/* a group's row: its +/- box (open or shut), its check (all / some / none of its layers shown: a cross, a grey
   square, nothing), its name in bold, how many layers it holds */
static void group_row(const DRAWITEMSTRUCT *di, int g, int x0, int sel)
{
    RECT r = di->rcItem, b;
    HDC dc = di->hDC;
    HPEN pen = CreatePen(PS_SOLID, 0, GetSysColor(COLOR_GRAYTEXT)), ink = CreatePen(PS_SOLID, 0, RGB(0, 0, 0)), old;
    HFONT f, of;
    HBRUSH br;
    char t[16];
    int cy = (r.top + r.bottom) / 2, st = doc_group_state(g), i, k = 0;
    b.left = x0 + DPX(3); b.top = cy - DPX(4); b.right = b.left + DPX(9); b.bottom = b.top + DPX(9);   /* +/- */
    FillRect(dc, &b, (HBRUSH)GetStockObject(WHITE_BRUSH));
    br = CreateSolidBrush(GetSysColor(COLOR_GRAYTEXT)); FrameRect(dc, &b, br); DeleteObject(br);
    old = (HPEN)SelectObject(dc, ink);
    MoveToEx(dc, b.left + 2, cy, NULL); LineTo(dc, b.right - 2, cy);
    if (!groups[g].open) { MoveToEx(dc, (b.left + b.right) / 2, b.top + 2, NULL); LineTo(dc, (b.left + b.right) / 2, b.bottom - 2); }
    b.left = x0 + DPX(17); b.top = cy - DPX(6); b.right = b.left + DPX(12); b.bottom = b.top + DPX(12);   /* the check */
    FillRect(dc, &b, (HBRUSH)GetStockObject(WHITE_BRUSH));
    FrameRect(dc, &b, (HBRUSH)GetStockObject(BLACK_BRUSH));
    if (st == 2) {
        MoveToEx(dc, b.left + 2, b.top + 2, NULL); LineTo(dc, b.right - 2, b.bottom - 2);
        MoveToEx(dc, b.right - 3, b.top + 2, NULL); LineTo(dc, b.left + 1, b.bottom - 2);
    } else if (st == 1) { RECT q = b; InflateRect(&q, -DPX(3), -DPX(3)); FillRect(dc, &q, (HBRUSH)GetStockObject(GRAY_BRUSH)); }
    SelectObject(dc, old); DeleteObject(pen); DeleteObject(ink);
    for (i = 0; i < nlayers; i++) if (doc_in_group(i, g)) k++;
    f = CreateFont(-DPX(12), 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face());
    of = (HFONT)SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(sel ? COLOR_HIGHLIGHTTEXT : st ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT));
    b = r; b.left = x0 + DPX(35); b.right -= DPX(4);
    sprintf(t, "%d", k);
    DrawText(dc, t, -1, &b, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    {   SIZE z; GetTextExtentPoint(dc, t, (int)strlen(t), &z); b.right -= z.cx + 6; }
    DrawText(dc, groups[g].name, -1, &b, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, of); DeleteObject(f);
    if (di->itemState & ODS_FOCUS) DrawFocusRect(dc, &r);
}
/* a result's row: a check if it can be drawn on the net (shown or not), its name, "stale" when its data changed since,
   an asterisk when it has notes */
static void result_row(const DRAWITEMSTRUCT *di, int ri, int x0, int sel)
{
    RECT r = di->rcItem, b;
    HDC dc = di->hDC;
    HFONT f, of;
    const result *R = &results[ri];
    int cy = (r.top + r.bottom) / 2, stale = res_stale(ri);
    if (R->pay) {
        b.left = x0 + DPX(5); b.top = cy - DPX(5); b.right = b.left + DPX(10); b.bottom = b.top + DPX(10);
        FillRect(dc, &b, (HBRUSH)GetStockObject(WHITE_BRUSH));
        FrameRect(dc, &b, (HBRUSH)GetStockObject(GRAY_BRUSH));
        if (R->shown) {
            HPEN pen = CreatePen(PS_SOLID, 0, RGB(0, 0, 0)), old = (HPEN)SelectObject(dc, pen);
            MoveToEx(dc, b.left + 2, b.top + 2, NULL); LineTo(dc, b.right - 2, b.bottom - 2);
            MoveToEx(dc, b.right - 3, b.top + 2, NULL); LineTo(dc, b.left + 1, b.bottom - 2);
            SelectObject(dc, old); DeleteObject(pen);
        }
    }
    f = CreateFont(-DPX(11), 0, 0, 0, FW_NORMAL, stale, 0, R->omit, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face());
    of = (HFONT)SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(sel ? COLOR_HIGHLIGHTTEXT : (R->pay && !R->shown) || stale ? COLOR_GRAYTEXT : COLOR_WINDOWTEXT));
    b = r; b.left = x0 + DPX(20); b.right -= DPX(4);
    if (stale) DrawText(dc, "stale", -1, &b, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    {   char t[56];
        sprintf(t, "%s%s", R->name, R->notes ? " *" : "");
        if (stale) b.right -= DPX(34);
        DrawText(dc, t, -1, &b, DT_LEFT | DT_VCENTER | DT_SINGLELINE); }
    SelectObject(dc, of); DeleteObject(f);
    if (di->itemState & ODS_FOCUS) DrawFocusRect(dc, &r);
}
static void result_menu(HWND w, LPARAM lp, int ri);
static void list_draw(const DRAWITEMSTRUCT *di)
{
    const layer *L;
    RECT r = di->rcItem, b;
    HDC dc = di->hDC;
    HBRUSH br;
    HPEN pen, old;
    HFONT f, of;
    char t[64];
    long pl, ln;
    int sel = (di->itemState & ODS_SELECTED) != 0, cy = (r.top + r.bottom) / 2, x0;
    if (di->itemID == (UINT)-1 || (int)di->itemID >= ntrow) return;
    x0 = r.left + trow[di->itemID].depth * TREE_IN;
    /* (a real brush: "COLOR_x + 1" passed as a brush works on 95 and NT, but on 3.1 only as a window class's) */
    br = CreateSolidBrush(GetSysColor(sel ? COLOR_HIGHLIGHT : COLOR_WINDOW)); FillRect(dc, &r, br); DeleteObject(br);
    if (trow[di->itemID].isgroup == 1) { group_row(di, trow[di->itemID].index, x0, sel); return; }
    if (trow[di->itemID].isgroup == 2) { result_row(di, trow[di->itemID].index, x0, sel); return; }
    L = &layers[trow[di->itemID].index];
    /* the checkbox: is it shown */
    b.left = x0 + DPX(5); b.top = cy - DPX(6); b.right = b.left + DPX(12); b.bottom = b.top + DPX(12);
    FillRect(dc, &b, (HBRUSH)GetStockObject(WHITE_BRUSH));
    FrameRect(dc, &b, (HBRUSH)GetStockObject(BLACK_BRUSH));
    if (L->visible) {
        pen = CreatePen(PS_SOLID, 0, RGB(0, 0, 0)); old = (HPEN)SelectObject(dc, pen);
        MoveToEx(dc, b.left + 2, b.top + 2, NULL); LineTo(dc, b.right - 2, b.bottom - 2);
        MoveToEx(dc, b.right - 3, b.top + 2, NULL); LineTo(dc, b.left + 1, b.bottom - 2);
        SelectObject(dc, old); DeleteObject(pen);
    }
    /* the swatch: its colour */
    b.left = x0 + DPX(23); b.right = b.left + DPX(12);
    br = CreateSolidBrush(pal_of(dc)[L->pcol]); FillRect(dc, &b, br); DeleteObject(br);
    FrameRect(dc, &b, (HBRUSH)GetStockObject(BLACK_BRUSH));
    /* the name, the count */
    f = CreateFont(-DPX(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face());
    of = (HFONT)SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(sel ? COLOR_HIGHLIGHTTEXT : (L->visible ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT)));
    b = r; b.left = x0 + DPX(41); b.right -= DPX(4);
    doc_count(L->ds, &pl, &ln);
    if (ln && pl) sprintf(t, "%ldP %ldL", pl, ln); else sprintf(t, "%ld", pl + ln);
    DrawText(dc, t, -1, &b, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    {   SIZE z;                                          /* the name stops short of the count */
        GetTextExtentPoint(dc, t, (int)strlen(t), &z);
        b.right -= z.cx + 6;
        DrawText(dc, ui_copy(ds_name[L->ds]), -1, &b, DT_LEFT | DT_VCENTER | DT_SINGLELINE); }
    SelectObject(dc, of); DeleteObject(f);
    if (di->itemState & ODS_FOCUS) DrawFocusRect(dc, &r);
}
/* the list's own mouse: the checkbox toggles, a right click opens the layer's menu (3.1 has no LB_ITEMFROMPOINT:
   the row is the item height into the list, from the top one) */
static LRESULT CALLBACK ListProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_LBUTTONDOWN || m == WM_RBUTTONDOWN) {
        int h = (int)SendMessage(w, LB_GETITEMHEIGHT, 0, 0), top = (int)SendMessage(w, LB_GETTOPINDEX, 0, 0);
        int i = top + (short)HIWORD(lp) / (h > 0 ? h : 1), x = (short)LOWORD(lp);
        if (i >= 0 && i < ntrow) {
            int x0 = trow[i].depth * TREE_IN;
            if (trow[i].isgroup == 2) {                  /* a result: its check shows or hides it; its menu */
                int ri = trow[i].index;
                if (m == WM_LBUTTONDOWN && results[ri].pay && x >= x0 && x < x0 + DPX(18)) {
                    if (results[ri].shown) results[ri].shown = 0;
                    else { results[ri].shown = 1; if (results[ri].kind == RK_KIN && !results[ri].mode) results[ri].mode = KM_PLANAR; }
                    refresh();
                    return 0;
                }
                if (m == WM_RBUTTONDOWN) { result_menu(w, lp, ri); return 0; }
            } else if (trow[i].isgroup) {
                int g = trow[i].index;
                if (m == WM_LBUTTONDOWN && x >= x0 && x < x0 + DPX(15)) { groups[g].open = !groups[g].open; list_fill(); return 0; }   /* +/- */
                if (m == WM_LBUTTONDOWN && x >= x0 + DPX(15) && x < x0 + DPX(32)) { doc_group_show(g, doc_group_state(g) != 2); refresh(); return 0; }
                if (m == WM_RBUTTONDOWN) { cur_group = g; list_fill(); group_menu(w, lp); return 0; }
            } else {
                int li = trow[i].index;
                if (m == WM_LBUTTONDOWN && x >= x0 && x < x0 + DPX(20)) { layers[li].visible = !layers[li].visible; refresh(); return 0; }
                if (m == WM_RBUTTONDOWN) { cur_group = -1; doc_select(layers[li].ds); refresh(); layer_menu(w, lp); return 0; }
            }
        }
    }
    return CallWindowProc(list_old, w, m, wp, lp);
}

/* a lasso drawn on the net: its corners (window pixels); a short drag or a click picks the nearest point instead */
#define LASSO 400
static int lx[LASSO], ly[LASSO], nlx, lassoing;
static void net_menu(HWND w, int x, int y);
static void sel_status(void);
static void lasso_to(HWND w, int x, int y)               /* a corner more, its segment drawn (XOR: erased by the repaint) */
{
    HDC dc;
    if (nlx && (lx[nlx - 1] - x) * (lx[nlx - 1] - x) + (ly[nlx - 1] - y) * (ly[nlx - 1] - y) < 9) return;
    if (nlx == LASSO) return;
    lx[nlx] = x; ly[nlx] = y; nlx++;
    if (nlx < 2) return;
    dc = GetDC(w);
    SetROP2(dc, R2_NOT);
    MoveToEx(dc, lx[nlx - 2], ly[nlx - 2], NULL); LineTo(dc, x, y);
    ReleaseDC(w, dc);
}

/* the measurement: what the keys held say it is (Shift a small circle on A-B, Ctrl one about A) */
static int meas_mode_of(WPARAM wp) { return (wp & MK_SHIFT) ? MS_DIAM : (wp & MK_CONTROL) ? MS_ABOUT : MS_GC; }
static void meas_clear(void)
{
    if (!meas.on) return;
    meas.on = 0; measuring = 0;
    if (netwin) InvalidateRect(netwin, NULL, FALSE);
    set_status("the measurement cleared");
}
/* the view turned (Rotate on the net): a drag turns the sphere about the net's centre, the point grabbed staying under
   the mouse (the turn taking where it was to where it is, added to the turn there was); the contours wait for the
   button to come up */
static int turning = 0;
static dvec turn_from, turn_was[3];
static int view_dir(int x, int y, dvec *d)               /* the direction under a point of the net, in the view's frame */
{
    int ok;
    st_hold = 1; ok = net_dir(&last, x, y, d); st_hold = 0;
    return ok;
}
static void turned_say(void)
{
    char t[80], a[16];
    dvec d;
    if (!st_turned) { set_status("the view: north up, the centre straight down"); return; }
    d.e = 0; d.n = 0; d.u = -FRAC_ONE;
    st_from_view(&d, &d); st_lower(&d); fatt(a, &d, 0);
    sprintf(t, "the view turned: its centre looks at %s (Home: north up again)", a);
    set_status(t);
}
static void view_changed(int quick)
{
    net_quick = quick;
    if (!quick) doc_counts_stale();                      /* (the contours counted again, in the view as it is now) */
    net_dirty = 1;
    if (netwin) InvalidateRect(netwin, NULL, FALSE);
}
static void view_reset(void)
{
    st_view_reset();
    view_changed(0);
    turned_say();
}
/* snapping: a measurement's end (or the direction to look down) pulled onto a datum drawn near the mouse -- a pole or a
   line of any shown layer whose points are on -- so the angle between two planes is theirs, not the hand's. The
   directions gathered when a drag starts (the layers can't change during it); Ctrl+Shift+M turns it off and on */
static int snap_on = 1;
#define SNAP_PX 8
static dvec *snap_d = 0;
static long snap_n = 0;
static void snap_gather(void)
{
    int keep = active, i;
    long k = 0, j;
    for (i = 0; i < nlayers; i++) if (layers[i].visible && layers[i].points) k += doc_count(layers[i].ds, 0, 0);
    free(snap_d); snap_d = 0; snap_n = 0;
    if (!snap_on || !k || !(snap_d = (dvec *)malloc((size_t)k * sizeof *snap_d))) return;
    for (i = 0; i < nlayers; i++) {
        if (!layers[i].visible || !layers[i].points) continue;
        doc_select(layers[i].ds);
        for (j = 0; j < nrows && snap_n < k; j++) if (data_valid(&rows[j])) snap_d[snap_n++] = rows[j].d;
    }
    doc_select(keep);
}
static int snap_to(int x, int y, dvec *d)                /* d: the direction under (x, y), or the datum drawn there */
{
    long i, best = -1, bd = (long)SNAP_PX * SNAP_PX + 1, e;
    int px, py;
    if (!net_dir(&last, x, y, d)) return -1;
    if (!snap_on) return 0;
    for (i = 0; i < snap_n; i++) {
        net_dot(&last, &snap_d[i], &px, &py);
        e = (long)(px - x) * (px - x) + (long)(py - y) * (py - y);
        if (e < bd) { bd = e; best = i; }
    }
    if (best < 0) return 0;
    if (st_dot(d, &snap_d[best]) < 0) { d->e = -snap_d[best].e; d->n = -snap_d[best].n; d->u = -snap_d[best].u; }
    else *d = snap_d[best];                              /* (the datum's end on the mouse's side) */
    return 1;
}
static int snapped_a, snapped_b;
static void snap_say(char *t)                            /* which ends were snapped, after the measurement's words */
{
    if (snapped_a && snapped_b) strcat(t, "  (both ends on data)");
    else if (snapped_a || snapped_b) strcat(t, snapped_a ? "  (A on a datum)" : "  (B on a datum)");
}
static void snap_toggle(void)
{
    snap_on = !snap_on;
    set_status(snap_on ? "the measurement snaps to the data near the mouse (Ctrl+Shift+M: not)"
                       : "the measurement goes where the mouse is, the data let be (Ctrl+Shift+M: snap again)");
}
/* the view turned to look down d: the turn taking where d is now to the centre, as a drag from it to there would */
static void look_down(const dvec *d)
{
    dvec v, down, ax;
    s32 ang;
    int i;
    char t[120], a[16];
    st_to_view(d, &v);
    if (v.u > 0) { v.e = -v.e; v.n = -v.n; v.u = -v.u; }  /* (an axis: the end in the lower half of the view) */
    down.e = 0; down.n = 0; down.u = -FRAC_ONE;
    if ((ang = geo_angle(&v, &down, 0)) > FIX(1) / 64) {
        dvec was[3];
        st_cross(&v, &down, &ax); st_unit(&ax);
        for (i = 0; i < 3; i++) was[i] = st_vc[i];
        for (i = 0; i < 3; i++) geo_rotate(&was[i], &ax, ang, &st_vc[i]);
        st_view_tidy();
        st_turned = 1;
    }
    view_changed(0);
    v = *d; st_lower(&v); fatt(a, &v, 0);
    sprintf(t, "looking down %s (Home: north up again)", a);
    set_status(t);
}
static void meas_overlay(HDC dc)                         /* the measurement over the net's picture, on the screen only */
{
    gdi g;
    canvas c = last;
    if (!meas.on || last.r <= 0) return;
    gdi_open(&g, dc, last.u, 1);
    c.ctx = &g;
    c.line = g_line; c.dline = g_dline; c.circle = g_circle; c.fill = g_fill; c.rect = g_rect; c.text = g_text; c.clip = g_clip; c.twidth = g_twidth; c.lineq = 0;
    c.poly = g_poly;
    meas_draw(&c);
    gdi_close(&g);
}
static void net_tool_set(int t)
{
    static const char *const SAY[3] = {
        "Select: drag a lasso round points, or click one (Shift adds, Ctrl takes away)",
        "Measure: drag from one direction to another (Shift: the small circle on them; Ctrl: about the first). Esc clears",
        "Rotate: drag the net to turn the view (the data stay as they are); Home puts north up again" };
    if (t == net_tool && t) t = 0;                       /* (Ctrl+M again: back to selecting) */
    meas.on = 0; measuring = 0;
    net_tool = t;
    if (netwin) InvalidateRect(netwin, NULL, FALSE);
    if (bar) InvalidateRect(bar, NULL, FALSE);
    set_status(SAY[t]);
}

static LRESULT CALLBACK NetProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_SETCURSOR:
        if (net_tool && LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursor(NULL, IDC_CROSS)); return TRUE; }
        break;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && turning) {                /* the drag let go: the view as it was before it */
            ReleaseCapture(); turning = 0;
            st_vc[0] = turn_was[0]; st_vc[1] = turn_was[1]; st_vc[2] = turn_was[2];
            view_changed(0); turned_say();
            return 0;
        }
        if (wp == VK_ESCAPE && meas.on) { if (measuring) ReleaseCapture(); meas_clear(); return 0; }
        if (wp == VK_HOME && st_turned) { view_reset(); return 0; }
        break;
    case WM_LBUTTONDOWN:
        SetFocus(w);
        if (net_tool == 2) {                             /* turning the view: from here */
            if (!view_dir((short)LOWORD(lp), (short)HIWORD(lp), &turn_from)) return 0;
            SetCapture(w);
            turn_was[0] = st_vc[0]; turn_was[1] = st_vc[1]; turn_was[2] = st_vc[2];
            turning = 1;
            return 0;
        }
        if (net_tool) {                                  /* measuring: A here, B where the mouse goes */
            dvec d;
            snap_gather();
            if ((snapped_a = snap_to((short)LOWORD(lp), (short)HIWORD(lp), &d)) < 0) return 0;
            snapped_b = snapped_a;
            SetCapture(w);
            meas.on = 1; meas.mode = meas_mode_of(wp); meas.a = meas.b = d;
            measuring = 1;
            InvalidateRect(w, NULL, FALSE);
            return 0;
        }
        SetCapture(w);
        lassoing = 1; nlx = 0;
        lasso_to(w, (short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_LBUTTONUP:
        if (turning) {
            ReleaseCapture();
            turning = 0;
            hover_text[0] = 0;
            view_changed(0);
            turned_say();
            return 0;
        }
        if (measuring) {
            char t[200];
            ReleaseCapture();
            measuring = 0;
            hover_text[0] = 0;
            free(snap_d); snap_d = 0; snap_n = 0;
            if (geo_angle(&meas.a, &meas.b, 0) < FIX(1) / 8) { meas_clear(); return 0; }   /* (a click, not a drag: cleared) */
            meas_describe(t);
            snap_say(t);
            set_status(t);
            if (net_tool == 1) con_print(t);             /* (the console's record keeps what was measured) */
            InvalidateRect(w, NULL, FALSE);
            return 0;
        }
        if (lassoing) {
            int mode = (wp & MK_SHIFT) ? SEL_ADD : (wp & MK_CONTROL) ? SEL_SUB : SEL_SET, i, x0 = 32767, x1 = -32767, y0 = 32767, y1 = -32767;
            ReleaseCapture();
            lassoing = 0;
            for (i = 0; i < nlx; i++) { if (lx[i] < x0) x0 = lx[i]; if (lx[i] > x1) x1 = lx[i]; if (ly[i] < y0) y0 = ly[i]; if (ly[i] > y1) y1 = ly[i]; }
            if (nlx < 3 || (x1 - x0 < 6 && y1 - y0 < 6)) sel_pick(&last, (short)LOWORD(lp), (short)HIWORD(lp), 6, mode == SEL_SET ? SEL_SET : mode);
            else sel_lasso(&last, lx, ly, nlx, mode);
            sel_status();
            refresh();
        }
        return 0;
    case WM_RBUTTONUP: net_menu(w, (short)LOWORD(lp), (short)HIWORD(lp)); return 0;
    case WM_PAINT: {
        /* the picture kept in a bitmap: drawn again only when the data, a setting or the size changed (net_dirty);
           otherwise a copy -- a tab brought forward, a window uncovered cost nothing on any machine */
        static HBITMAP cache = 0;
        static int cw = 0, ch = 0;
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps), mem;
        HBITMAP old;
        RECT rc;
        GetClientRect(w, &rc);
        mem = CreateCompatibleDC(dc);
        if (!cache || cw != rc.right || ch != rc.bottom) {
            if (cache) DeleteObject(cache);
            cw = rc.right; ch = rc.bottom;
            cache = CreateCompatibleBitmap(dc, cw > 0 ? cw : 1, ch > 0 ? ch : 1);
            net_dirty = 1;
        }
        old = (HBITMAP)SelectObject(mem, cache);
        if (net_dirty) {
            DWORD t0 = GetTickCount();
            prepare();
            fig_kind = 1;                                /* (the net only: the charts have tabs of their own) */
            if (!smooth_on(mem) || !smooth_picture(mem, &rc, KS, base_name(), "File > Open (F2)", PAL, &last)) picture(mem, &rc, KS, 1, &last);
            net_dirty = 0;
            if (measure) { t_net = (long)(GetTickCount() - t0); app_timing(); }
        }
        BitBlt(dc, 0, 0, cw, ch, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteDC(mem);
        meas_overlay(dc);                                /* (over the copy: a drag redraws only this) */
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: InvalidateRect(w, NULL, FALSE); break;
    case WM_MOUSEMOVE: {
        dvec d;
        char t1[16], t2[16];
        if (lassoing) lasso_to(w, (short)LOWORD(lp), (short)HIWORD(lp));
        if (turning) {
            dvec to, ax;
            s32 ang;
            int i;
            if (view_dir((short)LOWORD(lp), (short)HIWORD(lp), &to) && (ang = geo_angle(&turn_from, &to, 0)) > FIX(1) / 16) {
                st_cross(&turn_from, &to, &ax); st_unit(&ax);
                for (i = 0; i < 3; i++) geo_rotate(&turn_was[i], &ax, ang, &st_vc[i]);
                st_view_tidy();
                st_turned = 1;
                view_changed(1);
            }
            return 0;
        }
        if (measuring) {
            int s = snap_to((short)LOWORD(lp), (short)HIWORD(lp), &d);
            if (s >= 0) { meas.b = d; snapped_b = s; meas.mode = meas_mode_of(wp); }
            meas_describe(hover_text);
            snap_say(hover_text);
            if (sbar) InvalidateRect(sbar, NULL, FALSE);
            InvalidateRect(w, NULL, FALSE);
            return 0;
        }
        if (net_dir(&last, (short)LOWORD(lp), (short)HIWORD(lp), &d)) {
            fatt(t1, &d, 1); fatt(t2, &d, 0);
            sprintf(hover_text, "plane %s   pole %s   (as a line: %s)", t1, t2, t2);
        } else hover_text[0] = 0;
        if (sbar) InvalidateRect(sbar, NULL, FALSE);
        return 0;
    }
    case WM_DESTROY: netwin = 0; break;
    }
    return DefWindowProc(w, m, wp, lp);
}
/* ---------------------------------------------------------------- the layers' panel: the list, in a window of its own */
static LRESULT CALLBACK TreeProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CREATE:
        list = CreateWindow("LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT,
                            0, 0, 100, 100, w, (HMENU)IDC_LIST, hinst, NULL);
        list_old = (WNDPROC)SetWindowLong(list, GWL_WNDPROC, (LONG)ListProc);
        list_fill();
        break;
    case WM_SIZE: if (list) MoveWindow(list, 0, 0, LOWORD(lp), HIWORD(lp), TRUE); break;
    case WM_SETFOCUS: if (list) SetFocus(list); return 0;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = DPX(20); return TRUE;
    case WM_DRAWITEM: list_draw((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDC_LIST) {
            int sel = (int)SendMessage(list, LB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < ntrow && (HIWORD(wp) == LBN_SELCHANGE || HIWORD(wp) == LBN_DBLCLK)) {
                if (trow[sel].isgroup == 2) {            /* a result: selected, its properties; double-clicked, its account in its tab */
                    if (HIWORD(wp) == LBN_DBLCLK) text_open(trow[sel].index);
                    else {
                        HWND lb = (HWND)lp;
                        if ((!propswin || !IsWindowVisible(propswin)) && !work_small()) { props_open(); SetFocus(lb); }   /* (the panel shown, unless it would cover the list; the keys stay in it) */
                        props_show(trow[sel].index);
                    }
                    return 0;
                }
                if (trow[sel].isgroup) {                 /* a group: it's the selection; a double click opens or shuts it */
                    cur_group = trow[sel].index;
                    if (HIWORD(wp) == LBN_DBLCLK) groups[cur_group].open = !groups[cur_group].open;
                    list_fill();
                    return 0;
                }
                cur_group = -1;
                doc_select(layers[trow[sel].index].ds);
                refresh();
                if (HIWORD(wp) == LBN_DBLCLK) lprops_open(trow[sel].index);   /* (a double click: its own window, bound to it) */
                else props_show_layer();                 /* (selected: its properties in the panel, if the panel is up) */
            }
            return 0;
        }
        break;
    case WM_DESTROY: treewin = 0; list = 0; break;
    }
    return DefWindowProc(w, m, wp, lp);
}
/* the panels made (children of the workspace, for good) and known to it by their tabs */
static void make_panels(void)
{
    if (!treewin) { treewin = CreateWindow("StarStereoTree", NULL, WS_CHILD | WS_CLIPSIBLINGS | WS_BORDER, 0, 0, 0, 0, workwin, NULL, hinst, NULL); work_panel(TAB_TREE, treewin, "Layers", 0); }
    if (!netwin) { netwin = CreateWindow("StarStereoNet", "Net", WS_CHILD | WS_CLIPSIBLINGS | WS_BORDER, 0, 0, 0, 0, workwin, NULL, hinst, NULL); work_panel(TAB_NET, netwin, "Net", 0); }
    table_make();
    con_make();
    props_make();
}
static void open_net(void)
{
    make_panels();
    work_show(TAB_NET);
    net_title();
}

/* ---------------------------------------------------------------- our toolbar and status bar (3.1 lends none) */
typedef struct { int id; const char *tip; int glyph; } button;
enum { GL_OPEN, GL_PRINT, GL_COPY, GL_SCHMIDT, GL_WULFF, GL_POINTS, GL_CIRCLES, GL_KAMB, GL_PCT, GL_STATS, GL_SELECT, GL_MEASURE, GL_ROTATE, GL_GAP };
static const button BTN[] = {
    { IDM_OPEN, "Open a file (F2)", GL_OPEN }, { IDM_PRINT, "Print the net (Ctrl+P)", GL_PRINT }, { IDM_COPY, "Copy the net (Ctrl+C)", GL_COPY },
    { 0, 0, GL_GAP },
    { IDM_SCHMIDT, "Equal-area (Schmidt)", GL_SCHMIDT }, { IDM_WULFF, "Equal-angle (Wulff)", GL_WULFF },
    { 0, 0, GL_GAP },
    { IDM_POINTS, "Points (F4)", GL_POINTS }, { IDM_CIRCLES, "Great circles (F5)", GL_CIRCLES },
    { IDM_KAMB, "Kamb contours", GL_KAMB }, { IDM_PCT, "1% contours", GL_PCT }, { IDM_STATS, "Statistics (F7)", GL_STATS },
    { 0, 0, GL_GAP },
    { IDM_NSELECT, "Select on the net (a lasso)", GL_SELECT }, { IDM_NMEASURE, "Measure on the net (Ctrl+M)", GL_MEASURE },
    { IDM_NROTATE, "Rotate on the net (Ctrl+R)", GL_ROTATE },
};
#define NBTN (int)(sizeof BTN / sizeof BTN[0])
static int pressed = -1, hot = -1;

static int btn_x(int i) { int x = 4 * KS, k; for (k = 0; k < i; k++) x += (BTN[k].glyph == GL_GAP ? 8 : 25) * KS; return x; }
static int btn_at(int x, int y)
{
    int i;
    if (y < 3 * KS || y > 25 * KS) return -1;
    for (i = 0; i < NBTN; i++) if (BTN[i].glyph != GL_GAP && x >= btn_x(i) && x < btn_x(i) + 23 * KS) return i;
    return -1;
}
static int btn_down(int i)       /* shown pushed in: a toggle that is on */
{
    switch (BTN[i].id) {
    case IDM_NSELECT: return net_tool == 0;
    case IDM_NMEASURE: return net_tool == 1;
    case IDM_NROTATE: return net_tool == 2;
    case IDM_SCHMIDT: return proj == ST_EQUAL_AREA;
    case IDM_WULFF: return proj == ST_EQUAL_ANGLE;
    case IDM_POINTS: return cur() && cur()->points;
    case IDM_CIRCLES: return cur() && circles_on(cur());
    case IDM_KAMB: return cur() && cur()->contour == 1;
    case IDM_PCT: return cur() && cur()->contour == 2;
    case IDM_STATS: return cur() && cur()->stats;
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
    case GL_SELECT:                                  /* a lasso, its loop and its tail */
        SelectObject(dc, navy);
        Ellipse(dc, x + 1, y + 1, x + 15, y + 10);
        MoveToEx(dc, x + 5, y + 9, NULL); LineTo(dc, x + 4, y + 12); LineTo(dc, x + 6, y + 15); break;
    case GL_MEASURE:                                 /* the net, an arc from one point to another */
        Ellipse(dc, x + 1, y + 1, x + 15, y + 15);
        SelectObject(dc, red);
        Arc(dc, x + 3, y + 3, x + 17, y + 17, x + 12, y + 4, x + 4, y + 11);
        Rectangle(dc, x + 3, y + 10, x + 6, y + 13); Rectangle(dc, x + 10, y + 3, x + 13, y + 6); break;
    case GL_ROTATE:                                  /* a turn: three quarters of a circle, its arrowhead */
        SelectObject(dc, navy);
        Arc(dc, x + 2, y + 2, x + 15, y + 15, x + 8, y + 2, x + 15, y + 8);   /* (counter-clockwise: top, left, bottom, right) */
        MoveToEx(dc, x + 11, y + 7, NULL); LineTo(dc, x + 14, y + 4); LineTo(dc, x + 15, y + 8); break;
    }
    SelectObject(dc, old); SelectObject(dc, oldb);
    DeleteObject(ink); DeleteObject(navy); DeleteObject(red); DeleteObject(teal); DeleteObject(orange);
    DeleteObject(yellow); DeleteObject(white);
}
/* a glyph enlarged by a whole number (a high-DPI screen) with its background left out: drawn at 16 on magenta, a mask
   made of the magenta, then the two blits every Windows has (AND the mask, OR the glyph) -- for the themed bar, which
   isn't the grey the glyphs used to be drawn on */
static void glyph_over(HDC dc, int g, int x, int y)
{
    HDC mem = CreateCompatibleDC(dc), mk = CreateCompatibleDC(dc);
    HBITMAP bm = CreateCompatibleBitmap(dc, 16, 16), mono = CreateBitmap(16, 16, 1, 1, NULL);
    HBITMAP ob = (HBITMAP)SelectObject(mem, bm), om = (HBITMAP)SelectObject(mk, mono);
    HBRUSH key = CreateSolidBrush(RGB(255, 0, 255));
    RECT r;
    COLORREF tc, bc;
    r.left = r.top = 0; r.right = r.bottom = 16;
    FillRect(mem, &r, key);
    glyph(mem, g, 0, 0);
    SetBkColor(mem, RGB(255, 0, 255)); BitBlt(mk, 0, 0, 16, 16, mem, 0, 0, SRCCOPY);   /* the mask: 1 where magenta */
    SetBkColor(mem, RGB(0, 0, 0)); SetTextColor(mem, RGB(255, 255, 255)); BitBlt(mem, 0, 0, 16, 16, mk, 0, 0, SRCAND);
    tc = SetTextColor(dc, RGB(0, 0, 0)); bc = SetBkColor(dc, RGB(255, 255, 255));
    StretchBlt(dc, x, y, 16 * KS, 16 * KS, mk, 0, 0, 16, 16, SRCAND);
    StretchBlt(dc, x, y, 16 * KS, 16 * KS, mem, 0, 0, 16, 16, SRCPAINT);
    SetTextColor(dc, tc); SetBkColor(dc, bc);
    SelectObject(mem, ob); SelectObject(mk, om);
    DeleteObject(bm); DeleteObject(mono); DeleteObject(key); DeleteDC(mem); DeleteDC(mk);
}
static LRESULT CALLBACK BarProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT rc;
        int i, x, in;
        HANDLE th = app_theme_open(w, L"TOOLBAR"), mb = th ? app_theme_open(w, L"MENU") : NULL;
        GetClientRect(w, &rc);
        if (th) {                                        /* themed: one strip with the menu bar, flat buttons */
            if (!app_theme_draw(mb, dc, 7 /* MENU_BARBACKGROUND */, 1, &rc)) FillRect(dc, &rc, (HBRUSH)(COLOR_BTNFACE + 1));
            for (i = 0; i < NBTN; i++) {
                RECT b;
                int st;
                x = btn_x(i);
                if (BTN[i].glyph == GL_GAP) {
                    b.left = x + 2 * KS; b.right = x + 6 * KS; b.top = 4 * KS; b.bottom = 24 * KS;
                    app_theme_draw(th, dc, 5 /* TP_SEPARATOR */, 1, &b);
                    continue;
                }
                b.left = x; b.top = 3 * KS; b.right = x + 23 * KS; b.bottom = 25 * KS;
                st = btn_down(i) ? (i == hot ? 6 : 5) : (i == pressed && i == hot) ? 3 : i == hot ? 2 : 1;   /* (TS_ states) */
                if (st != 1) app_theme_draw(th, dc, 1 /* TP_BUTTON */, st, &b);
                if (KS == 1) glyph(dc, BTN[i].glyph, x + 3, 6); else glyph_over(dc, BTN[i].glyph, x + 3 * KS, 6 * KS);
            }
            app_theme_close(th); app_theme_close(mb);
            EndPaint(w, &ps);
            return 0;
        }
        FillRect(dc, &rc, (HBRUSH)GetStockObject(LTGRAY_BRUSH));
        bevel(dc, 0, 0, rc.right, rc.bottom, 0);
        for (i = 0; i < NBTN; i++) {
            if (BTN[i].glyph == GL_GAP) continue;
            x = btn_x(i);
            in = (i == pressed && i == hot) || btn_down(i);
            {   RECT b; b.left = x; b.top = 3 * KS; b.right = x + 23 * KS; b.bottom = 25 * KS;
                FillRect(dc, &b, (HBRUSH)GetStockObject(in && btn_down(i) ? WHITE_BRUSH : LTGRAY_BRUSH)); }
            bevel(dc, x, 3 * KS, x + 23 * KS, 25 * KS, in);
            if (KS == 1) glyph(dc, BTN[i].glyph, x + 3 + in, 6 + in);
            else {                                       /* a high-DPI screen: drawn at 16, enlarged by a whole number */
                HDC mem = CreateCompatibleDC(dc);
                HBITMAP bm = CreateCompatibleBitmap(dc, 16, 16), ob = (HBITMAP)SelectObject(mem, bm);
                RECT g16; g16.left = g16.top = 0; g16.right = g16.bottom = 16;
                FillRect(mem, &g16, (HBRUSH)GetStockObject(in && btn_down(i) ? WHITE_BRUSH : LTGRAY_BRUSH));
                glyph(mem, BTN[i].glyph, 0, 0);
                StretchBlt(dc, x + 3 * KS + in, 6 * KS + in, 16 * KS, 16 * KS, mem, 0, 0, 16, 16, SRCCOPY);
                SelectObject(mem, ob); DeleteObject(bm); DeleteDC(mem);
            }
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
        if (h != hot) { hot = h; InvalidateRect(w, NULL, FALSE); app_track_leave(w); }
        if (h >= 0 && BTN[h].tip) { strcpy(hover_text, BTN[h].tip); if (sbar) InvalidateRect(sbar, NULL, FALSE); }
        return 0;
    }
    case 0x02A3:                                         /* WM_MOUSELEAVE: the hover highlight goes out */
        if (pressed < 0 && hot >= 0) { hot = -1; InvalidateRect(w, NULL, FALSE); }
        return 0;
    case 0x031A:                                         /* WM_THEMECHANGED */
        InvalidateRect(w, NULL, TRUE);
        return 0;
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
    if (m == 0x031A) { InvalidateRect(w, NULL, TRUE); return 0; }   /* WM_THEMECHANGED */
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT rc, in;
        HFONT f = CreateFont(-DPX(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face()), old;
        HANDLE th = app_theme_open(w, L"STATUS");
        GetClientRect(w, &rc);
        in.left = 3; in.top = 3; in.right = rc.right - 3; in.bottom = rc.bottom - 2;
        if (th) {                                        /* themed: the system's status bar, no bevel */
            if (!app_theme_draw(th, dc, 0, 0, &rc)) FillRect(dc, &rc, (HBRUSH)(COLOR_BTNFACE + 1));
            app_theme_close(th);
        } else {
            FillRect(dc, &rc, (HBRUSH)GetStockObject(LTGRAY_BRUSH));
            bevel(dc, in.left, in.top, in.right, in.bottom, 1);
        }
        old = (HFONT)SelectObject(dc, f);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, th ? GetSysColor(COLOR_BTNTEXT) : RGB(0, 0, 0));
        in.left += 6; in.top += 1;
        DrawText(dc, hover_text[0] ? hover_text : status_text, -1, &in, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (measure) {                                   /* (/M: the times kept at the right, nothing writes over them) */
            char t[64];
            sprintf(t, "layout %ld ms  net %ld ms", t_layout, t_net);
            DrawText(dc, t, -1, &in, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
        SelectObject(dc, old); DeleteObject(f);
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProc(w, m, wp, lp);
}

/* ---------------------------------------------------------------- the commands */
/* a file as a new layer on top (fresh: a new document first) */
/* ---- the document: open, save, the files opened last ---- */
static int is_ssd(const char *p) { const char *d = strrchr(p, '.'); return d && lower_eq(d, ".ssd"); }
static void frame_title(void)
{
    char t[300];
    const char *b = strrchr(ssd_path, '\\');
    if (ssd_path[0]) sprintf(t, "%s - %s", PRODUCT, b ? b + 1 : ssd_path); else strcpy(t, PRODUCT);
    ui_text(t);
    SetWindowText(frame, t);
}
/* the recent files, before Exit in the File menu: "&1 FIELD94.DAT" ... and a separator */
static int recent_shown = 0;
static void recent_menu(void)
{
    HMENU f = GetSubMenu(menu, 0);
    char p[260], t[300];
    int k;
    const char *b;
    for (k = 0; k < NRECENT; k++) DeleteMenu(f, IDM_RECENT0 + k, MF_BYCOMMAND);
    if (recent_shown) DeleteMenu(f, GetMenuItemCount(f) - 2, MF_BYPOSITION);   /* (our separator, just before Exit) */
    recent_shown = 0;
    for (k = 0; k < NRECENT; k++) {
        ini_recent(k, p, sizeof p);
        if (!p[0]) continue;
        b = strrchr(p, '\\');
        sprintf(t, "&%d %s", k + 1, b ? b + 1 : p);
        ui_text(t);
        InsertMenu(f, IDM_EXIT, MF_BYCOMMAND | MF_STRING, IDM_RECENT0 + k, t);
        recent_shown = 1;
    }
    if (recent_shown) InsertMenu(f, IDM_EXIT, MF_BYCOMMAND | MF_SEPARATOR, 0, NULL);
}
int app_save_doc(const char *p, char *m)                /* the console's "save X.SSD" (or "save", a document open) */
{
    int ok;
    if (!nlayers) { strcpy(m, "nothing to save"); return 0; }
    ok = ssd_save(p, m);
    if (ok) { ini_recent_add(p); recent_menu(); frame_title(); }
    return ok;
}
static int save_doc(int as)
{
    OPENFILENAME of;
    char p[260];
    int ok;
    if (!nlayers) { set_status("nothing to save"); return 1; }
    strcpy(p, ssd_path[0] && !as ? ssd_path : ssd_path[0] ? ssd_path : "FIELD.SSD");
    if (as || !ssd_path[0]) {
        memset(&of, 0, sizeof of);
        of.lStructSize = sizeof of; of.hwndOwner = frame;
        of.lpstrFilter = "StarStereo documents (*.ssd)\0*.ssd\0";
        of.lpstrFile = p; of.nMaxFile = sizeof p; of.lpstrDefExt = "ssd";
        of.lpstrTitle = "Save the document";
        of.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
        if (!file_dialog(&of, 1)) return 0;
        if (!is_ssd(p)) strcat(p, ".ssd");
    }
    ok = ssd_save(p, msg);
    set_status(msg);
    if (ok) { ini_recent_add(p); recent_menu(); frame_title(); }
    refresh();
    return ok;
}
static void save_csv(void)
{
    OPENFILENAME of;
    char p[260];
    if (!nlayers) { set_status("nothing to save"); return; }
    strcpy(p, fname[0] ? fname : "DATA.CSV");
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Field-log CSV (*.csv)\0*.csv\0CSV for Excel, Brazil/Europe (; and decimal commas)\0*.csv\0";
    of.lpstrFile = p; of.nMaxFile = sizeof p; of.lpstrDefExt = "csv";
    of.lpstrTitle = "Save the data (the active layer's) as CSV";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    if (!file_dialog(&of, 1)) return;
    if (of.nFilterIndex == 2) data_save_eu(p, msg); else data_save(p, msg);
    set_status(msg);
    refresh();
}
/* unsaved changes: saved, dropped or kept (0: the user cancelled) */
static int keep_changes(void)
{
    int r;
    if (!doc_changed()) return 1;
    if (con_live_running()) {                            /* a program driving this window: your changes aren't its to drop */
        set_status("the document has changes not saved: save them first (or close it yourself)");
        return 0;
    }
    if (con_piping()) return 1;                          /* (a pipe: no one to ask -- its own save is the way) */
    r = MessageBox(frame, "Save the changes to the document?", PRODUCT, MB_YESNOCANCEL | MB_ICONQUESTION);
    return r == IDCANCEL ? 0 : r == IDYES ? save_doc(0) : 1;
}

/* the columns, when StarStereo can't tell them: chosen in a dialog from the file's header */
static char map_names[MAXCOL + 8][CNAME];
static int map_n, map_cols[6], map_num[MAXCOL + 8], map_nn;   /* (map_num: the columns holding numbers, map_nn of them read) */
static BOOL CALLBACK MapDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    static const int ids[4] = { IDC_MDIR, IDC_MDIP, IDC_MTYPE, IDC_MLABEL };
    int k, c;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        for (c = 0; c < 4; c++) {
            if (c >= 2) SendDlgItemMessage(d, ids[c], CB_ADDSTRING, 0, (LPARAM)"(none)");
            for (k = 0; k < map_n; k++) SendDlgItemMessage(d, ids[c], CB_ADDSTRING, 0, (LPARAM)ui_copy(map_names[k]));
        }
        {   /* the first guess: the first two columns holding numbers (else the first two) */
            int a = -1, b = -1;
            for (k = 0; k < map_n && k < map_nn; k++) if (map_num[k]) { if (a < 0) a = k; else if (b < 0) b = k; }
            if (a < 0 || b < 0) { a = 0; b = map_n > 1; }
            SendDlgItemMessage(d, IDC_MDIR, CB_SETCURSEL, (WPARAM)a, 0);
            SendDlgItemMessage(d, IDC_MDIP, CB_SETCURSEL, (WPARAM)b, 0);
            SendDlgItemMessage(d, IDC_MTYPE, CB_SETCURSEL, 0, 0);
            SendDlgItemMessage(d, IDC_MLABEL, CB_SETCURSEL, 0, 0);
        }
        CheckRadioButton(d, IDC_MDD, IDC_MSTRIKE, IDC_MDD);
        CheckRadioButton(d, IDC_MPLANES, IDC_MLINES, IDC_MPLANES);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            for (c = 0; c < 4; c++) map_cols[c] = (int)SendDlgItemMessage(d, ids[c], CB_GETCURSEL, 0, 0) - (c >= 2);
            map_cols[4] = IsDlgButtonChecked(d, IDC_MSTRIKE) == BST_CHECKED;
            map_cols[5] = IsDlgButtonChecked(d, IDC_MLINES) == BST_CHECKED;
            if (map_cols[0] == map_cols[1]) { MessageBox(d, "The direction and the dip can't be the same column.", "Which Columns?", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
/* Analysis > Oriented core: the active dataset's alpha/beta(/gamma) made planes (or lines) on a new layer */
static oc_spec core_sp;
static char sv_name[64];
static int col_like(const char *const *names)            /* the first of the active dataset's columns so named */
{
    int c;
    for (; *names; names++) for (c = 0; c < ncols; c++) if (lower_eq(cols[c].name, *names)) return c;
    return -1;
}
static void core_combo(HWND d, int id, int none, int sel)
{
    int c;
    SendDlgItemMessage(d, id, CB_RESETCONTENT, 0, 0);
    if (none) SendDlgItemMessage(d, id, CB_ADDSTRING, 0, (LPARAM)"(none)");
    for (c = 0; c < ncols; c++) SendDlgItemMessage(d, id, CB_ADDSTRING, 0, (LPARAM)cols[c].name);
    SendDlgItemMessage(d, id, CB_SETCURSEL, (WPARAM)(sel < 0 ? 0 : sel + none), 0);
}
static int core_col(HWND d, int id, int none) { return (int)SendDlgItemMessage(d, id, CB_GETCURSEL, 0, 0) - none; }
static void core_svinfo(HWND d)
{
    char t[100];
    if (sv_stations()) sprintf(t, "%.24s: %ld stations, %d holes", sv_name, sv_stations(), sv_holes()); else strcpy(t, "(none loaded)");
    SetDlgItemText(d, IDC_CSVINFO, t);
}
static BOOL CALLBACK CoreDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    static const char *const A[] = { "alpha", "a", 0 }, *const B[] = { "beta", "b", 0 }, *const G_[] = { "gamma", "g", 0 },
        *const HO[] = { "hole", "holeid", "hole_id", "bhid", "dhid", "borehole", 0 }, *const DE[] = { "depth", "from", "at", "md", 0 },
        *const HA[] = { "hole azimuth", "hole_azimuth", "hole azi", "azimuth", "azi", 0 }, *const HD[] = { "hole dip", "hole_dip", "hole plunge", "dip", "inclination", "plunge", 0 };
    char t[32];
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        core_combo(d, IDC_CALPHA, 0, col_like(A)); core_combo(d, IDC_CBETA, 0, col_like(B)); core_combo(d, IDC_CGAMMA, 1, col_like(G_));
        core_combo(d, IDC_CHAZI, 0, col_like(HA)); core_combo(d, IDC_CHDIP, 0, col_like(HD));
        core_combo(d, IDC_CHOLE, 0, col_like(HO)); core_combo(d, IDC_CDEPTH, 0, col_like(DE));
        CheckRadioButton(d, IDC_CBOH, IDC_CTOH, core_sp.ref == OC_TOP ? IDC_CTOH : IDC_CBOH);
        CheckRadioButton(d, IDC_CPLANES, IDC_CLINES, IDC_CPLANES);
        if (!core_sp.plunge && !core_sp.azi) core_sp.plunge = FIX(60);
        fval(t, core_sp.azi); SetDlgItemText(d, IDC_CAZI, t);
        fval(t, core_sp.plunge); SetDlgItemText(d, IDC_CPL, t);
        CheckRadioButton(d, IDC_CSTRAIGHT, IDC_CSURVEY, sv_stations() && col_like(HO) >= 0 ? IDC_CSURVEY : col_like(HA) >= 0 && col_like(HD) >= 0 ? IDC_CCOLS : IDC_CSTRAIGHT);
        core_svinfo(d);
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_CSVFILE: {
            OPENFILENAME of;
            char p[260] = "", msg2[120];
            memset(&of, 0, sizeof of);
            of.lStructSize = sizeof of; of.hwndOwner = d;
            of.lpstrFilter = "Surveys (*.csv;*.txt;*.dat)\0*.csv;*.txt;*.dat\0All files (*.*)\0*.*\0";
            of.lpstrFile = p; of.nMaxFile = sizeof p; of.lpstrTitle = "A downhole survey: hole, depth, azimuth, dip";
            of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
            if (!file_dialog(&of, 0)) return TRUE;
            if (!sv_load(p, msg2)) { MessageBox(d, msg2, "Oriented Core", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            {   const char *b = strrchr(p, '\\'); strncpy(sv_name, b ? b + 1 : p, sizeof sv_name - 1); sv_name[sizeof sv_name - 1] = 0; }
            core_svinfo(d);
            CheckRadioButton(d, IDC_CSTRAIGHT, IDC_CSURVEY, IDC_CSURVEY);
            return TRUE;
        }
        case IDOK:
            memset(&core_sp, 0, sizeof core_sp);
            core_sp.alpha = core_col(d, IDC_CALPHA, 0); core_sp.beta = core_col(d, IDC_CBETA, 0); core_sp.gamma = core_col(d, IDC_CGAMMA, 1);
            core_sp.ref = IsDlgButtonChecked(d, IDC_CTOH) == BST_CHECKED ? OC_TOP : OC_BOTTOM;
            core_sp.lines = IsDlgButtonChecked(d, IDC_CLINES) == BST_CHECKED;
            core_sp.src = IsDlgButtonChecked(d, IDC_CSURVEY) == BST_CHECKED ? OC_SURVEY : IsDlgButtonChecked(d, IDC_CCOLS) == BST_CHECKED ? OC_COLS : OC_CONST;
            core_sp.hazi = core_col(d, IDC_CHAZI, 0); core_sp.hdip = core_col(d, IDC_CHDIP, 0);
            core_sp.hole = core_col(d, IDC_CHOLE, 0); core_sp.depth = core_col(d, IDC_CDEPTH, 0);
            GetDlgItemText(d, IDC_CAZI, t, sizeof t); if (!st_parse_deg(t, &core_sp.azi)) core_sp.azi = 0;
            GetDlgItemText(d, IDC_CPL, t, sizeof t); if (!st_parse_deg(t, &core_sp.plunge)) core_sp.plunge = FIX(90);
            if (core_sp.alpha == core_sp.beta) { MessageBox(d, "Alpha and beta can't be the same column.", "Oriented Core", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            if (core_sp.lines && core_sp.gamma < 0) { MessageBox(d, "Lines need a gamma column.", "Oriented Core", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            if (core_sp.src == OC_SURVEY && !sv_stations()) { MessageBox(d, "Load a survey first (Survey file...).", "Oriented Core", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            EndDialog(d, 1);
            return TRUE;
        case IDCANCEL: EndDialog(d, 0); return TRUE;
        }
        break;
    }
    return FALSE;
}
static void do_core_go(void);
static void do_core(void)
{
    if (active < 0 || !ncols) { set_status("Oriented core works on a core log: a dataset with alpha and beta columns"); return; }
    tool_open(T_CORE);
}
static void do_core_go(void)
{
    char name[40], t[200];
    if (active < 0 || !ncols) { set_status("Oriented core works on a core log: a dataset with alpha and beta columns"); return; }
    sprintf(name, "%.20s (%s)", ds_name[active], core_sp.lines ? "lines" : "planes");
    oc_to_layer(&core_sp, name, t);
    refresh();                                           /* (the new layer in the tree and on the net) */
    set_status(t);
}

/* a file into the document: an .SSD in its place (fresh or not); data as a new layer (fresh: a new document first) */
static int load(const char *p, int fresh)
{
    int ok = 1;
    if (is_ssd(p)) {
        if (ssd_load(p, msg)) { ini_recent_add(p); recent_menu(); } else ok = 0;
        set_status(msg);
    } else {
        if (fresh) { doc_clear(); ssd_path[0] = 0; }
        if (doc_add(p, -1, msg)) {
            ini_recent_add(p); recent_menu();
            if (!nplanes && !nlines && skipped && (map_n = data_header(p, map_names, MAXCOL + 8)) >= 2 &&
                ((map_nn = data_first_numbers(p, map_num, MAXCOL + 8)) >= 0) && !con_piping() &&
                app_dialog(IDD_MAP, (DLGPROC)MapDlg) == 1) {
                doc_remove(doc_layer_of(active));        /* the empty try, out: read again by the chosen columns */
                doc_add_map(p, -1, map_cols, msg);
            }
            if (!nplanes && !nlines && nrows) set_status(msg);    /* (a core log: it says so) */
            else { sprintf(status_text, "%s: %ld planes, %ld lines", base_name(), nplanes, nlines); set_status(status_text); }
        } else { set_status(msg); ok = 0; }
    }
    frame_title();
    open_net();
    refresh();
    return ok;
}
int app_open(const char *p) { return keep_changes() && load(p, 1); }
/* Edit > Paste as a new layer: what a spreadsheet copied (tab-separated, a header or not) read as a file is -- the
   columns found by their names or asked for, decimal commas and all -- through a file in the temporary folder,
   PASTED1.CSV and on, which names the layer */
static void paste_layer(void)
{
    static int n = 0;
    char dir[MAX_PATH], path[MAX_PATH + 16], *text = clip_text();
    FILE *f;
    if (!text || !*text) { free(text); set_status("the clipboard has no text to paste"); return; }
    if (!GetTempPath(sizeof dir, dir)) strcpy(dir, ".\\");
    sprintf(path, "%sPASTED%d.CSV", dir, ++n);
    if (!(f = fopen(path, "wb"))) { free(text); set_status("couldn't paste: the temporary folder can't be written"); return; }
    fputs(text, f);
    if (text[strlen(text) - 1] != '\n') fputc('\n', f);
    fclose(f);
    free(text);
    load(path, 0);
}
const char *app_status_text(void) { return status_text; }
static void pick_file(int fresh)
{
    OPENFILENAME of;
    char p[260] = "";
    if (fresh && !keep_changes()) return;
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "StarStereo documents and measurements\0*.ssd;*.csv;*.dat;*.txt\0StarStereo documents (*.ssd)\0*.ssd\0Measurements (*.csv;*.dat;*.txt)\0*.csv;*.dat;*.txt\0All files (*.*)\0*.*\0";
    of.lpstrFile = p; of.nMaxFile = sizeof p;
    of.lpstrTitle = fresh ? "Open a document or a file of measurements" : "Add data as a layer";
    of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    if (file_dialog(&of, 0)) {
        if (fresh) { char t[300]; sprintf(t, "open \"%.280s\"", p); con_echo(t); }
        load(p, fresh);
    }
}
static void do_open(void) { pick_file(1); }

/* ---- a layer's menu (the list's right click) and its properties ---- */
static void layer_menu(HWND w, LPARAM lp)
{
    HMENU m = CreatePopupMenu();
    POINT pt;
    layer *L = cur();
    int li = doc_layer_of(active);
    if (!m || !L) return;
    AppendMenu(m, MF_STRING, IDM_LPROPWIN, "&Properties...");
    AppendMenu(m, MF_STRING | (L->visible ? MF_CHECKED : 0), IDM_LVIS, "&Shown");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(m, MF_STRING | (li < nlayers - 1 ? 0 : MF_GRAYED), IDM_LUP, "Move &up");
    AppendMenu(m, MF_STRING | (li > 0 ? 0 : MF_GRAYED), IDM_LDOWN, "Move &down");
    AppendMenu(m, MF_STRING | (ngroups < MAXGRP ? 0 : MF_GRAYED), IDM_LGROUP, "New &group with this layer");
    AppendMenu(m, MF_STRING | (L->group >= 0 ? 0 : MF_GRAYED), IDM_LOUT, "Ou&t of its group");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(m, MF_STRING, IDM_LREMOVE, "&Remove");
    pt.x = (short)LOWORD(lp); pt.y = (short)HIWORD(lp);
    ClientToScreen(w, &pt);
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, frame, NULL);   /* (the commands go to the frame) */
    DestroyMenu(m);
}
/* a result's row, right-clicked: its account, shown on the net or not, notes, gone */
static int menu_res = -1;
static void result_menu(HWND w, LPARAM lp, int ri)
{
    HMENU m = CreatePopupMenu();
    POINT pt;
    menu_res = ri;
    AppendMenu(m, MF_STRING, IDM_RACCOUNT, "Show the &account");
    if (results[ri].pay) AppendMenu(m, MF_STRING | (results[ri].shown ? MF_CHECKED : 0), IDM_RSHOW, "&Drawn on the net");
    AppendMenu(m, MF_STRING, IDM_RNOTES, "&Notes...");
    AppendMenu(m, MF_STRING | (results[ri].omit ? 0 : MF_CHECKED) | (results[ri].text ? 0 : MF_GRAYED), IDM_RREPORT, "In the &report");
    AppendMenu(m, MF_SEPARATOR, 0, 0);
    AppendMenu(m, MF_STRING, IDM_RREMOVE, "&Remove");
    pt.x = (short)LOWORD(lp); pt.y = (short)HIWORD(lp); ClientToScreen(w, &pt);
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, frame, NULL);   /* (its choice: WM_COMMAND to the frame) */
    DestroyMenu(m);
}
static void result_command(int id)
{
    int ri = menu_res;
    if (ri < 0 && id == IDM_RACCOUNT) ri = res_made;     /* (no row asked about -- a script, a key: the account of the latest made) */
    if (ri < 0 || ri >= nres) return;
    if (id == IDM_RSHOW || id == IDM_RREMOVE) {
        char t[40];
        sprintf(t, "result %d %s", ri + 1, id == IDM_RREMOVE ? "remove" : results[ri].shown ? "hide" : "show");
        con_echo(t);
    }
    if (id == IDM_RREPORT) {                             /* in the report written, or left out of it */
        char t[40];
        results[ri].omit = !results[ri].omit; changed = 1;
        sprintf(t, "result %d report %s", ri + 1, results[ri].omit ? "off" : "on"); con_echo(t);
        list_fill(); props_news(1, results[ri].uid);
    }
    if (id == IDM_RACCOUNT) text_open(ri);
    else if (id == IDM_RSHOW) {
        if (results[ri].shown) results[ri].shown = 0;
        else results[ri].shown = 1;
        refresh();
    } else if (id == IDM_RNOTES) props_notes(ri);       /* (in the Properties panel: no dialog) */
    else if (id == IDM_RREMOVE) { res_remove(ri); refresh(); }
    menu_res = -1;
}
static void group_menu(HWND w, LPARAM lp)                /* a group's row, right-clicked */
{
    HMENU m = CreatePopupMenu();
    POINT pt;
    int st;
    if (!m || cur_group < 0) return;
    st = doc_group_state(cur_group);
    AppendMenu(m, MF_STRING, IDM_GRENAME, "Re&name...");
    AppendMenu(m, MF_STRING, IDM_GUNGROUP, "&Ungroup (its layers up a level)");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(m, MF_STRING | (st == 2 ? MF_GRAYED : 0), IDM_GSHOW, "&Show all");
    AppendMenu(m, MF_STRING | (st == 0 ? MF_GRAYED : 0), IDM_GHIDE, "&Hide all");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(m, MF_STRING, IDM_LUP, "Move u&p");
    AppendMenu(m, MF_STRING, IDM_LDOWN, "Move &down");
    pt.x = (short)LOWORD(lp); pt.y = (short)HIWORD(lp);
    ClientToScreen(w, &pt);
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, frame, NULL);
    DestroyMenu(m);
}
static BOOL CALLBACK GroupDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    (void)lp;
    if (cur_group < 0) { if (m == WM_INITDIALOG) EndDialog(d, 0); return FALSE; }
    switch (m) {
    case WM_INITDIALOG:
        SetDlgItemText(d, IDC_NAME, groups[cur_group].name);
        SendDlgItemMessage(d, IDC_NAME, EM_LIMITTEXT, sizeof groups[cur_group].name - 1, 0);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) { char t[32]; GetDlgItemText(d, IDC_NAME, t, sizeof t); if (t[0]) strcpy(groups[cur_group].name, t); EndDialog(d, 1); return TRUE; }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
    }
    return FALSE;
}
static const char *const COLOURS[8] = { "Red", "Blue", "Green", "Magenta", "Orange", "Teal", "Brown", "Navy" };
/* the layer a properties form is about: a bound one's (its uid, given at its making and kept in it), else the current */
static layer *form_layer(HWND d, UINT m, LPARAM lp)
{
    int uid, li;
    if (m == WM_INITDIALOG) SetWindowLong(d, DWL_USER, (LONG)lp);
    uid = (int)GetWindowLong(d, DWL_USER);
    if (!uid) return cur();
    return (li = doc_layer_by_uid(uid)) >= 0 ? &layers[li] : 0;
}
static BOOL CALLBACK LayerDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    layer *L = form_layer(d, m, lp);
    int k;
    if ((m == WM_CTLCOLORDLG || m == WM_CTLCOLORSTATIC || m == WM_CTLCOLORBTN) && (GetWindowLong(d, GWL_STYLE) & WS_CHILD))
        return (BOOL)SendMessage(GetParent(d), m, wp, lp);   /* (the Properties panel's form: the panel's colours) */
    if (!L) { if (m == WM_INITDIALOG) EndDialog(d, 0); return FALSE; }
    switch (m) {
    case WM_INITDIALOG:
        SetDlgItemText(d, IDC_NAME, ui_copy(ds_name[L->ds]));
        for (k = 0; k < 8; k++) SendDlgItemMessage(d, IDC_COLOUR, CB_ADDSTRING, 0, (LPARAM)COLOURS[k]);
        SendDlgItemMessage(d, IDC_COLOUR, CB_SETCURSEL, (WPARAM)(L->pcol >= C_L1 && L->pcol <= C_L8 ? L->pcol - C_L1 : 0), 0);
        CheckDlgButton(d, IDC_POINTS, L->points); CheckDlgButton(d, IDC_STATS, L->stats);
        CheckRadioButton(d, IDC_GC0, IDC_GCA, L->circles > 0 ? IDC_GC1 : L->circles < 0 ? IDC_GCA : IDC_GC0);
        CheckRadioButton(d, IDC_C0, IDC_C5, IDC_C0 + L->contour);
        CheckDlgButton(d, IDC_SLIP, (L->faults & 1) != 0); CheckDlgButton(d, IDC_PTAX, (L->faults & 2) != 0);
        CheckDlgButton(d, IDC_INTEXT, L->intext != 0);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            int was_gc_own = L->gcol == L->pcol;
            {   char nm[sizeof ds_name[0]];                  /* (the name typed -- unless it is the one shown, which may be the
                                                            screen's lossy copy of a UTF-8 one: that stays as it was) */
                GetDlgItemText(d, IDC_NAME, nm, sizeof nm);
                if (strcmp(nm, ui_copy(ds_name[L->ds]))) strcpy(ds_name[L->ds], nm); }
            k = (int)SendDlgItemMessage(d, IDC_COLOUR, CB_GETCURSEL, 0, 0);
            if (k >= 0 && k < 8) { L->pcol = C_L1 + k; if (was_gc_own) L->gcol = L->pcol; }
            L->points = IsDlgButtonChecked(d, IDC_POINTS) == BST_CHECKED;
            L->stats = IsDlgButtonChecked(d, IDC_STATS) == BST_CHECKED;
            L->circles = IsDlgButtonChecked(d, IDC_GC1) == BST_CHECKED ? 1 : IsDlgButtonChecked(d, IDC_GCA) == BST_CHECKED ? -1 : 0;
            L->contour = IsDlgButtonChecked(d, IDC_C1) == BST_CHECKED ? 1 : IsDlgButtonChecked(d, IDC_C2) == BST_CHECKED ? 2 :
                         IsDlgButtonChecked(d, IDC_C3) == BST_CHECKED ? 3 : IsDlgButtonChecked(d, IDC_C4) == BST_CHECKED ? 4 :
                         IsDlgButtonChecked(d, IDC_C5) == BST_CHECKED ? 5 : 0;
            L->faults = (IsDlgButtonChecked(d, IDC_SLIP) == BST_CHECKED) | (IsDlgButtonChecked(d, IDC_PTAX) == BST_CHECKED ? 2 : 0);
            L->intext = IsDlgButtonChecked(d, IDC_INTEXT) == BST_CHECKED;
            if (GetWindowLong(d, GWL_STYLE) & WS_CHILD) {   /* (a panel's Apply: this form stays as typed; the others showing the layer filled again) */
                int uid = L->uid;
                changed = 1; refresh();
                if (GetWindowLong(d, DWL_USER)) { if (cur() && cur()->uid == uid) props_show_layer(); }
                else props_layer_heading();
                lprops_changed(uid, d);
                return TRUE;
            }
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { if (GetWindowLong(d, DWL_USER)) lprops_close(d); else EndDialog(d, 0); return TRUE; }   /* (a bound window: Escape closes it) */
        break;
    }
    return FALSE;
}
HWND app_layer_form_for(HWND parent, int uid) { return CreateDialogParam(hinst, MAKEINTRESOURCE(IDD_PLAYER), parent, (DLGPROC)LayerDlg, (LPARAM)uid); }
HWND app_layer_form(HWND parent) { return cur() ? CreateDialog(hinst, MAKEINTRESOURCE(IDD_PLAYER), parent, (DLGPROC)LayerDlg) : 0; }
static void layer_props(void)
{
    if (!cur()) return;
    props_layer();                                       /* (in the Properties panel: no dialog) */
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
/* Copy, Print, Save picture, Export: the figure last brought forward -- the net, a chart, the Mohr diagram */
static void fig_current(void)
{
    long t = work_figure();
    int i;
    fig_kind = 1; fig_res = -1;
    if (t == TAB_CHART0) { if (show_mohr && fault_have) fig_kind = 3; }
    else if (t > TAB_CHART0) for (i = 0; i < nres; i++) if (results[i].uid == t - TAB_CHART0 && results[i].pay) { fig_kind = 2; fig_res = i; }
}
static void res_news(int what, int uid) { text_news(what, uid); chart_news(what, uid); props_news(what, uid); }
void app_figure(HDC dc, RECT *rc, int kind, int ri)
{
    prepare();
    fig_kind = kind; fig_res = ri;
    if (!smooth_on(dc) || !smooth_picture(dc, rc, KS, base_name(), "", PAL, NULL)) picture(dc, rc, KS, 1, NULL);
    fig_kind = 1;
}
/* an account's text just copied (WM_COPY: the plain text): the same as Rich Text beside it, in the fixed-width font --
   so its columns stay columns when it lands in Word (the plain text there takes Word's own, proportional font). Only
   for read-only text of many lines: an account, the console's record */
static void copy_rtf_too(HWND ed)
{
    DWORD a = 0, b = 0;
    long n, k;
    char *t;
    FILE *md, *rtf;
    HGLOBAL g;
    UINT fmt;
    LONG st = GetWindowLong(ed, GWL_STYLE);
    if ((st & (ES_READONLY | ES_MULTILINE)) != (ES_READONLY | ES_MULTILINE)) return;
    SendMessage(ed, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
    if (b <= a || !(fmt = RegisterClipboardFormat("Rich Text Format"))) return;
    n = GetWindowTextLength(ed);
    if (!(t = (char *)malloc((size_t)n + 1))) return;
    GetWindowText(ed, t, (int)n + 1);
    if ((long)b > n) b = (DWORD)n;
    md = tmpfile(); rtf = tmpfile();
    if (md && rtf) {
        int bol = 1;
        for (k = (long)a; k < (long)b; k++) {            /* each line indented four spaces: Markdown's code, kept as it is */
            if (t[k] == '\r') continue;
            if (bol) fputs("    ", md);
            fputc(t[k], md);
            bol = t[k] == '\n';
        }
        if (!bol) fputc('\n', md);
        rewind(md);
        if (md_to_rtf(md, rtf, "") && (n = ftell(rtf)) > 0 && (g = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, (DWORD)n + 1)) != 0) {
            char *p = (char *)GlobalLock(g);
            rewind(rtf);
            n = (long)fread(p, 1, (size_t)n, rtf); p[n] = 0;
            GlobalUnlock(g);
            if (OpenClipboard(frame)) { SetClipboardData(fmt, g); CloseClipboard(); } else GlobalFree(g);   /* (added: the text stays) */
        }
    }
    if (md) fclose(md);
    if (rtf) fclose(rtf);
    free(t);
}
static void do_copy(void)
{
    HDC mf;
    HMETAFILE hm;
    HGLOBAL g;
    METAFILEPICT *mp;
    RECT rc;
    int W = 1400, H = 1000;                        /* the metafile's own units: twice a screen's (u = 2) */
    mf = CreateMetaFile(NULL);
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
    f = file_open(path, "wb");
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
    if (!file_dialog(&of, 1)) return;
    bm = net_bitmap(1000, 700);
    set_status(write_bmp(p, bm, 1000, 700) ? "the net is saved as a bitmap" : "couldn't write the picture");
    DeleteObject(bm);
}
/* the report: everything computed, with the methods and their references (core/report.c); RTF or text by the type */
static void do_saverep(void)
{
    OPENFILENAME of;
    char p[260] = "REPORT.RTF", msg[300], *dot;
    if (!res_accounts()) { set_status("Nothing computed yet: run an analysis first"); return; }
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Rich Text, for Word (*.rtf)\0*.rtf\0Text (*.txt)\0*.txt\0";
    of.nFilterIndex = 1;
    of.lpstrFile = p; of.nMaxFile = sizeof p; of.lpstrDefExt = "rtf";
    of.lpstrTitle = "Save the report";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    if (!file_dialog(&of, 1)) return;
    dot = strrchr(p, '.');
    report_write(p, dot ? lstrcmpi(dot, ".txt") != 0 : of.nFilterIndex != 2, PRODUCT " for Windows", msg);
    set_status(msg);
}
/* File > Run a script: picked, then run in the console as if typed (run "PATH") -- a GCS script's form first */
static void do_runscript(void)
{
    OPENFILENAME of;
    char p[260] = "", line[300];
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Scripts (*.gcs, *.scr)\0*.gcs;*.scr\0All files (*.*)\0*.*\0";
    of.lpstrFile = p; of.nMaxFile = sizeof p;
    of.lpstrTitle = "Run a script";
    of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
    if (!file_dialog(&of, 0)) return;
    sprintf(line, "\"%.280s\"", p);
    con_run(line);
}
/* File > Report template: reports made by a template of yours (.GCT), or StarStereo's own -- a setting (STAR93.INI) */
static void do_reptpl(void)
{
    OPENFILENAME of;
    char p[260], q[400], msg[200];
    int k;
    sprintf(q, "Reports are made by %.200s.\n\nUse a template of your own (Yes), or StarStereo's own (No)?",
            report_tpl[0] ? report_tpl : "StarStereo's own template");
    k = MessageBox(frame, q, "Report template", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (k == IDCANCEL) return;
    if (k == IDNO) { report_tpl[0] = 0; con_echo("report template default"); set_status("Reports are made by StarStereo's own template"); return; }
    strcpy(p, report_tpl);
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Report templates (*.gct)\0*.gct\0All files (*.*)\0*.*\0";
    of.lpstrFile = p; of.nMaxFile = sizeof p;
    of.lpstrTitle = "A report template";
    of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
    if (!file_dialog(&of, 0)) return;
    if (!report_tpl_check(p, msg)) { MessageBox(frame, msg, "Report template", MB_OK | MB_ICONEXCLAMATION); return; }
    strcpy(report_tpl, p);
    sprintf(q, "report template \"%.200s\"", p); con_echo(q);
    sprintf(q, "Reports are made by %.200s", p); set_status(q);
}
/* the net as a figure file: the dialog's file type picks the format (the engine writes it: core/export.c) */
static void do_export(void)
{
    OPENFILENAME of;
    char p[260] = "NET.EPS";
    static const char *const ext[] = { "eps", "pdf", "dxf", "plt", "wmf" };
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Encapsulated PostScript (*.eps)\0*.eps\0PDF (*.pdf)\0*.pdf\0AutoCAD R12 DXF (*.dxf)\0*.dxf\0HP-GL plotter file (*.plt)\0*.plt\0Windows metafile (*.wmf)\0*.wmf\0";
    of.nFilterIndex = 1;
    of.lpstrFile = p; of.nMaxFile = sizeof p; of.lpstrDefExt = "eps";
    of.lpstrTitle = "Export the net";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    if (!file_dialog(&of, 1)) return;
    if (of.nFilterIndex < 1 || of.nFilterIndex > 5) of.nFilterIndex = 1;
    {   /* the name says the format when it can: B.PDF typed with the list still on EPS is a PDF (it was an EPS named
           .pdf). A name without an extension gets the list's (a 3.1 dialog doesn't change it with the file type) */
        char *dot = strrchr(p, '.'), *slash = strrchr(p, '\\'), e[8];
        int k;
        if (!dot || (slash && dot < slash)) { strcat(p, "."); strcat(p, ext[of.nFilterIndex - 1]); }
        else if (strlen(dot + 1) < sizeof e) {
            for (k = 0; dot[1 + k]; k++) e[k] = (char)(dot[1 + k] >= 'A' && dot[1 + k] <= 'Z' ? dot[1 + k] + 32 : dot[1 + k]);
            e[k] = 0;
            for (k = 0; k < 5; k++) if (!strcmp(e, ext[k])) of.nFilterIndex = (DWORD)(k + 1);
            /* (no .ps or .hpgl: a newer dialog adds the list's extension to a name whose own isn't on the list) */
        }
    }
    net_export(p, (int)of.nFilterIndex, base_name(), msg);   /* EXP_EPS 1, EXP_PDF 2, EXP_DXF 3, EXP_HPGL 4, EXP_WMF 5 */
    set_status(msg);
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
    char out[1600];
    stat_report(out, "\r\n");                       /* (the core's, as STAR30's) */
    tools_text("Report - " PRODUCT, out);
}
/* ---------------------------------------------------------------- choosing rows (core/select.c) */
static void sel_status(void)
{
    char t[80];
    sprintf(t, "%ld of %ld selected", sel_count(), nrows);
    set_status(t);
}
static char last_expr[200] = "dip > 60";
static BOOL CALLBACK ExprDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char t[200], err[120];
    long k;
    int mode;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        SetDlgItemText(d, IDC_EXPR, last_expr);
        CheckRadioButton(d, IDC_MSET, IDC_MSUB, IDC_MSET);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            GetDlgItemText(d, IDC_EXPR, t, sizeof t);
            mode = IsDlgButtonChecked(d, IDC_MADD) == BST_CHECKED ? SEL_ADD : IsDlgButtonChecked(d, IDC_MSUB) == BST_CHECKED ? SEL_SUB : SEL_SET;
            if (!sel_expr(t, mode, &k, err)) { MessageBox(d, err, "Select by Expression", MB_OK | MB_ICONEXCLAMATION); SetFocus(GetDlgItem(d, IDC_EXPR)); return TRUE; }
            strcpy(last_expr, t);
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
/* one column (the label, or one of the dataset's own) set to one value in every selected row: one undo step */
static BOOL CALLBACK SetColDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char v[200], what[60];
    int c, ok = 1;
    long i;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        SendDlgItemMessage(d, IDC_SCOL, CB_ADDSTRING, 0, (LPARAM)"Label");
        for (c = 0; c < ncols; c++) SendDlgItemMessage(d, IDC_SCOL, CB_ADDSTRING, 0, (LPARAM)cols[c].name);
        SendDlgItemMessage(d, IDC_SCOL, CB_SETCURSEL, ncols ? 1 : 0, 0);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            c = (int)SendDlgItemMessage(d, IDC_SCOL, CB_GETCURSEL, 0, 0) - 1;
            GetDlgItemText(d, IDC_SVAL, v, sizeof v);
            sprintf(what, "set %.24s for %ld rows", c < 0 ? "label" : cols[c].name, sel_count());
            ed_begin(what);
            for (i = 0; i < nrows && ok; i++) if (rows[i].flags & ROW_SEL) { if (c < 0) ed_label(i, v); else ok = ed_cell(i, c, v); }
            ed_end();
            if (!ok) {                                   /* a value the column won't take: nothing set */
                ed_undo(0);
                MessageBox(d, cols[c].type == CT_DATE ? "That isn't a date (2007-03-14, 14/03/2007)." : "That isn't a number.", "Set a Column", MB_OK | MB_ICONEXCLAMATION);
                SetFocus(GetDlgItem(d, IDC_SVAL));
                return TRUE;
            }
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
static dvec click_dir;                   /* where the net was right-clicked (for a cone or a band) */
static int click_ok;
static dvec look_d;                      /* ... and what Look down would look down: a datum there (look_on 1), the spot (0) */
static int look_on = -1;
static void net_menu(HWND w, int x, int y)
{
    HMENU m = CreatePopupMenu(), cone = CreatePopupMenu(), band = CreatePopupMenu();
    POINT pt;
    long k = sel_count();
    UINT some = k ? 0 : MF_GRAYED;
    if (!m || !cone || !band) return;
    click_ok = net_dir(&last, x, y, &click_dir);
    snap_gather();
    look_on = snap_to(x, y, &look_d);
    free(snap_d); snap_d = 0; snap_n = 0;
    if (meas.on) {                                /* the measurement: kept as data, kept drawn, or let go */
        dvec p;
        if (meas.mode == MS_GC) {
            UINT g = meas_pole(&p) ? 0 : MF_GRAYED;
            AppendMenu(m, MF_STRING | g, IDM_MPLANE, "The &plane through them, as a layer");
            AppendMenu(m, MF_STRING | g, IDM_MPOLE, "Its p&ole, as a layer");
        } else AppendMenu(m, MF_STRING, IDM_MAXIS, "The circle's &axis, as a layer");
        AppendMenu(m, MF_STRING, IDM_MENDS, "The &two ends, as a layer");
        AppendMenu(m, MF_STRING, IDM_MKEEP, meas.mode == MS_GC ? "&Keep the great circle drawn" : "&Keep the small circle drawn");
        AppendMenu(m, MF_STRING, IDM_MCLEAR, "&Clear the measurement\tEsc");
        AppendMenu(m, MF_SEPARATOR, 0, NULL);
    }
    AppendMenu(m, MF_STRING | (net_tool == 0 ? MF_CHECKED : 0), IDM_NSELECT, "Se&lect on the net");
    AppendMenu(m, MF_STRING | (net_tool == 1 ? MF_CHECKED : 0), IDM_NMEASURE, "Meas&ure on the net\tCtrl+M");
    AppendMenu(m, MF_STRING | (net_tool == 2 ? MF_CHECKED : 0), IDM_NROTATE, "Rotat&e on the net\tCtrl+R");
    AppendMenu(m, MF_STRING | (snap_on ? MF_CHECKED : 0), IDM_MSNAP, "S&nap the measurement to the data\tCtrl+Shift+M");
    AppendMenu(m, MF_STRING | (look_on < 0 ? MF_GRAYED : 0), IDM_NLOOK, look_on > 0 ? "Look do&wn this datum" : "Look do&wn here");
    AppendMenu(m, MF_STRING | (st_turned ? 0 : MF_GRAYED), IDM_NRESET, "North &up again\tHome");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(cone, MF_STRING, IDM_CONE5, "&5 degrees"); AppendMenu(cone, MF_STRING, IDM_CONE10, "&10 degrees");
    AppendMenu(cone, MF_STRING, IDM_CONE15, "1&5 degrees"); AppendMenu(cone, MF_STRING, IDM_CONE20, "&20 degrees");
    AppendMenu(cone, MF_STRING, IDM_CONE30, "&30 degrees");
    AppendMenu(band, MF_STRING, IDM_BAND10, "&10 degrees either side"); AppendMenu(band, MF_STRING, IDM_BAND20, "&20 degrees either side");
    AppendMenu(m, MF_POPUP | (click_ok ? 0 : MF_GRAYED), (UINT)cone, "&Cone round here");
    AppendMenu(m, MF_POPUP | (click_ok ? 0 : MF_GRAYED), (UINT)band, "&Band along the plane whose pole is here");
    AppendMenu(m, MF_STRING, IDM_SELEXPR, "By &expression...");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(m, MF_STRING, IDM_SELALL, "Select &all\tCtrl+A");
    AppendMenu(m, MF_STRING | some, IDM_SELNONE, "Select &none");
    AppendMenu(m, MF_STRING, IDM_SELINV, "&Invert the selection");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(m, MF_STRING | some, IDM_SELLAYER, "The selection to a new &layer");
    AppendMenu(m, MF_STRING | some, IDM_SELSET, "&Set a column for the selection...");
    AppendMenu(m, MF_STRING | some, IDM_SELDEL, "&Delete the selected rows");
    pt.x = x; pt.y = y;
    ClientToScreen(w, &pt);
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, frame, NULL);
    DestroyMenu(m);                                      /* (with its submenus) */
}
/* a direction as the console types it, whatever the dataset's convention: a line plunge->trend, a plane by its pole */
static void typed_line(char *s, const dvec *d)
{
    s32 tr, pl;
    char a[16], b[16];
    dvec w = *d;
    st_lower(&w); st_to_line(&w, &tr, &pl);
    fdec(a, pl, 16, 1); fdec(b, tr, 16, 1);
    sprintf(s, "%s->%s", a, b);
}
static void typed_plane(char *s, const dvec *pole)
{
    s32 dd, dip;
    char a[16], b[16];
    dvec w = *pole;
    st_lower(&w); st_to_plane(&w, &dd, &dip);
    if (data_conv) dd = deg_norm(dd - FIX(90));          /* (a strike, by the right-hand rule) */
    fdec(a, dd, 16, 1); fdec(b, dip, 16, 1);
    sprintf(s, "%s/%s", a, b);
}
static void meas_command(int id)
{
    char c[160], a[24], b[24], t[200];
    dvec p, ax;
    s32 half;
    if (id == IDM_NSELECT || id == IDM_NMEASURE || id == IDM_NROTATE) { net_tool_set(id - IDM_NSELECT); return; }
    if (id == IDM_MCLEAR) { meas_clear(); return; }
    if (id == IDM_NRESET) { view_reset(); return; }
    if (id == IDM_MSNAP) { snap_toggle(); return; }
    if (id == IDM_NLOOK) { if (look_on >= 0) look_down(&look_d); return; }
    if (!meas.on) return;
    if (id == IDM_MKEEP) {                        /* a construction: Plot > Clear the constructions takes it */
        int ok;
        if (meas.mode == MS_GC) ok = meas_pole(&p) && ov_add(OV_PLANE, &p, 0, C_HI, 0, "");
        else if ((ok = meas_circle(&ax, &half)) != 0) {
            ok = ov_add(OV_SMALL, &ax, half, C_HI, 0, "");
            ax.e = -ax.e; ax.n = -ax.n; ax.u = -ax.u;
            if (ok) ov_add(OV_SMALL, &ax, half, C_HI, 0, "");
        }
        meas.on = 0;
        net_dirty = 1; if (netwin) InvalidateRect(netwin, NULL, FALSE);
        set_status(ok ? "kept drawn (Plot > Clear the constructions takes it away)" : "no room for another construction");
        return;
    } else {                                             /* as data: a layer of its own, the rows added as the console adds them */
        if (id == IDM_MPLANE) { if (!meas_pole(&p)) return; typed_plane(a, &p); sprintf(c, "add %s", a); }
        else if (id == IDM_MPOLE) { if (!meas_pole(&p)) return; typed_line(a, &p); sprintf(c, "add l %s", a); }
        else if (id == IDM_MAXIS) { if (!meas_circle(&ax, &half)) return; typed_line(a, &ax); sprintf(c, "add l %s", a); }
        else { typed_line(a, &meas.a); typed_line(b, &meas.b); sprintf(c, "add l %s %s", a, b); }
        if (!doc_new("measured")) { set_status("a document holds 16 datasets at most"); return; }
    }
    con_echo(c);
    strcpy(t, c);
    cmd_run(t);
    meas.on = 0;
    app_refresh();
}
static void select_command(int id)
{
    char name[40];
    long k;
    switch (id) {
    case IDM_SELALL: sel_all(); break;
    case IDM_SELNONE: sel_none(); break;
    case IDM_SELINV: sel_invert(); break;
    case IDM_CONE5: case IDM_CONE10: case IDM_CONE15: case IDM_CONE20: case IDM_CONE30: {
        static const int deg[5] = { 5, 10, 15, 20, 30 };
        if (click_ok) sel_cone(&click_dir, (s32)deg[id - IDM_CONE5] << 16, GetKeyState(VK_SHIFT) < 0 ? SEL_ADD : SEL_SET);
        break;
    }
    case IDM_BAND10: case IDM_BAND20:
        if (click_ok) sel_band(&click_dir, (id == IDM_BAND10 ? 10L : 20L) << 16, GetKeyState(VK_SHIFT) < 0 ? SEL_ADD : SEL_SET);
        break;
    case IDM_SELEXPR: if (app_dialog(IDD_SELEXPR, (DLGPROC)ExprDlg) != 1) return; break;
    case IDM_SELSET: if (!sel_count() || app_dialog(IDD_SETCOL, (DLGPROC)SetColDlg) != 1) return; break;
    case IDM_SELDEL:
        if ((k = sel_delete()) > 0) { sprintf(name, "%ld rows deleted (Edit > Undo brings them back)", k); set_status(name); return; }
        break;
    case IDM_SELLAYER:
        sprintf(name, "%.20s (selected)", ds_name[active]);
        k = sel_to_layer(name);
        if (k < 0) set_status("a document holds 16 datasets at most");
        else { sprintf(name, "%ld rows in a new layer", k); set_status(name); }
        return;
    }
    sel_status();
}

/* a menu item's action, said as the command that does the same -- read from what it left (so a toggle says where it went) */
static void echo_menu(int id)
{
    static const char *const CN[6] = { "off", "kamb", "1%", "dihedra", "modified", "kernel" };
    const layer *L = cur();
    char t[80];
    t[0] = 0;
    switch (id) {
    case IDM_POINTS: if (L) sprintf(t, "poles %s", L->points ? "on" : "off"); break;
    case IDM_CIRCLES: if (L) sprintf(t, "circles %s", L->circles < 0 ? "auto" : L->circles ? "on" : "off"); break;
    case IDM_STATS: if (L) sprintf(t, "stats %s", L->stats ? "on" : "off"); break;
    case IDM_SCHMIDT: case IDM_WULFF: case IDM_PROJ: sprintf(t, "net %s", proj == ST_EQUAL_AREA ? "schmidt" : "wulff"); break;
    case IDM_COFF: case IDM_KAMB: case IDM_PCT: case IDM_DIHEDRA: case IDM_CNEXT: case IDM_MKAMB: case IDM_KERNEL:
        if (L) sprintf(t, "contour %s", CN[L->contour >= 0 && L->contour < 6 ? L->contour : 0]); break;
    case IDM_CFILL: sprintf(t, "contour filled %s", cnt_fill ? "on" : "off"); break;
    case IDM_SLIP: if (L) sprintf(t, "slip %s", L->faults & 1 ? "on" : "off"); break;
    case IDM_PTAXES: if (L) sprintf(t, "pt %s", L->faults & 2 ? "on" : "off"); break;
    case IDM_MOHR: sprintf(t, "mohr %s", show_mohr ? "on" : "off"); break;
    case IDM_OFPLANES: case IDM_OFLINES: sprintf(t, "of %s", akind ? "lines" : "planes"); break;
    case IDM_SELALL: strcpy(t, "select all"); break;
    case IDM_SELNONE: strcpy(t, "select none"); break;
    case IDM_SELINV: strcpy(t, "select invert"); break;
    case IDM_UNDO: strcpy(t, "undo"); break;
    case IDM_REDO: strcpy(t, "redo"); break;
    case IDM_CLEAROV: strcpy(t, "clear"); break;
    case IDM_CONE: strcpy(t, "cone"); break;
    case IDM_KENT: strcpy(t, "kent"); break;
    case IDM_BINGHAM: strcpy(t, "bingham"); break;
    case IDM_FOLD: strcpy(t, "fold"); break;
    case IDM_FAULTS: strcpy(t, "faults"); break;
    case IDM_STRESS: strcpy(t, "stress"); break;
    case IDM_STRESSOPT: strcpy(t, "stress optimise"); break;
    case IDM_PHASES: strcpy(t, "phases"); break;
    case IDM_REPORT: strcpy(t, "report"); break;
    case IDM_TABLE: strcpy(t, "table"); break;
    case IDM_NEW: strcpy(t, "new"); break;
    }
    if (t[0]) con_echo(t);
}
static void command_(int id);
static void command(int id) { command_(id); echo_menu(id); }
static void command_(int id)
{
    switch (id) {
    case IDM_OPEN: do_open(); break;
    case IDM_NEW: if (keep_changes()) { doc_clear(); ssd_path[0] = 0; frame_title(); set_status("a new document: F2 opens a file, F8 adds one"); } break;
    case IDM_SAVEDOC: save_doc(0); break;
    case IDM_SAVEDOCAS: save_doc(1); break;
    case IDM_SAVECSV: save_csv(); break;
    case IDM_RECENT0: case IDM_RECENT0 + 1: case IDM_RECENT0 + 2: case IDM_RECENT0 + 3: {
        char p[260];
        ini_recent(id - IDM_RECENT0, p, sizeof p);
        if (p[0] && keep_changes()) load(p, 1);
        return;
    }
    case IDM_SAVEBMP: fig_current(); do_savebmp(); break;
    case IDM_EXPORT: fig_current(); do_export(); break;
    case IDM_SAVEREP: do_saverep(); break;
    case IDM_RUNSCRIPT: do_runscript(); break;
    case IDM_REPTPL: do_reptpl(); break;
    case IDM_PRINT: fig_current(); do_print(); break;
    case IDM_EXIT: PostMessage(frame, WM_CLOSE, 0, 0); break;
    case IDM_COPY: {                                     /* what has the keyboard: a text's selection, the table, else the net */
        HWND fw = GetFocus();
        char cls[16];
        if (fw && GetClassName(fw, cls, sizeof cls) && !lstrcmpi(cls, "Edit")) { SendMessage(fw, WM_COPY, 0, 0); copy_rtf_too(fw); break; }
        if (fw && fw == tablewin) { table_copy(0); break; }
        fig_current(); do_copy(); break;
    }
    case IDM_PASTE: {                                    /* into a text box; into the table's cells; else a new layer */
        HWND fw = GetFocus();
        char cls[16];
        if (fw && GetClassName(fw, cls, sizeof cls) && !lstrcmpi(cls, "Edit")) { SendMessage(fw, WM_PASTE, 0, 0); break; }
        if (fw && fw == tablewin) { table_paste(); break; }
        paste_layer(); break;
    }
    case IDM_PASTELAYER: paste_layer(); break;
    case IDM_POINTS: if (cur()) cur()->points = !cur()->points; break;
    case IDM_CIRCLES: if (cur()) cur()->circles = circles_on(cur()) ? 0 : 1; break;
    case IDM_STATS: if (cur()) cur()->stats = !cur()->stats; break;
    case IDM_SCHMIDT: proj = ST_EQUAL_AREA; cdirty = 1; break;
    case IDM_WULFF: proj = ST_EQUAL_ANGLE; cdirty = 1; break;
    case IDM_PROJ: proj = proj == ST_EQUAL_AREA ? ST_EQUAL_ANGLE : ST_EQUAL_AREA; cdirty = 1; break;
    case IDM_COFF: if (cur()) cur()->contour = 0; break;
    case IDM_KAMB: if (cur()) cur()->contour = cur()->contour == 1 ? 0 : 1; break;
    case IDM_PCT: if (cur()) cur()->contour = cur()->contour == 2 ? 0 : 2; break;
    case IDM_DIHEDRA: if (cur()) cur()->contour = cur()->contour == 3 ? 0 : 3; break;
    case IDM_MKAMB: if (cur()) cur()->contour = cur()->contour == 4 ? 0 : 4; break;
    case IDM_KERNEL: if (cur()) cur()->contour = cur()->contour == 5 ? 0 : 5; break;
    case IDM_CFILL: cnt_fill = !cnt_fill; changed = 1; break;
    case IDM_CLEVELS: tool_open(T_LEVELS); break;
    case IDM_SLIP: if (cur()) cur()->faults ^= 1; break;
    case IDM_PTAXES: if (cur()) cur()->faults ^= 2; break;
    case IDM_CNEXT: if (cur()) cur()->contour = cur()->contour == 0 ? 1 : cur()->contour == 1 ? 2 : 0; break;   /* (off, Kamb, 1%, off -- as STAR30's F6; any other method: off) */
    case IDM_ADD: pick_file(0); break;
    case IDM_LPROPS: layer_props(); break;
    case IDM_LPROPWIN: lprops_open(doc_layer_of(active)); break;   /* (a layer's right click: a window bound to it) */
    case IDM_LIVE:                                       /* on (the pipe made, its name said) or off (closed) */
        if (live_on()) { live_stop(); set_status("other programs can no longer drive this window"); con_print("(other programs can no longer drive this window)"); }
        else { char t[200]; live_start(t); set_status(t); con_print(t); }
        break;
    case IDM_ASSOC: assoc_set(assoc_state() != 1, msg); set_status(msg); break;   /* (registered: undone; else made this copy's) */   /* (a layer's right click: a window bound to it) */
    case IDM_LVIS: if (cur()) cur()->visible = !cur()->visible; break;
    case IDM_LUP: case IDM_LDOWN:                        /* the selected group or layer, past its neighbour in the tree */
        if (cur_group >= 0) doc_step(1, cur_group, id == IDM_LUP); else doc_step(0, doc_layer_of(active), id == IDM_LUP);
        break;
    case IDM_LGROUP: {
        char t[32];
        int li = doc_layer_of(active);
        sprintf(t, "Group %d", ngroups + 1);
        if (li < 0 || doc_group_new(li, t) < 0) app_status(ngroups >= MAXGRP ? "16 groups at most" : "no layer to group");
        break;
    }
    case IDM_LOUT: { int li = doc_layer_of(active); if (li >= 0 && layers[li].group >= 0) doc_group_join(li, groups[layers[li].group].parent); break; }
    case IDM_GRENAME: if (cur_group >= 0) app_dialog(IDD_GNAME, (DLGPROC)GroupDlg); break;
    case IDM_GUNGROUP: if (cur_group >= 0) { doc_ungroup(cur_group); cur_group = -1; } break;
    case IDM_GSHOW: case IDM_GHIDE: if (cur_group >= 0) doc_group_show(cur_group, id == IDM_GSHOW); break;
    case IDM_LREMOVE: doc_remove(doc_layer_of(active)); break;
    case IDM_OFPLANES: akind = 0; data_refresh(); break;
    case IDM_OFLINES: akind = 1; data_refresh(); break;
    case IDM_REPORT: do_report(); break;
    case IDM_CORE: do_core(); break;
    case IDM_GEOM: tools_geometry(); break;
    case IDM_FOLD: tools_fold(); break;
    case IDM_BLIND: tools_blind(); break;
    case IDM_ROTATE: tools_rotate(); break;
    case IDM_CLEAROV: tools_clear(); break;
    case IDM_WEIGHTS: tools_weights(); break;
    case IDM_CONE: tools_cone(); break;
    case IDM_KENT: tools_kent(); break;
    case IDM_BINGHAM: tools_bingham(); break;
    case IDM_FAULTS: tools_faults(); break;
    case IDM_STRESS: tools_stress(0); break;
    case IDM_STRESSOPT: tools_stress(1); break;
    case IDM_PHASES: tools_phases(); break;
    case IDM_KIN: props_new(RK_KIN); break;              /* (the analyses with settings: a form in the Properties panel) */
    case IDM_ROSE: props_new(RK_ROSE); break;
    case IDM_UNC: props_new(RK_UNC); break;
    case IDM_HIST: props_new(RK_HIST); break;
    case IDM_TEND: tools_tendency(); break;
    case IDM_MOHR: show_mohr = !show_mohr; if (show_mohr && !fault_have) app_status("No stress held: Analysis > Stress inversion first"); break;
    case IDM_SETS: tools_sets(); break;
    case IDM_SPLIT: tools_split(); break;
    case IDM_COMPARE: tools_compare(); break;
    case IDM_SPACING: tools_spacing(); break;
    case IDM_TOOLBAR: show_bar = !show_bar; ShowWindow(bar, show_bar ? SW_SHOW : SW_HIDE); SendMessage(frame, WM_SIZE, 0, 0); break;
    case IDM_STATUSBAR: show_status = !show_status; ShowWindow(sbar, show_status ? SW_SHOW : SW_HIDE); SendMessage(frame, WM_SIZE, 0, 0); break;
    case IDM_NET: open_net(); break;
    case IDM_TABLE: table_open(); break;
    case IDM_SMOOTH: { HDC sc = GetDC(NULL); smooth_lines = !smooth_on(sc); ReleaseDC(NULL, sc); break; }
    case IDM_SELALL: case IDM_SELNONE: case IDM_SELINV: case IDM_SELEXPR: case IDM_SELLAYER: case IDM_SELSET: case IDM_SELDEL:
    case IDM_CONE5: case IDM_CONE10: case IDM_CONE15: case IDM_CONE20: case IDM_CONE30: case IDM_BAND10: case IDM_BAND20:
        select_command(id); break;
    case IDM_NSELECT: case IDM_NMEASURE: case IDM_NROTATE: case IDM_MCLEAR: case IDM_MPLANE: case IDM_MPOLE: case IDM_MENDS:
    case IDM_MAXIS: case IDM_MKEEP: case IDM_NRESET: case IDM_MSNAP: case IDM_NLOOK:
        meas_command(id); break;
    case IDM_UNDO: case IDM_REDO: {
        char what[60], t[80];
        if ((id == IDM_UNDO ? ed_undo(what) : ed_redo(what))) { sprintf(t, "%s: %s", id == IDM_UNDO ? "undone" : "redone", what); set_status(t); }
        else set_status(id == IDM_UNDO ? "nothing to undo" : "nothing to redo");
        break;
    }
    case IDM_CASCADE: work_reset(); break;               /* Window > Reset the layout */
    case IDM_RACCOUNT: case IDM_RSHOW: case IDM_RNOTES: case IDM_RREMOVE: case IDM_RREPORT: result_command(id); break;
    case IDM_LAYERS: make_panels(); work_show(TAB_TREE); break;
    case IDM_CONSOLE: con_open(); break;
    case IDM_PROPS: props_open(); break;
    case IDM_FLOATTOG: work_float_toggle(); break;
    case IDM_KEYS:
        MessageBox(frame,
            "F1\tthese keys\r\nF2\topen a file\r\nF3\tSchmidt / Wulff\r\nF4\tpoints\r\nF5\tgreat circles\r\n"
            "F6\tcontours: off, Kamb, 1%\r\nF7\tstatistics\r\nCtrl+P\tprint the net\r\nCtrl+C\tcopy the net\r\n"
            "Ctrl+M\tmeasure on the net (again: select)\r\nCtrl+Shift+M\tsnap the measurement to the data, or not\r\nCtrl+R\tturn the view on the net\r\nHome\tnorth up again\r\nEsc\tthe measurement cleared\r\n"
            "Shift+F5\tcascade the windows\r\nShift+F4\ttile them\r\n\r\nOver the net, the status bar reads the attitude under the mouse.",
            "Keys - " PRODUCT, MB_OK);
        break;
    case IDM_ABOUT:
        MessageBox(frame,
            EDITION "\r\n\r\nStereographic projection for structural geology.\r\n"
            "One 32-bit program for Windows 3.1 (with Win32s) and every Windows after it.\r\n"
            "Its sibling for DOS, StarStereo 3.0 (STAR30.EXE), is on the same disk.\r\n\r\n"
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
    {   int st = assoc_state();                          /* (.SSD files by a double click: this copy's, another's, or none) */
        ModifyMenu(menu, IDM_ASSOC, MF_BYCOMMAND | MF_STRING | (st == 1 ? MF_CHECKED : 0) | (assoc_supported() ? 0 : MF_GRAYED), IDM_ASSOC,
                   !assoc_supported() ? "Open .SSD &files with StarStereo (Windows 2000 on)" :
                   st == 2 ? "Open .SSD &files with this copy (another has them)" : "Open .SSD &files with StarStereo"); }
    ModifyMenu(menu, IDM_LIVE, MF_BYCOMMAND | MF_STRING | (live_on() ? MF_CHECKED : 0) | (live_supported() ? 0 : MF_GRAYED), IDM_LIVE,
               live_supported() ? "Let other pro&grams drive this window" : "Let other pro&grams drive this window (Windows NT on)");
    check(IDM_POINTS, cur() && cur()->points); check(IDM_CIRCLES, cur() && circles_on(cur())); check(IDM_STATS, cur() && cur()->stats);
    check(IDM_LVIS, cur() && cur()->visible);
    check(IDM_TOOLBAR, show_bar); check(IDM_STATUSBAR, show_status);
    check(IDM_NSELECT, net_tool == 0); check(IDM_NMEASURE, net_tool == 1); check(IDM_NROTATE, net_tool == 2);
    EnableMenuItem(menu, IDM_MCLEAR, MF_BYCOMMAND | (meas.on ? MF_ENABLED : MF_GRAYED));
    check(IDM_MSNAP, snap_on);
    EnableMenuItem(menu, IDM_NRESET, MF_BYCOMMAND | (st_turned ? MF_ENABLED : MF_GRAYED));
    {   HDC sc = GetDC(NULL); check(IDM_SMOOTH, smooth_on(sc)); ReleaseDC(NULL, sc); }
    check(IDM_SCHMIDT, proj == ST_EQUAL_AREA); check(IDM_WULFF, proj == ST_EQUAL_ANGLE);
    check(IDM_COFF, !cur() || cur()->contour == 0); check(IDM_KAMB, cur() && cur()->contour == 1); check(IDM_PCT, cur() && cur()->contour == 2);
    check(IDM_MOHR, show_mohr);
    check(IDM_ROSE, !show_mohr && res_chart() >= 0 && results[res_chart()].kind == RK_ROSE);
    check(IDM_HIST, !show_mohr && res_chart() >= 0 && results[res_chart()].kind == RK_HIST);
    check(IDM_DIHEDRA, cur() && cur()->contour == 3); check(IDM_MKAMB, cur() && cur()->contour == 4); check(IDM_KERNEL, cur() && cur()->contour == 5);
    check(IDM_CFILL, cnt_fill); check(IDM_SLIP, cur() && (cur()->faults & 1)); check(IDM_PTAXES, cur() && (cur()->faults & 2));
    check(IDM_OFPLANES, akind == 0); check(IDM_OFLINES, akind == 1);
    {   /* Undo and Redo say what they would do */
        char t[80];
        sprintf(t, ed_undo_name()[0] ? "&Undo %s\tCtrl+Z" : "&Undo\tCtrl+Z", ed_undo_name());
        ModifyMenu(menu, IDM_UNDO, MF_BYCOMMAND | MF_STRING | (ed_undo_name()[0] ? 0 : MF_GRAYED), IDM_UNDO, t);
        sprintf(t, ed_redo_name()[0] ? "&Redo %s\tCtrl+Y" : "&Redo\tCtrl+Y", ed_redo_name());
        ModifyMenu(menu, IDM_REDO, MF_BYCOMMAND | MF_STRING | (ed_redo_name()[0] ? 0 : MF_GRAYED), IDM_REDO, t);
    }
    EnableMenuItem(menu, IDM_OFPLANES, MF_BYCOMMAND | (nplanes > 1 ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(menu, IDM_OFLINES, MF_BYCOMMAND | (nlines > 1 ? MF_ENABLED : MF_GRAYED));
}

/* ---------------------------------------------------------------- the frame */
/* files dropped on the window (from the File Manager, Explorer): a document (.SSD) opens in its place -- the first one,
   unsaved changes asked about as Open asks -- and data comes in as layers, onto it. One window, one document: a file
   double-clicked opens a window of its own; a file dropped goes into this one */
static void drop_files(HDROP h)
{
    char p[260], t[300];
    UINT n = DragQueryFile(h, 0xFFFFFFFFU, NULL, 0), k;
    int docs = 0, added = 0, skipped = 0;
    for (k = 0; k < n; k++) {                            /* the document first, whatever order they came in */
        if (!wide_dropped(h, k, p, sizeof p) || !is_ssd(p)) continue;
        if (docs++) { skipped++; continue; }
        if (!keep_changes()) { DragFinish(h); return; }
        sprintf(t, "open \"%.280s\"", p); con_echo(t);
        load(p, 1);
    }
    for (k = 0; k < n; k++) {
        if (!wide_dropped(h, k, p, sizeof p) || is_ssd(p)) continue;
        load(p, 0);
        added++;
    }
    DragFinish(h);
    SetForegroundWindow(frame);
    if (skipped) { sprintf(t, "one document at a time: %d other .SSD file%s not opened (each opens in its own window)", skipped, skipped == 1 ? "" : "s"); set_status(t); }
    else if (added > 1) { sprintf(t, "%d files added as layers", added); set_status(t); }
}

static LRESULT CALLBACK FrameProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_APP_REFRESH) { refresh(); return 0; }
    switch (m) {
    case WM_SETTINGCHANGE:                               /* (WM_WININICHANGE: "ImmersiveColorSet" when the theme changes) */
        app_title_theme(w);
        break;
    case WM_CREATE: {
        work_create(w);                                  /* the workspace: the panels' home (WORK.C) */
        bar = CreateWindow("StarStereoBar", NULL, WS_CHILD | (show_bar ? WS_VISIBLE : 0), 0, 0, 0, 0, w, NULL, hinst, NULL);
        sbar = CreateWindow("StarStereoStatus", NULL, WS_CHILD | (show_status ? WS_VISIBLE : 0), 0, 0, 0, 0, w, NULL, hinst, NULL);
        return 0;
    }
    case WM_SIZE: {
        RECT rc;
        int top, bottom;
        GetClientRect(w, &rc);
        top = show_bar ? BAR_H : 0; bottom = rc.bottom - (show_status ? STATUS_H : 0);
        if (bar) MoveWindow(bar, 0, 0, rc.right, BAR_H, TRUE);
        if (sbar) MoveWindow(sbar, 0, rc.bottom - STATUS_H, rc.right, STATUS_H, TRUE);
        if (workwin) MoveWindow(workwin, 0, top, rc.right, bottom - top, TRUE);
        return 0;
    }
    case WM_DROPFILES: drop_files((HDROP)wp); return 0;
    case WM_INITMENUPOPUP: menu_state(); break;
    case WM_MENUSELECT: hover_text[0] = 0; break;
    case WM_COMMAND:
        if (LOWORD(wp) >= IDM_OPEN && LOWORD(wp) < IDM_FIRSTCHILD) { command(LOWORD(wp)); return 0; }
        break;
    case WM_CLOSE: {                                     /* unsaved changes asked about; what to remember, written down */
        WINDOWPLACEMENT wp_;
        if (!keep_changes()) return 0;
        wp_.length = sizeof wp_;
        if (GetWindowPlacement(w, &wp_)) {
            ini_set_int("Maximized", wp_.showCmd == SW_SHOWMAXIMIZED);
            ini_set_int("X", wp_.rcNormalPosition.left); ini_set_int("Y", wp_.rcNormalPosition.top);
            ini_set_int("Width", wp_.rcNormalPosition.right - wp_.rcNormalPosition.left);
            ini_set_int("Height", wp_.rcNormalPosition.bottom - wp_.rcNormalPosition.top);
        }
        ini_set_int("Projection", proj); ini_set_int("SmoothLines", smooth_lines);
        ini_set_int("Toolbar", show_bar); ini_set_int("StatusBar", show_status);
        ini_set_str("ReportTemplate", report_tpl);
        DestroyWindow(w);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProc(w, m, wp, lp);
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
    int pipe_mode = 0;                                   /* (/PIPE: commands on stdin, no window) */
    (void)prev;
    hinst = inst;
#ifdef STAR_TRACE
    while (*cmd == ' ') cmd++;
    if ((cmd[0] == '/' || cmd[0] == '-') && (cmd[1] == 'T' || cmd[1] == 't')) { stop_at = cmd[2] - '0'; cmd += 3; }
#endif
    STAGE(7, "WinMain");
    cmd = (LPSTR)wide_cmdline(cmd);                      /* (NT: the Unicode command line, as UTF-8 -- each argument quoted) */
    {   /* /RTF IN [OUT]: Markdown (a saved report, notes) made into RTF, and done -- no window; a box only if it failed */
        char *c = cmd, in[260], o[260];
        while (*c == ' ') c++;
        if ((c[0] == '/' || c[0] == '-') && (c[1] == 'R' || c[1] == 'r') && (c[2] == 'T' || c[2] == 't') && (c[3] == 'F' || c[3] == 'f') && c[4] == ' ') {
            char *dst[2];
            int k;
            dst[0] = in; dst[1] = o; in[0] = o[0] = 0;
            c += 4;
            for (k = 0; k < 2; k++) {
                size_t n = 0;
                while (*c == ' ') c++;
                if (*c == '"') { c++; while (*c && *c != '"' && n < 259) dst[k][n++] = *c++; if (*c) c++; }
                else while (*c && *c != ' ' && n < 259) dst[k][n++] = *c++;
                dst[k][n] = 0;
            }
            if (in[0] && md_file_to_rtf(in, o, msg)) return 0;
            MessageBox(NULL, in[0] ? msg : "STAR93 /RTF in.txt [out.rtf]: a Markdown file (a saved report, notes) made into RTF", "StarStereo 93", MB_OK | MB_ICONEXCLAMATION);
            return 1;
        }
    }
    {   /* high-DPI screens: say we draw for the DPI ourselves (looked up: Vista on; Win32s and the rest lack it), and read it */
        typedef BOOL (WINAPI *aware_fn)(void);
        HMODULE user = GetModuleHandle("USER32.DLL");
        aware_fn aware = user ? (aware_fn)GetProcAddress(user, "SetProcessDPIAware") : 0;
        HDC sc;
        if (aware) aware();
        sc = GetDC(NULL); dpi = GetDeviceCaps(sc, LOGPIXELSY); ReleaseDC(NULL, sc);
        {   char t[8];                                   /* STAR93_DPI=144: laid out as for that DPI (for trying it) */
            if (GetEnvironmentVariable("STAR93_DPI", t, sizeof t) && atoi(t) >= 96 && atoi(t) <= 480) dpi = atoi(t); }
        if (dpi < 96) dpi = 96;
    }
    app_look_init();
    {   int r = install_cmdline(cmd);                    /* Setup (INSTALL.C): the program's other job, then done */
        if (r >= 0) return r; }
    icon = LoadIcon(inst, MAKEINTRESOURCE(IDI_STAR));
    STAGE(8, "the icon");
    if (!reg("StarStereoFrame", FrameProc, (HBRUSH)(COLOR_APPWORKSPACE + 1), icon) ||
        !reg("StarStereoNet", NetProc, NULL, icon) || !reg("StarStereoTree", TreeProc, NULL, NULL) || !work_register() || !text_register() || !con_register() || !chart_register() || !props_register() || !tool_register() || !lprops_register() ||
        !reg("StarStereoBar", BarProc, NULL, NULL) || !reg("StarStereoStatus", StatusProc, NULL, NULL) || !table_register(icon)) return 1;
    STAGE(1, "the window classes");
    menu = LoadMenu(inst, MAKEINTRESOURCE(IDR_MENU));
    acc = LoadAccelerators(inst, MAKEINTRESOURCE(IDR_ACCEL));
    LoadString(inst, IDS_READY, status_text, sizeof status_text);
    STAGE(2, "the menu and the keys");
    ini_open();                                          /* STAR93.INI: what was there last time */
    proj = ini_int("Projection", ST_EQUAL_AREA) ? ST_EQUAL_ANGLE : ST_EQUAL_AREA;
    smooth_lines = ini_int("SmoothLines", -1);
    show_bar = ini_int("Toolbar", 1) != 0; show_status = ini_int("StatusBar", 1) != 0;
    ini_str("ReportTemplate", report_tpl, sizeof report_tpl);   /* (the template reports are made by: "" StarStereo's own) */
    {   int x = ini_int("X", -32000), y = ini_int("Y", -32000), wd = ini_int("Width", DPX(820)), ht = ini_int("Height", DPX(600));
        if (wd < 200 || ht < 150) { wd = DPX(820); ht = DPX(600); }
        frame = CreateWindow("StarStereoFrame", PRODUCT, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             x == -32000 ? CW_USEDEFAULT : x, x == -32000 ? CW_USEDEFAULT : y, wd, ht, NULL, menu, inst, NULL);
        if (frame && ini_int("Maximized", 0) && show == SW_SHOWNORMAL) show = SW_SHOWMAXIMIZED;
    }
    recent_menu();
    if (!frame) return 1;
    STAGE(3, "the frame created");
    app_title_theme(frame);
    DragAcceptFiles(frame, TRUE);                        /* (files dropped on it: DROP_FILES) */
    {   const char *q;                                   /* /PIPE: no window at all -- commands on stdin (CONSOLE.C con_pipe) */
        for (q = cmd; *q; q++) if ((q == cmd || q[-1] == ' ') && (q[0] == '/' || q[0] == '-') && !strnicmp(q + 1, "PIPE", 4) && (q[5] == 0 || q[5] == ' ')) pipe_mode = 1;
        if (pipe_mode) show = SW_HIDE; }
    ShowWindow(frame, show);
    UpdateWindow(frame);
    STAGE(4, "the frame shown");
    data_new();
    res_hook = res_news;                                 /* (a result's account changed, or it went: its tabs follow) */
    res_charts_many = 1;                                 /* (each chart its own tab, beside the net) */
    tools_define();                                      /* (the tools as panels) */
    tool_def(T_CORE, IDD_CORE, (DLGPROC)CoreDlg, "Oriented Core", "&Run", do_core_go);
    ssd_layout_out = work_layout_text; ssd_layout_in = work_layout_load;   /* (the workspace kept with the document) */
    make_panels();
    work_reset();                                        /* the layers, the net, the table: where a document starts them */
    /* the command line: files to open, the first as the document, the rest as layers on it (quotes allowed) */
    {   int first = 1, want_run = 0, want_listen = 0;
        static char script[260];
        for (;;) {
            size_t k = 0;
            while (*cmd == ' ') cmd++;
            if (!*cmd) break;
            if (*cmd == '"') { cmd++; while (*cmd && *cmd != '"' && k < sizeof file - 1) file[k++] = *cmd++; if (*cmd) cmd++; }
            else while (*cmd && *cmd != ' ' && k < sizeof file - 1) file[k++] = *cmd++;
            file[k] = 0;
            if ((file[0] == '/' || file[0] == '-') && (file[1] == 'M' || file[1] == 'm') && !file[2]) { measure = 1; continue; }   /* /M: the timings on the status line (the slow-machine check) */
            if ((file[0] == '/' || file[0] == '-') && !lstrcmpi(file + 1, "RUN")) { want_run = 1; continue; }   /* /RUN SCRIPT: STAR30's switch, the script in the console */
            if ((file[0] == '/' || file[0] == '-') && !lstrcmpi(file + 1, "PIPE")) continue;
            if ((file[0] == '/' || file[0] == '-') && !lstrcmpi(file + 1, "STRICT")) { gcs_strict = 1; continue; }   /* (scripts strict: GCS.H) */
            if ((file[0] == '/' || file[0] == '-') && !lstrcmpi(file + 1, "LISTEN")) { want_listen = 1; continue; }   /* (LIVE.C: driven from the start) */
            if (want_run == 1) { sprintf(script, "\"%.200s\"", file); want_run = 2; continue; }
            if (want_run == 2 && strchr(file, '=') && strlen(script) + strlen(file) + 2 < sizeof script) { strcat(script, " "); strcat(script, file); continue; }   /* (the script's parameters: name=value) */
            load(file, first);
            first = 0;
        }
        if (first) open_net();
        if (pipe_mode) { con_pipe(); return 0; }         /* (a pipe session: over when its stdin is; nothing saved) */
        if (want_listen) { char t[200]; live_start(t); set_status(t); con_print(t); }
        if (want_run == 2) con_run(script);
    }
    STAGE(5, "the net window");
    while (GetMessage(&mg, NULL, 0, 0)) {
#ifdef STAR_TRACE
        if (stop_at == 6 && mg.message == WM_PAINT) { static int np = 0; if (++np > 20) STAGE(6, "twenty paints"); }
#endif
        if (mg.message == WM_CHAR && mg.wParam == ':') {    /* ':' -- STAR30's key for its command line: the console (not while typing in a field) */
            char cls[16];
            HWND f = GetFocus();
            if (!f || !GetClassName(f, cls, sizeof cls) || lstrcmpi(cls, "Edit")) { con_open(); continue; }
        }
        {   HWND pf = props_form();                      /* the Properties form: Tab and Enter, as a modeless dialog's */
            if (pf && (mg.hwnd == pf || IsChild(pf, mg.hwnd)) && IsDialogMessage(pf, &mg)) continue;
            if ((pf = tool_form_of(mg.hwnd)) != 0 && IsDialogMessage(pf, &mg)) continue;
            if ((pf = lprops_form_of(mg.hwnd)) != 0 && IsDialogMessage(pf, &mg)) continue; }   /* (a tool's, the same) */
        /* (a cell being edited keeps its keys: Ctrl+Z there undoes the typing, not the data) */
        if (GetFocus() == table_editor() && table_editor() || !TranslateAccelerator(frame, acc, &mg)) {
            TranslateMessage(&mg);
            DispatchMessage(&mg);
        }
    }
    return (int)mg.wParam;
}
