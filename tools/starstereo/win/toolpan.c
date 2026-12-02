/*
 * TOOLPAN.C -- the tools as panels: Find Sets, Rotate, Weights, the Blind Zone, Slip and Dilation Tendency, Split by a
 * Column, Compare Two Groups, Set Spacing, Oriented Core, the Geometry calculator. Each was a modal dialog; now each
 * opens as a panel of the workspace (floating, sized to its form: dock it anywhere), its OK become Run, its Cancel
 * Close. It stays open: change a setting, Run again.
 *
 * The forms are the dialogs themselves -- their templates (STAR93.RC) and procedures (TOOLS.C, MAIN.C and its parts) -- the
 * template's popup style swapped for a child's as it is loaded, so there is no second copy to keep in step. A
 * procedure ends with tool_end (TOOLS.C and MAIN.C's parts define EndDialog as it): a dialog ends as ever; a panel's form runs
 * its tool (OK) or closes (Cancel). Made again at each opening, so its lists of columns are the active layer's.
 */
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include "app.h"

typedef struct {
    int dlg;                     /* its template */
    DLGPROC proc;                /* its procedure */
    const char *title, *run;     /* the panel's tab; the OK button's new label (0: as it is) */
    void (*go)(void);            /* what Run does (0: the form does it itself) */
    HWND host, form;
} tool;
static tool tl[NTOOL];
static int making = -1;          /* (the tool whose form is being made: WM_INITDIALOG comes before CreateDialog returns) */

void tool_def(int t, int dlg, DLGPROC proc, const char *title, const char *run, void (*go)(void))
{
    if (t < 0 || t >= NTOOL) return;
    tl[t].dlg = dlg; tl[t].proc = proc; tl[t].title = title; tl[t].run = run; tl[t].go = go;
}

static int tool_of(HWND d) { int t; for (t = 0; t < NTOOL; t++) if (tl[t].form && tl[t].form == d) return t; return making; }

/* every form's procedure, through this: its colours the panel's face (a child dialog's own is the window's white on the
   newer Windows), the rest its own */
static BOOL CALLBACK FormProc(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    int t = tool_of(d);
    if (m == WM_CTLCOLORDLG || m == WM_CTLCOLORSTATIC || m == WM_CTLCOLORBTN) {
        static HBRUSH face = 0;
        if (!face) face = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
        SetBkColor((HDC)wp, GetSysColor(COLOR_BTNFACE)); SetTextColor((HDC)wp, GetSysColor(COLOR_BTNTEXT));
        return (BOOL)face;
    }
    if (t < 0 || !tl[t].proc) return FALSE;
    return tl[t].proc(d, m, wp, lp);
}

static LRESULT CALLBACK HostProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_ERASEBKGND) { RECT rc; HBRUSH b = CreateSolidBrush(GetSysColor(COLOR_BTNFACE)); GetClientRect(w, &rc); FillRect((HDC)wp, &rc, b); DeleteObject(b); return 1; }
    if (m == WM_SETFOCUS) { int t; for (t = 0; t < NTOOL; t++) if (tl[t].host == w && tl[t].form) { HWND f = GetNextDlgTabItem(tl[t].form, NULL, FALSE); SetFocus(f ? f : tl[t].form); } return 0; }
    return DefWindowProc(w, m, wp, lp);
}

int tool_register(void)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = HostProc; wc.hInstance = hinst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = "StarStereoTool";
    return RegisterClass(&wc) != 0;
}

/* the form made from the dialog's template, as a child of the panel */
static HWND make_form(int t)
{
    HRSRC r = FindResource(hinst, MAKEINTRESOURCE(tl[t].dlg), RT_DIALOG);
    HGLOBAL g;
    DWORD n;
    void *src, *buf;
    DLGTEMPLATE *dt;
    HWND f;
    if (!r || !(g = LoadResource(hinst, r)) || !(src = LockResource(g))) return 0;
    n = SizeofResource(hinst, r);
    if (!(buf = malloc(n))) return 0;
    memcpy(buf, src, n);
    dt = (DLGTEMPLATE *)buf;
    dt->style = (dt->style & ~(WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | WS_VISIBLE | WS_BORDER | WS_DLGFRAME)) | WS_CHILD;
    making = t;
    f = CreateDialogIndirect(hinst, dt, tl[t].host, (DLGPROC)FormProc);
    making = -1;
    free(buf);
    return f;
}

/* a tool opened: its panel (made, or its form made again), floating where it was or new in the middle; brought forward */
void tool_open(int t)
{
    RECT fr;
    if (t < 0 || t >= NTOOL || !tl[t].proc) return;
    if (!tl[t].host) {
        tl[t].host = CreateWindow("StarStereoTool", tl[t].title, WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 0, 0, workwin, NULL, hinst, NULL);
        if (!tl[t].host) return;
        work_panel(TAB_TOOL0 + t, tl[t].host, tl[t].title, 1);
    }
    if (tl[t].form) { DestroyWindow(tl[t].form); tl[t].form = 0; }
    if (!(tl[t].form = make_form(t))) { app_status("that form couldn't be made"); return; }
    if (tl[t].run) SetDlgItemText(tl[t].form, IDOK, tl[t].run);
    SetDlgItemText(tl[t].form, IDCANCEL, "Close");
    GetWindowRect(tl[t].form, &fr);
    MoveWindow(tl[t].form, 0, 0, fr.right - fr.left, fr.bottom - fr.top, FALSE);
    ShowWindow(tl[t].form, SW_SHOW);
    work_float_new(TAB_TOOL0 + t, fr.right - fr.left, fr.bottom - fr.top);   /* (a float of its size, unless it is in the layout already) */
    {   HWND f = GetNextDlgTabItem(tl[t].form, NULL, FALSE); if (f) SetFocus(f); }
}

/* the form, ended: a dialog's way (EndDialog), or a panel's -- Run (r != 0) does the tool, Close takes the panel away */
void tool_end(HWND d, int r)
{
    int t;
    if (!(GetWindowLong(d, GWL_STYLE) & WS_CHILD)) { EndDialog(d, r); return; }
    for (t = 0; t < NTOOL; t++) if (tl[t].form == d) break;
    if (t == NTOOL) return;
    if (r) {
        if (tl[t].go) tl[t].go();
        if (tl[t].form) { HWND f = GetNextDlgTabItem(tl[t].form, NULL, FALSE); SetFocus(f ? f : tl[t].form); }   /* (the keyboard back in the form -- an account's new tab took it: Escape closes, Enter runs again) */
    }
    else work_close(TAB_TOOL0 + t);
}

/* the tool form a window is in (IsDialogMessage for it: Tab, Enter), or 0 */
HWND tool_form_of(HWND h)
{
    int t;
    for (t = 0; t < NTOOL; t++) if (tl[t].form && (h == tl[t].form || IsChild(tl[t].form, h))) return tl[t].form;
    return 0;
}
