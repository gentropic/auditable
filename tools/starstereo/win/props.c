/*
 * PROPS.C -- the Properties panel: the selected result's settings, in a form that stays (no modal dialog to dismiss),
 * and its notes. Apply computes the result again, in place, with what the form says (RESULT.H's res_into) -- and the
 * console says it as the command that does the same. The Analysis menu opens a new one here: the form, empty of a
 * result, its button Compute. Text-only results (the statistics, the stress ...) show their notes alone.
 *
 * The forms are the dialogs' own procedures (TOOLS.C), made as children (IDD_P*: narrow, for the layers' column); a
 * child's OK is Apply. Keys reach them through IsDialogMessage (Tab, Enter) as a modeless dialog's do on 3.1.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "data.h"
#include "doc.h"
#include "result.h"
#include "tools.h"

#define WM_PROPS_REBUILD (WM_USER + 41)

HWND propswin = 0;
static HWND hdr, form, nlab, notes;
static HFONT ui;
static int pkind = -1;                     /* the form's kind (RK_); -1 none */
static int puid = 0;                       /* the result shown (its uid); 0: a new one, or none */
static int pnew = 0;                       /* a new analysis: the form's button is Compute */
static int want_uid = 0, want_kind = -1, want_new = 0;   /* (a rebuild posted: what to show then) */

static int res_of(int uid) { int i; for (i = 0; i < nres; i++) if (results[i].uid == uid) return i; return -1; }
static const char *kind_name(int k) { return k == RK_KIN ? "slope analysis" : k == RK_ROSE ? "rose diagram" : k == RK_HIST ? "histogram" : k == RK_UNC ? "uncertainty" : "result"; }

static void place(void)
{
    RECT rc, fr;
    int y, fh = 0;
    if (!propswin) return;
    GetClientRect(propswin, &rc);
    MoveWindow(hdr, DPX(4), DPX(4), rc.right - DPX(8), DPX(46), TRUE);
    y = DPX(52);
    if (form) { GetWindowRect(form, &fr); fh = fr.bottom - fr.top; MoveWindow(form, 0, y, fr.right - fr.left, fh, TRUE); y += fh + DPX(4); }
    ShowWindow(nlab, puid && !pnew ? SW_SHOW : SW_HIDE);
    ShowWindow(notes, puid && !pnew ? SW_SHOW : SW_HIDE);
    MoveWindow(nlab, DPX(6), y, rc.right - DPX(12), DPX(16), TRUE);
    MoveWindow(notes, DPX(4), y + DPX(18), rc.right - DPX(8), rc.bottom - y - DPX(22) > DPX(30) ? rc.bottom - y - DPX(22) : DPX(30), TRUE);
}

/* the panel's contents: result ri's (its form, if it has settings; its notes), a new one's form (kind), or nothing */
static void build(int ri, int kind, int isnew)
{
    char t[200];
    HWND f0 = GetFocus();
    int had = f0 && propswin && IsChild(propswin, f0) && f0 != notes;   /* (the typing was in the form: it stays there) */
    SendMessage(propswin, WM_SETREDRAW, FALSE, 0);       /* (the old form on screen until the new one is whole: no blank) */
    if (form) { DestroyWindow(form); form = 0; }
    pkind = -1; puid = 0; pnew = 0;
    if (kind == -2) {                                    /* the active layer's properties */
        form = app_layer_form(propswin);
        sprintf(t, "%.40s\n%ld planes, %ld lines", app_dataset_name(), nplanes, nlines);
    } else if (isnew) {
        pkind = kind; pnew = 1;
        form = tools_form(kind, -1, propswin);
        sprintf(t, "A new %s, of %.60s.\nSet it, then Compute.", kind_name(kind), app_dataset_name());
        if (form) SetDlgItemText(form, IDOK, "&Compute");
    } else if (ri >= 0 && ri < nres) {
        result *R = &results[ri];
        puid = R->uid;
        if (R->pay) { pkind = R->kind; form = tools_form(R->kind, ri, propswin); }
        sprintf(t, "%.40s\nof %.40s%s%s", R->name, R->ds >= 0 && R->ds < ndocs ? ds_name[R->ds] : app_dataset_name(),
                res_stale(ri) ? (R->pay ? "\nstale: Apply computes it again" : "\nstale: the data changed since") : "",
                R->omit ? "\nleft out of the report" : "");
        SetWindowText(notes, R->notes ? R->notes : "");
    } else strcpy(t, "Select a result in the layers to see its settings and notes; the Analysis menu starts a new one.");
    ui_text(t); SetWindowText(hdr, t);
    if (form) ShowWindow(form, SW_SHOW);
    place();
    SendMessage(propswin, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(propswin, NULL, NULL, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
    if ((isnew || had) && form) {                        /* (a new one, or Apply pressed: the typing in its first box) */
        HWND f = GetNextDlgTabItem(form, NULL, FALSE);
        if (f) { SetFocus(f); SendMessage(f, EM_SETSEL, 0, -1); }
    }
}

/* the notes kept (the box left): into the result, the document changed */
static void keep_notes(void)
{
    char t[2000];
    int ri;
    if (!puid || pnew || (ri = res_of(puid)) < 0) return;
    GetWindowText(notes, t, sizeof t);
    if (!strcmp(t, results[ri].notes ? results[ri].notes : "")) return;
    res_notes(ri, t);
    changed = 1;
    app_tree_refresh();
}

static LRESULT CALLBACK PropsProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_SIZE: place(); return 0;
    case WM_COMMAND:
        if ((HWND)lp == notes && HIWORD(wp) == EN_KILLFOCUS) keep_notes();
        return 0;
    case WM_PROPS_REBUILD: build(want_uid ? res_of(want_uid) : -1, want_kind, want_new); return 0;
    case WM_CTLCOLORDLG:                                 /* (the form's, passed up: the panel's face throughout) */
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORSTATIC:                              /* (the header: the panel's face, as a dialog's) */
        SetBkColor((HDC)wp, GetSysColor(COLOR_BTNFACE)); SetTextColor((HDC)wp, GetSysColor(COLOR_BTNTEXT));
        {   static HBRUSH face = 0;                      /* (one, made once: the system's face) */
            if (!face) face = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
            return (LRESULT)face; }
    case WM_ERASEBKGND: {
        RECT rc;
        HBRUSH b = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
        GetClientRect(w, &rc); FillRect((HDC)wp, &rc, b); DeleteObject(b);
        return 1;
    }
    }
    return DefWindowProc(w, m, wp, lp);
}

