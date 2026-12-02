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
