/*
 * LPROPS.C -- a layer's properties in a window of their own, bound to that layer. The Properties panel follows the
 * selection (PROPS.C); one of these stays with the layer it was opened from -- its right-click Properties..., or a
 * double click on its row -- whatever is selected after. Several can be open: two layers' looks side by side.
 *
 * Each is a panel of the workspace (floating, sized to its form; dock it anywhere), its tab "NAME (properties)". The
 * form is the panel's own (IDD_PLAYER, LAYERS.C's LayerDlg), told which layer by its uid -- a layer keeps its uid while
 * layers move up and down and others go. Apply redraws, and the other forms showing that layer are filled again. A
 * window whose layer is removed closes; Escape in it closes it.
 *
 * The tabs: TAB_LPROP0 + a slot (NLPROP of them), between the tools' and the texts' -- not by uid, because the tabs
 * past TAB_CHART0 are taken for figures.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "doc.h"
#include "app.h"

typedef struct { int uid; HWND host, form; } lprop;
static lprop lp[NLPROP];

static int slot_of_form(HWND d) { int k; for (k = 0; k < NLPROP; k++) if (lp[k].form && lp[k].form == d) return k; return -1; }

static LRESULT CALLBACK HostProc(HWND w, UINT m, WPARAM wp, LPARAM lp_)
{
    int k;
    switch (m) {
    case WM_ERASEBKGND: { RECT rc; HBRUSH b = CreateSolidBrush(GetSysColor(COLOR_BTNFACE)); GetClientRect(w, &rc); FillRect((HDC)wp, &rc, b); DeleteObject(b); return 1; }
    case WM_CTLCOLORDLG: case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: {   /* (the form's, passed up: the panel's face) */
        static HBRUSH face = 0;
        if (!face) face = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
        SetBkColor((HDC)wp, GetSysColor(COLOR_BTNFACE)); SetTextColor((HDC)wp, GetSysColor(COLOR_BTNTEXT));
        return (LRESULT)face;
    }
    case WM_SETFOCUS:
        for (k = 0; k < NLPROP; k++) if (lp[k].host == w && lp[k].form) { HWND f = GetNextDlgTabItem(lp[k].form, NULL, FALSE); SetFocus(f ? f : lp[k].form); }
        return 0;
    }
    return DefWindowProc(w, m, wp, lp_);
}

int lprops_register(void)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = HostProc; wc.hInstance = hinst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = "StarStereoLayerProps";
    return RegisterClass(&wc) != 0;
}

static void title(int k)
{
    char t[64];
    int li = doc_layer_by_uid(lp[k].uid);
    if (li < 0) return;
    sprintf(t, "%.40s (properties)", ds_name[layers[li].ds]);
    work_title(TAB_LPROP0 + k, t);
}
/* slot k's form made again (its layer's settings as they are now): drawn once, whole */
static void fill(int k)
{
    RECT fr;
    SendMessage(lp[k].host, WM_SETREDRAW, FALSE, 0);
    if (lp[k].form) { DestroyWindow(lp[k].form); lp[k].form = 0; }
    lp[k].form = app_layer_form_for(lp[k].host, lp[k].uid);
    if (lp[k].form) {
        GetWindowRect(lp[k].form, &fr);
        MoveWindow(lp[k].form, 0, 0, fr.right - fr.left, fr.bottom - fr.top, FALSE);
        ShowWindow(lp[k].form, SW_SHOW);
    }
    SendMessage(lp[k].host, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(lp[k].host, NULL, NULL, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
}

/* layer li's properties window: brought forward if it is open; else opened, floating */
void lprops_open(int li)
{
    int k, uid;
    RECT fr;
    if (li < 0 || li >= nlayers) return;
    uid = layers[li].uid;
    for (k = 0; k < NLPROP; k++) if (lp[k].uid == uid && lp[k].host && IsWindowVisible(lp[k].host)) { work_show(TAB_LPROP0 + k); return; }
    for (k = 0; k < NLPROP; k++) if (!lp[k].host || !IsWindowVisible(lp[k].host)) break;   /* (a free slot: never used, or closed) */
    if (k == NLPROP) { app_status("eight properties windows are open already: close one"); return; }
    if (!lp[k].host) {
        lp[k].host = CreateWindow("StarStereoLayerProps", "Properties", WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 0, 0, workwin, NULL, hinst, NULL);
        if (!lp[k].host) return;
        work_panel(TAB_LPROP0 + k, lp[k].host, "Properties", 1);
    }
    lp[k].uid = uid;
    fill(k);
    if (!lp[k].form) { app_status("that form couldn't be made"); return; }
    title(k);
    GetWindowRect(lp[k].form, &fr);
    work_float_new(TAB_LPROP0 + k, fr.right - fr.left, fr.bottom - fr.top);
    {   HWND f = GetNextDlgTabItem(lp[k].form, NULL, FALSE); if (f) SetFocus(f); }
}

/* layer uid's settings changed (an Apply somewhere): its windows filled again, but not `except` (the form applied: it
   holds what was typed); their tabs named again. 0: every layer's */
void lprops_changed(int uid, HWND except)
{
    int k;
    for (k = 0; k < NLPROP; k++) {
        if (!lp[k].host || !IsWindowVisible(lp[k].host) || (uid && lp[k].uid != uid)) continue;
        if (lp[k].form != except) fill(k);
        title(k);
    }
}

/* the layers changed (removed, a document opened): a window whose layer is gone closes */
void lprops_sync(void)
{
    int k;
    for (k = 0; k < NLPROP; k++)
        if (lp[k].host && IsWindowVisible(lp[k].host) && doc_layer_by_uid(lp[k].uid) < 0) work_close(TAB_LPROP0 + k);
}

/* a bound form's layer uid (0: not one of these -- the panel's, which follows the selection) */
int lprops_uid_of(HWND d) { int k = slot_of_form(d); return k >= 0 ? lp[k].uid : 0; }
/* the form's Escape: its window closed */
void lprops_close(HWND d) { int k = slot_of_form(d); if (k >= 0) work_close(TAB_LPROP0 + k); }
/* the bound form a window is in (IsDialogMessage for it: Tab, Enter), or 0 */
HWND lprops_form_of(HWND h)
{
    int k;
    for (k = 0; k < NLPROP; k++) if (lp[k].form && (h == lp[k].form || IsChild(lp[k].form, h))) return lp[k].form;
    return 0;
}
