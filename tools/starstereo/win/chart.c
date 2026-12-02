/*
 * CHART.C -- the charts as tabs: a rose, a histogram, the Mohr diagram each a figure of its own beside the net
 * (STAR30, a screen at a time, still puts one in the net's place). A chart's tab is named by its result's uid
 * (TAB_CHART0 + uid; the Mohr diagram's is TAB_CHART0 itself). "Shown" is the tab open: the tabs follow the results
 * at each refresh (chart_sync), and closing one un-shows it. Each keeps its picture in a bitmap, as the net does.
 */
#include <windows.h>
#include <string.h>
#include "app.h"
#include "data.h"
#include "net.h"
#include "fault.h"
#include "result.h"

#define MAXCW 32
typedef struct { int uid; HWND w; HBITMAP bm; int bw, bh, dirty; } chartw;   /* uid 0: the Mohr diagram */
static chartw cw[MAXCW];
static int ncw = 0;

static chartw *by_uid(int uid) { int i; for (i = 0; i < ncw; i++) if (cw[i].uid == uid) return &cw[i]; return 0; }
static chartw *by_win(HWND w) { int i; for (i = 0; i < ncw; i++) if (cw[i].w == w) return &cw[i]; return 0; }
static int res_of(int uid) { int i; for (i = 0; i < nres; i++) if (results[i].uid == uid) return i; return -1; }
static int is_chart(int i) { return (results[i].kind == RK_ROSE || results[i].kind == RK_HIST) && results[i].pay; }

static LRESULT CALLBACK ChartProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    chartw *c = by_win(w);
    switch (m) {
    case WM_PAINT:
        if (star_counting) { PAINTSTRUCT gp; BeginPaint(w, &gp); EndPaint(w, &gp); return 0; }   /* (mid-count: after it -- main.c) */
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps), mem;
        HBITMAP old;
        RECT rc;
        GetClientRect(w, &rc);
        if (!c) { EndPaint(w, &ps); return 0; }
        mem = CreateCompatibleDC(dc);
        if (!c->bm || c->bw != rc.right || c->bh != rc.bottom) {
            if (c->bm) DeleteObject(c->bm);
            c->bw = rc.right; c->bh = rc.bottom;
            c->bm = CreateCompatibleBitmap(dc, c->bw > 0 ? c->bw : 1, c->bh > 0 ? c->bh : 1);
            c->dirty = 1;
        }
        old = (HBITMAP)SelectObject(mem, c->bm);
        if (c->dirty) {
            int ri = c->uid ? res_of(c->uid) : -1;
            app_figure(mem, &rc, c->uid ? 2 : 3, ri);
            c->dirty = 0;
        }
        BitBlt(dc, 0, 0, c->bw, c->bh, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteDC(mem);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: if (c) { c->dirty = 1; InvalidateRect(w, NULL, FALSE); } return 0;
    case WM_LBUTTONDOWN: SetFocus(w); return 0;
    case WM_DESTROY:                                     /* (its tab closed: the chart un-shown) */
        if (c) {
            int ri = c->uid ? res_of(c->uid) : -1;
            if (!c->uid) show_mohr = 0; else if (ri >= 0) results[ri].shown = 0;
            if (c->bm) DeleteObject(c->bm);
            *c = cw[--ncw];
            PostMessage(frame, WM_APP_REFRESH, 0, 0);    /* (the tree's check, after: never from inside a relayout) */
        }
        return 0;
    }
    return DefWindowProc(w, m, wp, lp);
}

int chart_register(void)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = ChartProc; wc.hInstance = hinst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = "StarStereoChart";
    return RegisterClass(&wc) != 0;
}

/* a chart's tab made (not shown): result ri's, or (ri -1) the Mohr diagram's -- its tab's id, 0 if none */
int chart_make(int ri)
{
    chartw *c;
    int uid = ri >= 0 ? results[ri].uid : 0;
    const char *name = ri >= 0 ? results[ri].name : "Mohr";
    if (ri >= 0 && !is_chart(ri)) return 0;
    if ((c = by_uid(uid)) != 0) return TAB_CHART0 + uid;
    if (ncw == MAXCW) return 0;
    c = &cw[ncw];
    memset(c, 0, sizeof *c);
    c->uid = uid; c->dirty = 1;
    c->w = CreateWindow("StarStereoChart", name, WS_CHILD | WS_CLIPSIBLINGS | WS_BORDER, 0, 0, 0, 0, workwin, NULL, hinst, NULL);
    if (!c->w) return 0;
    ncw++;
    work_panel(TAB_CHART0 + uid, c->w, name, 1);
    return TAB_CHART0 + uid;
}

/* the tabs follow the results: a shown chart without a tab gets one (brought forward: it is new), an un-shown one
   loses it; the Mohr diagram's with show_mohr; every chart drawn again (the data or a setting changed) */
void chart_sync(void)
{
    int i, k;
    for (i = 0; i < nres; i++) if (is_chart(i)) {
        int has = by_uid(results[i].uid) != 0;
        if (results[i].shown && !has) { int t = chart_make(i); if (t) work_show(t); }
        else if (!results[i].shown && has) work_close(TAB_CHART0 + results[i].uid);
    }
    {   int want = show_mohr && fault_have, has = by_uid(0) != 0;
        if (want && !has) { int t = chart_make(-1); if (t) work_show(t); }
        else if (!want && has) work_close(TAB_CHART0);
    }
    for (k = 0; k < ncw; k++) {
        int ri = cw[k].uid ? res_of(cw[k].uid) : -1;
        cw[k].dirty = 1;
        if (ri >= 0) work_title(TAB_CHART0 + cw[k].uid, results[ri].name);
        InvalidateRect(cw[k].w, NULL, FALSE);
    }
}

/* RESULT.H's news: a chart computed again (drawn again) or gone (its tab with it) */
void chart_news(int what, int uid)
{
    chartw *c = by_uid(uid);
    if (!c || !uid) return;
    if (what == 0) { work_close(TAB_CHART0 + uid); return; }
    c->dirty = 1; InvalidateRect(c->w, NULL, FALSE);
}
