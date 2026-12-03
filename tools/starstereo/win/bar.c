/*
 * BAR.C -- our toolbar and status bar (Windows 3.1 lends none).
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

static int SC(int v);
static int btn_x(int i) { int x = SC(4), k; for (k = 0; k < i; k++) x += SC(BTN[k].glyph == GL_GAP ? 8 : 25); return x; }
static int btn_at(int x, int y)
{
    int i;
    if (y < SC(3) || y > SC(25)) return -1;
    for (i = 0; i < NBTN; i++) if (BTN[i].glyph != GL_GAP && x >= btn_x(i) && x < btn_x(i) + SC(23)) return i;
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
static void glyph_pw(HDC dc, int g, int x, int y, int pw)   /* (pw: the pens' width -- 0, a pixel; 1, a 16th of a scaled glyph) */
{
    HPEN ink = CreatePen(PS_SOLID, pw, RGB(0, 0, 0)), navy = CreatePen(PS_SOLID, pw, RGB(0, 0, 128)), red = CreatePen(PS_SOLID, pw, RGB(200, 0, 0));
    HPEN teal = CreatePen(PS_SOLID, pw, RGB(0, 128, 128)), orange = CreatePen(PS_SOLID, pw, RGB(230, 130, 0)), old;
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
static void glyph(HDC dc, int g, int x, int y) { glyph_pw(dc, g, x, y, 0); }
/* the toolbar as the theme's: its glyphs 24 pixels at 96 dpi (and in proportion at any other, not only a whole
   multiple), on buttons to match -- a Windows of 1993 drew them 16, which on today's screens is small. SC: a size
   designed in 16ths of a glyph, in pixels; without the theme (Windows 3.1 to 2000, the classic look) the 1993 bar */
static int tb_px(void) { return DPX(24); }
static int SC(int v) { return app_themed() || app_high_contrast() ? (int)(((long)v * tb_px() + 8) / 16) : v * KS; }
int app_bar_h(void) { return SC(28); }

/* a glyph antialiased, at any size: drawn four times over at its 16-unit coordinates (a mapping mode doing the
   scaling, its pens a 16th of the glyph wide, as the 1993 ones were at 16), on magenta, then each 4 x 4 block
   averaged -- the share of it not magenta the pixel's coverage, their mean its colour. All the glyphs at once, in one
   bitmap, the first time the bar is painted at a size; kept */
#define AA_M 4                                           /* (a margin, in 16ths: the great circles' arcs reach past the box) */
static DWORD *aa_cache;                                  /* GL_GAP glyphs, aa_px x aa_px each: (coverage << 24) | RGB */
static int aa_px;                                        /* (the canvas: the glyph and its margins, 24 units) */
static void *dib32(HDC dc, int w, int h, HBITMAP *bm)    /* a 32-bit top-down DIB section */
{
    BITMAPINFO bi;
    void *bits = 0;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    *bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!*bm) return 0;
    if (!bits) { DeleteObject(*bm); *bm = 0; }
    return bits;
}
static int aa_build(HDC dc, int px)
{
    int big = px * 4, g, i, j, a, b;
    HDC mem;
    HBITMAP dib, old;
    const BYTE *p;
    RECT r;
    HBRUSH mg;
    free(aa_cache); aa_cache = 0; aa_px = 0;
    if (!(aa_cache = (DWORD *)malloc((size_t)GL_GAP * px * px * sizeof(DWORD)))) return 0;
    mem = CreateCompatibleDC(dc);
    if (!(p = (const BYTE *)dib32(dc, big, big * GL_GAP, &dib))) { DeleteDC(mem); free(aa_cache); aa_cache = 0; return 0; }
    old = (HBITMAP)SelectObject(mem, dib);
    r.left = r.top = 0; r.right = big; r.bottom = big * GL_GAP;
    mg = CreateSolidBrush(RGB(255, 0, 255)); FillRect(mem, &r, mg); DeleteObject(mg);
    SetMapMode(mem, MM_ANISOTROPIC);
    SetWindowExtEx(mem, 16 + 2 * AA_M, 16 + 2 * AA_M, NULL); SetViewportExtEx(mem, big, big, NULL);
    for (g = 0; g < GL_GAP; g++) { SetViewportOrgEx(mem, 0, g * big, NULL); glyph_pw(mem, g, AA_M, AA_M, 1); }
    SetMapMode(mem, MM_TEXT); SetViewportOrgEx(mem, 0, 0, NULL);
    GdiFlush();
    for (g = 0; g < GL_GAP; g++) for (j = 0; j < px; j++) for (i = 0; i < px; i++) {
        long rr = 0, gg = 0, bl = 0, n = 0;
        for (b = 0; b < 4; b++) for (a = 0; a < 4; a++) {
            const BYTE *q = p + 4 * ((long)(g * big + 4 * j + b) * big + (4 * i + a));   /* (B, G, R, 0) */
            if (q[0] == 255 && q[1] == 0 && q[2] == 255) continue;
            bl += q[0]; gg += q[1]; rr += q[2]; n++;
        }
        aa_cache[((long)g * px + j) * px + i] = n ? ((DWORD)(n * 255 / 16) << 24) | ((DWORD)(rr / n) << 16) | ((DWORD)(gg / n) << 8) | (DWORD)(bl / n) : 0;
    }
    SelectObject(mem, old); DeleteObject(dib); DeleteDC(mem);
    aa_px = px;
    return 1;
}
/* a glyph laid over a 32-bit picture (w x h) with its box at x, y */
static void glyph_blend(DWORD *pic, int w, int h, int g, int x, int y)
{
    int px = aa_px, i, j, k, sh, hc = app_high_contrast();
    COLORREF fc = GetSysColor(COLOR_BTNTEXT);
    DWORD fg = ((DWORD)GetRValue(fc) << 16) | ((DWORD)GetGValue(fc) << 8) | GetBValue(fc);   /* (the DIB's 0RGB) */
    x -= tb_px() * AA_M / 16; y -= tb_px() * AA_M / 16;  /* (the canvas's margin, round the glyph) */
    for (j = 0; j < px; j++) {
        if (y + j < 0 || y + j >= h) continue;
        for (i = 0; i < px; i++) {
            DWORD s = aa_cache[((long)g * px + j) * px + i], a = s >> 24, *d, o = 0;
            if (!a || x + i < 0 || x + i >= w) continue;
            if (hc) {                                    /* high contrast: the glyph's lines in the button text's colour,
                                                            its light fills left out -- an outline, seen on any face */
                long luma = (((s >> 16) & 255) * 3 + ((s >> 8) & 255) * 6 + (s & 255)) / 10;
                if (luma >= 160) continue;
                s = (s & 0xFF000000UL) | fg;
            }
            d = &pic[(long)(y + j) * w + x + i];
            for (sh = 0; sh < 24; sh += 8) { k = (int)((((s >> sh) & 255) * a + ((*d >> sh) & 255) * (255 - a) + 127) / 255); o |= (DWORD)k << sh; }
            *d = o;
        }
    }
}
LRESULT CALLBACK BarProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT rc;
        int i, x, in;
        HANDLE th = app_theme_open(w, L"TOOLBAR"), mb = th ? app_theme_open(w, L"MENU") : NULL;
        GetClientRect(w, &rc);
        if (th || app_high_contrast()) {                 /* themed: one strip with the menu bar, flat buttons -- painted off
                                                            the screen in one 32-bit picture, the glyphs blended into it, then
                                                            copied once. High contrast (no theme then): the same, on the
                                                            system's face, the buttons framed in its highlight */
            HDC scr = dc, mem = CreateCompatibleDC(dc);
            HBITMAP pic, old;
            DWORD *bits = (DWORD *)dib32(dc, rc.right > 0 ? rc.right : 1, rc.bottom > 0 ? rc.bottom : 1, &pic);
            int gx[64], gg[64], ng = 0;
            old = bits ? (HBITMAP)SelectObject(mem, pic) : 0;
            if (bits) dc = mem;
            if (aa_px != tb_px() * (16 + 2 * AA_M) / 16) aa_build(scr, tb_px() * (16 + 2 * AA_M) / 16);
            if (!app_theme_draw(mb, dc, 7 /* MENU_BARBACKGROUND */, 1, &rc)) FillRect(dc, &rc, (HBRUSH)(COLOR_BTNFACE + 1));
            for (i = 0; i < NBTN; i++) {
                RECT b;
                int st;
                x = btn_x(i);
                if (BTN[i].glyph == GL_GAP) {
                    b.left = x + SC(2); b.right = x + SC(6); b.top = SC(4); b.bottom = SC(24);
                    if (!app_theme_draw(th, dc, 5 /* TP_SEPARATOR */, 1, &b)) {   /* (high contrast: a line) */
                        RECT l = b; l.left = (b.left + b.right) / 2; l.right = l.left + 1;
                        FillRect(dc, &l, (HBRUSH)(COLOR_BTNTEXT + 1));
                    }
                    continue;
                }
                b.left = x; b.top = SC(3); b.right = x + SC(23); b.bottom = SC(25);
                st = btn_down(i) ? (i == hot ? 6 : 5) : (i == pressed && i == hot) ? 3 : i == hot ? 2 : 1;   /* (TS_ states) */
                if (st != 1 && !app_theme_draw(th, dc, 1 /* TP_BUTTON */, st, &b)) {   /* (high contrast: framed --
                                                            once when the mouse is over it, twice when it's on) */
                    HBRUSH hb = CreateSolidBrush(GetSysColor(COLOR_HIGHLIGHT));
                    RECT b2 = b;
                    FrameRect(dc, &b, hb);
                    if (st >= 3) { InflateRect(&b2, -1, -1); FrameRect(dc, &b2, hb); }
                    DeleteObject(hb);
                }
                if (ng < 64) { gx[ng] = x + SC(3) + (SC(16) - tb_px()) / 2; gg[ng++] = i; }
            }
            if (bits) {
                GdiFlush();
                for (i = 0; i < ng; i++) if (aa_cache) glyph_blend(bits, rc.right, rc.bottom, BTN[gg[i]].glyph, gx[i], SC(6)); else glyph(dc, BTN[gg[i]].glyph, gx[i], SC(6));
                BitBlt(scr, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
                SelectObject(mem, old); DeleteObject(pic);
            } else for (i = 0; i < ng; i++) glyph(dc, BTN[gg[i]].glyph, gx[i], SC(6));
            DeleteDC(mem);
            dc = scr;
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
LRESULT CALLBACK StatusProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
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
