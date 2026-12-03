/*
 * TEXTAB.C -- the accounts in tabs: each result's account (RESULT.H) in a read-only text panel of the workspace,
 * typewriter type so its columns line up; selectable and copyable as any edit field is. A result's tab is named by its
 * uid (TAB_TEXT0 + uid), follows its account when it is computed again, and goes when the result does.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "app.h"
#include "result.h"

#define MAXTX 32
typedef struct { int uid; HWND w, edit; } textab;
static textab tx[MAXTX];
static int ntx = 0;
static HFONT mono = 0;

static textab *by_uid(int uid) { int i; for (i = 0; i < ntx; i++) if (tx[i].uid == uid) return &tx[i]; return 0; }
static textab *by_win(HWND w) { int i; for (i = 0; i < ntx; i++) if (tx[i].w == w) return &tx[i]; return 0; }
static int res_of(int uid) { int i; for (i = 0; i < nres; i++) if (results[i].uid == uid) return i; return -1; }

static LRESULT CALLBACK TextProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    textab *t = by_win(w);
    switch (m) {
    case WM_SIZE: if (t && t->edit) MoveWindow(t->edit, 0, 0, LOWORD(lp), HIWORD(lp), TRUE); return 0;
    case WM_SETFOCUS: if (t && t->edit) SetFocus(t->edit); return 0;
    case WM_CTLCOLORSTATIC:                              /* (a read-only edit asks for grey, from Windows 95 on: a white page reads better) */
    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)wp, GetSysColor(COLOR_WINDOW)); SetTextColor((HDC)wp, GetSysColor(COLOR_WINDOWTEXT));
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_DESTROY:                                     /* (the tab closed: forgotten) */
        if (t) { *t = tx[--ntx]; }
        return 0;
    }
    return DefWindowProc(w, m, wp, lp);
}

int text_register(void)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = TextProc; wc.hInstance = hinst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = "StarStereoText";
    return RegisterClass(&wc) != 0;
}

/* its tab's name: the result's, said to be the account where the result has a figure of its own too */
static const char *tab_name(int ri)
{
    static char t[64];
    if (!results[ri].pay) return results[ri].name;
    sprintf(t, "%.48s (account)", results[ri].name);
    return t;
}
static void fill(textab *t, int ri)
{
    const char *s = results[ri].text ? results[ri].text : "";
    size_t k = strlen(s), i;
    char *o = (char *)malloc(2 * k + 1), *q = o;            /* (an edit control breaks lines at \r\n only: the console's accounts say \n) */
    if (o) {
        for (i = 0; i < k; i++) { if (s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) *q++ = '\r'; *q++ = s[i]; }
        *q = 0;
        ui_text(o);
        SetWindowText(t->edit, o);
        free(o);
    } else SetWindowText(t->edit, s);
    work_title(TAB_TEXT0 + t->uid, tab_name(ri));
}

/* the result's account in its tab, made if need be (not shown): the tab's id, or 0 */
int text_make(int ri)
{
    textab *t;
    int uid;
    if (ri < 0 || ri >= nres) return 0;
    uid = results[ri].uid;
    if (!(t = by_uid(uid))) {
        if (ntx == MAXTX) return 0;
        if (!mono) mono = CreateFont(-DPX(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), FIXED_PITCH | FF_MODERN, "Courier New");
        t = &tx[ntx];
        t->uid = uid;
        t->w = CreateWindow("StarStereoText", results[ri].name, WS_CHILD | WS_CLIPSIBLINGS | WS_BORDER, 0, 0, 0, 0, workwin, NULL, hinst, NULL);
        if (!t->w) return 0;
        t->edit = CreateWindow("EDIT", "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
                               0, 0, 100, 100, t->w, (HMENU)1, hinst, NULL);
        SendMessage(t->edit, WM_SETFONT, (WPARAM)mono, 0);
        ntx++;
        work_panel(TAB_TEXT0 + uid, t->w, tab_name(ri), 1);
    }
    fill(t, ri);
    return TAB_TEXT0 + uid;
}
/* ... and brought forward */
void text_open(int ri) { int tab = text_make(ri); if (tab) work_show(tab); }

/* the core's news (res_hook): an account computed again -- its tab shows the new one; a result gone -- its tab too */
void text_news(int what, int uid)
{
    textab *t = by_uid(uid);
    int ri;
    if (!t) return;
    if (what == 0) { work_close(TAB_TEXT0 + uid); return; }
    if ((ri = res_of(uid)) >= 0) fill(t, ri);
}

/* another scale: the accounts' font again */
void textab_rescale(void)
{
    HFONT n;
    int i;
    if (!mono) return;
    n = CreateFont(-DPX(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), FIXED_PITCH | FF_MODERN, "Courier New");
    for (i = 0; i < ntx; i++) if (tx[i].edit) SendMessage(tx[i].edit, WM_SETFONT, (WPARAM)n, TRUE);
    DeleteObject(mono); mono = n;
}