int props_register(void)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = PropsProc; wc.hInstance = hinst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = "StarStereoProps";
    return RegisterClass(&wc) != 0;
}

void props_make(void)
{
    if (propswin) return;
    propswin = CreateWindow("StarStereoProps", "Properties", WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_BORDER, 0, 0, 0, 0, workwin, NULL, hinst, NULL);
    if (!propswin) return;
    ui = CreateFont(-DPX(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face());
    hdr = CreateWindow("STATIC", "", WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 0, 0, propswin, NULL, hinst, NULL);
    nlab = CreateWindow("STATIC", "Notes:", WS_CHILD | SS_LEFT, 0, 0, 0, 0, propswin, NULL, hinst, NULL);
    notes = CreateWindow("EDIT", "", WS_CHILD | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_TABSTOP, 0, 0, 0, 0, propswin, (HMENU)2, hinst, NULL);
    SendMessage(hdr, WM_SETFONT, (WPARAM)ui, 0); SendMessage(nlab, WM_SETFONT, (WPARAM)ui, 0); SendMessage(notes, WM_SETFONT, (WPARAM)ui, 0);
    SendMessage(notes, EM_LIMITTEXT, (WPARAM)1900, 0);
    work_panel(TAB_PROPS, propswin, "Properties", 1);
    build(-1, -1, 0);
}

/* what the panel shows (posted: never from inside the form being replaced) */
static void ask(int ri, int kind, int isnew)
{
    want_uid = ri >= 0 && ri < nres ? results[ri].uid : 0; want_kind = kind; want_new = isnew;
    if (propswin) PostMessage(propswin, WM_PROPS_REBUILD, 0, 0);
}
void props_show_layer(void) { if (propswin) ask(-1, -2, 0); }
void props_layer_heading(void)                           /* a layer's Apply: the heading again (its name may have changed), the form kept */
{
    char t[200];
    if (!propswin || pkind != -1 || puid || pnew || !form) return;
    sprintf(t, "%.40s\n%ld planes, %ld lines", app_dataset_name(), nplanes, nlines);
    ui_text(t); SetWindowText(hdr, t);
}
void props_layer(void) { props_make(); ask(-1, -2, 0); work_show(TAB_PROPS); }
void props_show(int ri) { if (ri >= 0 && puid && ri < nres && results[ri].uid == puid && !pnew) return; ask(ri, -1, 0); }
void props_new(int kind)                                 /* Analysis > ...: a new one's form, in the panel brought forward */
{
    props_make();
    ask(-1, kind, 1);
    work_show(TAB_PROPS);
}
void props_open(void) { props_make(); work_show(TAB_PROPS); }
void props_notes(int ri)                                 /* a result's Notes...: the panel, the notes box */
{
    props_make();
    ask(ri, -1, 0);
    work_show(TAB_PROPS);
    SetFocus(notes);
}

/* the form's Apply (or Compute): the result computed again with its settings -- or the new one made -- then shown */
void props_apply(void)
{
    int ri = puid && !pnew ? res_of(puid) : -1, k = pkind;
    if (k < 0) return;
    keep_notes();
    tools_form_go(k, ri);
    ask(ri >= 0 ? ri : res_made >= 0 && res_made < nres && results[res_made].kind == k ? res_made : -1, -1, 0);
}

/* RESULT.H's news: the result shown changed (its header again) or went (the panel empty) */
void props_news(int what, int uid)
{
    if (!uid || uid != puid || pnew) return;
    ask(what ? res_of(uid) : -1, -1, 0);
}

HWND props_form(void) { return form; }

/* another scale: the panel's font again */
void props_rescale(void)
{
    HFONT n;
    if (!propswin || !ui) return;
    n = CreateFont(-DPX(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face());
    SendMessage(hdr, WM_SETFONT, (WPARAM)n, TRUE); SendMessage(nlab, WM_SETFONT, (WPARAM)n, TRUE); SendMessage(notes, WM_SETFONT, (WPARAM)n, TRUE);
    DeleteObject(ui); ui = n;
}
