/*
 * LAYERS.C -- the layers' panel: the layer tree (groups, layers, results), its rows drawn, its menus, and
 * the layer's and the group's properties.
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

/* ---------------------------------------------------------------- the layer list (left of the net) */
#define IDC_LIST 3001
static WNDPROC list_old;
static void layer_menu(HWND w, LPARAM lp);
static void group_menu(HWND w, LPARAM lp);

/* the list is the layer tree (DOC.H groups), top first: a row a group or a layer, indented by its depth. cur_group:
   the group whose row is the selection (-1: a layer's -- the active one's) */
#define MAXROW (MAXDS + MAXGRP + MAXRES)
static tree_row trow[MAXROW];                /* (isgroup: 0 a layer, 1 a group, 2 a result -- index: a result's) */
int ntrow, cur_group = -1;
#define TREE_IN DPX(14)                  /* a level's indent */
void list_fill(void)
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
/* a check box in the list: st 0 off, 1 some (a group with some of its layers shown: the third state), 2 on. As the
   Windows it runs on draws one -- the theme's (XP on: Windows 11's rounded tick, its accent, its dark mode); else
   DrawFrameControl's tick (95, NT 4, 2000); else, on Windows 3.1 and in the classic look, as 3.1 drew it: a cross,
   and a grey square for "some" */
typedef BOOL (WINAPI *dfc_fn)(HDC, LPRECT, UINT, UINT);
/* the theme's parts for the list, opened once (not for each row of each paint) and let go when the theme changes */
static HANDLE th_btn, th_lv;
static int th_got;
static void list_themes(HWND w) { if (!th_got) { th_got = 1; th_btn = app_theme_open(w, L"BUTTON"); th_lv = app_theme_open(w, L"Explorer::ListView"); } }
static void list_themes_drop(void) { app_theme_close(th_btn); app_theme_close(th_lv); th_btn = th_lv = NULL; th_got = 0; }
static void check_box(HWND w, HDC dc, RECT *b, int st, int light)
{
    static dfc_fn dfc;
    static int tried;
    HANDLE th;
    list_themes(w);
    th = th_btn;
    if (th) {
        int part = st == 2 ? 5 : st == 1 ? 9 : 1, ok;     /* (CBS_CHECKED / MIXED / UNCHECKED, normal) */
        RECT q = *b;
        SIZE z;
        if (app_theme_size(th, dc, 3, part, &z) && z.cx > 0 && z.cy > 0) {   /* (its own size, centred where ours was: squeezed, the tick thins) */
            q.left = (b->left + b->right - z.cx) / 2; q.top = (b->top + b->bottom - z.cy) / 2; q.right = q.left + z.cx; q.bottom = q.top + z.cy;
        }
        ok = app_theme_draw(th, dc, 3 /* BP_CHECKBOX */, part, &q);
        if (ok) return;
    }
    if (!tried) { HMODULE u = GetModuleHandle("USER32.DLL"); tried = 1; if (u && !app_classic()) dfc = (dfc_fn)GetProcAddress(u, "DrawFrameControl"); }
    if (dfc) {
        RECT q = *b;
        if (dfc(dc, &q, 4 /* DFC_BUTTON */, (st == 1 ? 8 /* DFCS_BUTTON3STATE */ : 0 /* DFCS_BUTTONCHECK */) | (st ? 0x400 /* DFCS_CHECKED */ : 0) | 0x4000 /* DFCS_FLAT */)) return;
    }
    FillRect(dc, b, (HBRUSH)GetStockObject(WHITE_BRUSH));
    FrameRect(dc, b, (HBRUSH)GetStockObject(light ? GRAY_BRUSH : BLACK_BRUSH));
    if (st == 2) {
        HPEN pen = CreatePen(PS_SOLID, 0, RGB(0, 0, 0)), old = (HPEN)SelectObject(dc, pen);
        MoveToEx(dc, b->left + 2, b->top + 2, NULL); LineTo(dc, b->right - 2, b->bottom - 2);
        MoveToEx(dc, b->right - 3, b->top + 2, NULL); LineTo(dc, b->left + 1, b->bottom - 2);
        SelectObject(dc, old); DeleteObject(pen);
    } else if (st == 1) { RECT q = *b; InflateRect(&q, -DPX(3), -DPX(3)); FillRect(dc, &q, (HBRUSH)GetStockObject(GRAY_BRUSH)); }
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
    check_box(di->hwndItem, dc, &b, st, 0);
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
        check_box(di->hwndItem, dc, &b, R->shown ? 2 : 0, 1);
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
    HFONT f, of;
    char t[64];
    long pl, ln;
    int sel = (di->itemState & ODS_SELECTED) != 0, cy = (r.top + r.bottom) / 2, x0;
    if (di->itemID == (UINT)-1 || (int)di->itemID >= ntrow) return;
    x0 = r.left + trow[di->itemID].depth * TREE_IN;
    /* (a real brush: "COLOR_x + 1" passed as a brush works on 95 and NT, but on 3.1 only as a window class's) */
    {   HANDLE lv;
        list_themes(di->hwndItem);
        lv = th_lv;   /* the theme's selection, where there is one: a light
                                                                              tint, the text as it was -- Windows 11's lists */
        br = CreateSolidBrush(GetSysColor(sel && !lv ? COLOR_HIGHLIGHT : COLOR_WINDOW)); FillRect(dc, &r, br); DeleteObject(br);
        if (lv) {
            if (sel) app_theme_draw(lv, dc, 1 /* LVP_LISTITEM */, (di->itemState & ODS_FOCUS) || GetFocus() == di->hwndItem ? 3 : 5 /* LISS_SELECTED, _SELECTEDNOTFOCUS */, &r);
            sel = 0;                                     /* (the text in its own colour, over the tint) */
        }
    }
    if (trow[di->itemID].isgroup == 1) { group_row(di, trow[di->itemID].index, x0, sel); return; }
    if (trow[di->itemID].isgroup == 2) { result_row(di, trow[di->itemID].index, x0, sel); return; }
    L = &layers[trow[di->itemID].index];
    /* the checkbox: is it shown */
    b.left = x0 + DPX(5); b.top = cy - DPX(6); b.right = b.left + DPX(12); b.bottom = b.top + DPX(12);
    check_box(di->hwndItem, dc, &b, L->visible ? 2 : 0, 0);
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

/* ---------------------------------------------------------------- the layers' panel: the list, in a window of its own */
LRESULT CALLBACK TreeProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case 0x031A:                                         /* WM_THEMECHANGED: the list's parts opened again, as now */
        list_themes_drop();
        if (list) InvalidateRect(list, NULL, TRUE);
        break;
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
void result_command(int id)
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
BOOL CALLBACK GroupDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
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
HWND app_layer_form_for(HWND parent, int uid) { return app_form(IDD_PLAYER, parent, (DLGPROC)LayerDlg, (LPARAM)uid, 0); }
HWND app_layer_form(HWND parent) { return cur() ? app_form(IDD_PLAYER, parent, (DLGPROC)LayerDlg, 0, 0) : 0; }
void layer_props(void)
{
    if (!cur()) return;
    props_layer();                                       /* (in the Properties panel: no dialog) */
}

/* another scale: the list's rows as high as DPX says now (an owner-drawn list measures them once, when made) */
void layers_rescale(void) { list_themes_drop(); if (list) { SendMessage(list, LB_SETITEMHEIGHT, 0, DPX(20)); InvalidateRect(list, NULL, TRUE); } }   /* (and the theme's parts opened again: their sizes are the scale's) */
