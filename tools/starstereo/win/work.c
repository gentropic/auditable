/*
 * WORK.C -- the workspace: the frame's panels (the layers, the net, the table, the accounts) in tab stacks, laid out by
 * core/rails.c (RAILS.H: @gcu/rails's model, Auditable Works's) -- splits along rows and columns, a tab strip on each
 * stack, the gaps between them splitters.
 *
 * Every panel is a child of the workspace from its creation to its end -- never reparented (rails's rule, and what
 * keeps Win32s and a 3.1 frame happy): laid out, a stack's active panel is moved into place and the others hidden.
 * Cheap on any machine: a relayout is one batch of moves (DeferWindowPos); a splitter dragged shows only an inverted
 * bar until the button comes up (3.1's own way to drag), and then lays out once; the net keeps its picture in a bitmap,
 * so showing it again is a copy, not a drawing.
 *
 * A tab dragged (stage 4): the place it would go outlined, inverted, as 3.1 dragged a window's frame -- into a stack
 * (over its strip: between its tabs; over its middle), beside one (over its outer quarter: that side split), or along
 * the workspace's edge (the whole height or width). Let go: one rl_move, one relayout. Escape: nothing moved.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "app.h"
#include "rails.h"
#include "result.h"
#include "data.h"
#include "net.h"
#include "fault.h"

HWND workwin = 0;
rl_state ws;                                             /* the layout (saved with the document) */

#define MAXP 40
typedef struct { int tab; HWND w; char title[96]; int closable; } panel;   /* (UTF-8: 3 bytes a CJK character) */
static panel pn[MAXP];
static int npn = 0;

/* the strips' tabs as last drawn, for the mouse */
typedef struct { int tab; RECT r, x; } tabhit;           /* x: its close box (empty: none) */
static tabhit th[RL_MAXN * 2];
static int nth = 0;
static rl_rect rects[RL_MAXRECT];
static int nrect = 0;
static HFONT tabfont = 0;

#define GAP   DPX(5)                                     /* the splitters' width */
#define TAB_H DPX(22)                                    /* a tab strip's height */

static void fill_sys(HDC dc, const RECT *r, int idx)     /* (GetSysColorBrush is Windows 95's: Win32s lacks it) */
{
    HBRUSH b = CreateSolidBrush(GetSysColor(idx));
    FillRect(dc, r, b);
    DeleteObject(b);
}
static panel *find_panel(int tab) { int i; for (i = 0; i < npn; i++) if (pn[i].tab == tab) return &pn[i]; return 0; }

void work_panel(int tab, HWND w, const char *title, int closable)
{
    panel *p = find_panel(tab);
    if (!p) { if (npn == MAXP) return; p = &pn[npn++]; }
    p->tab = tab; p->w = w; p->closable = closable;
    strncpy(p->title, title, sizeof p->title - 1); p->title[sizeof p->title - 1] = 0; ui_trunc(p->title); ui_text(p->title);
}
void work_title(int tab, const char *title)
{
    panel *p = find_panel(tab);
    if (!p) return;
    strncpy(p->title, title, sizeof p->title - 1); p->title[sizeof p->title - 1] = 0; ui_trunc(p->title); ui_text(p->title);
    if (workwin) InvalidateRect(workwin, NULL, FALSE);
}
void work_close(int tab)                                 /* closed: an account's tab for good; the net, the table, the layers
                                                            only out of the layout (View brings them back) */
{
    panel *p = find_panel(tab);
    if (!p) return;
    if (tab >= TAB_TEXT0) { HWND w = p->w; work_forget(tab); DestroyWindow(w); return; }
    rl_close(&ws, tab);
    work_layout();
}
void work_forget(int tab)                                /* a panel gone for good (a text tab closed): out of the layout */
{
    int i;
    rl_close(&ws, tab);
    for (i = 0; i < npn; i++) if (pn[i].tab == tab) { pn[i] = pn[--npn]; break; }
    work_layout();
}

/* ---- the layout applied: each stack's active panel moved into its place, the rest hidden ---- */
long t_layout = 0;
static void work_layout_(void);
void work_layout(void)
{
    DWORD t0 = measure ? GetTickCount() : 0;
    star_log("layout", 0, '<');
    work_layout_();
    star_log("layout", 0, '>');
    if (measure) { t_layout = (long)(GetTickCount() - t0); app_timing(); }
}
static void float_order(void);
static void float_rect(int k, RECT *r);
static void float_inner(const RECT *fr, RECT *in);
static HWND frame_of(int id);
typedef struct { int id; HWND w; } fframe;
static fframe ff[RL_MAXF];
static int nff = 0;
static int ford[RL_MAXF], nford = 0;                     /* the floats, bottom to top (by z) */
static void work_layout_(void)
{
    RECT rc;
    HDWP dw;
    int i, k, o, fid, st;
    if (!workwin) return;
    GetClientRect(workwin, &rc);
    rl_layout(&ws, 0, 0, rc.right, rc.bottom, GAP, rects, &nrect);
    float_order();
    for (i = 0; i < nff; ) {                             /* (a float gone: its frame too) */
        for (k = 0; k < ws.nfl && ws.fl[k].id != ff[i].id; k++) ;
        if (k == ws.nfl) { DestroyWindow(ff[i].w); ff[i] = ff[--nff]; } else i++;
    }
    for (k = 0; k < ws.nfl; k++) if (!frame_of(ws.fl[k].id) && nff < RL_MAXF) {   /* (a new float: its frame) */
        HWND f = CreateWindow("StarStereoFloat", NULL, WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 0, 0, workwin, NULL, hinst, NULL);
        if (f) { ff[nff].id = ws.fl[k].id; ff[nff].w = f; nff++; }
    }
    dw = BeginDeferWindowPos(npn + nff);
    for (i = 0; i < npn; i++) {
        int shown = 0;
        st = rl_find_tab(&ws, pn[i].tab, &fid);
        if (st >= 0 && fid < 0 && ws.node[st].active == pn[i].tab) {
            for (k = 0; k < nrect; k++) if (rects[k].node == st) break;
            if (k < nrect && rects[k].h > TAB_H) {
                if (dw) dw = DeferWindowPos(dw, pn[i].w, HWND_TOP, (int)rects[k].x, (int)rects[k].y + TAB_H, (int)rects[k].w, (int)rects[k].h - TAB_H, SWP_SHOWWINDOW | SWP_NOACTIVATE);
                shown = 1;
            }
        } else if (st >= 0 && fid >= 0 && ws.node[st].active == pn[i].tab && !ws.fl[fid].minimized) shown = 2;   /* (placed with its float, below) */
        if (!shown && dw) dw = DeferWindowPos(dw, pn[i].w, 0, 0, 0, 0, 0, SWP_HIDEWINDOW | SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    for (o = 0; o < nford; o++) {                        /* the floats over the rest, the topmost last: its frame, then its panel */
        RECT fr, in;
        HWND f;
        panel *p;
        k = ford[o];
        float_rect(k, &fr);
        if ((f = frame_of(ws.fl[k].id)) != 0 && dw) dw = DeferWindowPos(dw, f, HWND_TOP, fr.left, fr.top, fr.right - fr.left, fr.bottom - fr.top, SWP_SHOWWINDOW | SWP_NOACTIVATE);
        if (!ws.fl[k].minimized && (p = find_panel(ws.node[ws.fl[k].stack].active)) != 0) {
            float_inner(&fr, &in);
            if (dw) dw = DeferWindowPos(dw, p->w, HWND_TOP, in.left, in.top, in.right - in.left, in.bottom - in.top, SWP_SHOWWINDOW | SWP_NOACTIVATE);
        }
    }
    if (dw) EndDeferWindowPos(dw);
    for (i = 0; i < nff; i++) InvalidateRect(ff[i].w, NULL, FALSE);
    InvalidateRect(workwin, NULL, TRUE);
}

/* a short workspace (640 x 480): too low for the layers and a form one above the other */
int work_small(void) { RECT rc; if (!workwin) return 0; GetClientRect(workwin, &rc); return rc.bottom < DPX(600); }

/* ---- the figure last brought forward (Copy, Print, Export act on it) ---- */
static long last_fig = TAB_NET;
int work_figure(void) { return find_panel(last_fig) && rl_find_tab(&ws, last_fig, 0) >= 0 ? (int)last_fig : TAB_NET; }

/* ---- where a panel goes when it is shown and isn't in the layout ---- */
/* the docked stack holding a tab (its id), or -1 -- a floating tab's stack is not a place to put another beside: it isn't
   in the tree (a split around it would graft the float into the tree) */
static int stack_of(int tab) { int fid, st = rl_find_tab(&ws, tab, &fid); return st >= 0 && fid < 0 ? ws.node[st].id : -1; }
static int held;                                         /* (work_reset placing its panels: one layout at the end, not one each) */
void work_show(int tab)
{
    rl_target t;
    if (rl_find_tab(&ws, tab, 0) < 0) {
        memset(&t, 0, sizeof t); t.at = -1; t.to = RL_TO_DEFAULT;
        if (!find_panel(tab)) return;                    /* (no window yet: nothing to show) */
        if (tab == TAB_TREE && ws.root >= 0) { t.to = RL_TO_SPLIT; t.id = -1; t.side = RL_LEFT; }
        else if ((tab == TAB_NET || tab == TAB_TABLE) && stack_of(tab == TAB_NET ? TAB_TABLE : TAB_NET) >= 0) { t.to = RL_TO_STACK; t.id = stack_of(tab == TAB_NET ? TAB_TABLE : TAB_NET); }
        else if ((tab == TAB_NET || tab == TAB_TABLE) && stack_of(TAB_TREE) >= 0) { t.to = RL_TO_SPLIT; t.id = stack_of(TAB_TREE); t.side = RL_RIGHT; }
        else if (tab == TAB_PROPS && stack_of(TAB_TREE) >= 0) {   /* (the properties: under the layers -- beside them, a tab, on a short screen) */
            t.id = stack_of(TAB_TREE);
            if (work_small()) t.to = RL_TO_STACK; else { t.to = RL_TO_SPLIT; t.side = RL_BOTTOM; }
        }
        else if (tab == TAB_CONSOLE && (stack_of(TAB_NET) >= 0 || stack_of(TAB_TABLE) >= 0)) {   /* (the console: under the net -- the table, the net floating) */
            t.to = RL_TO_SPLIT; t.id = stack_of(TAB_NET) >= 0 ? stack_of(TAB_NET) : stack_of(TAB_TABLE); t.side = RL_BOTTOM;
        }
        else if (tab >= TAB_CHART0 && stack_of(TAB_NET) >= 0) { t.to = RL_TO_STACK; t.id = stack_of(TAB_NET); }   /* (a chart: a figure, beside the net) */
        else if (tab >= TAB_TEXT0) {                     /* an account: beside the others, or to the right of the net */
            int i;
            for (i = 0; i < npn; i++) if (pn[i].tab >= TAB_TEXT0 && pn[i].tab < TAB_CHART0 && pn[i].tab != tab && stack_of(pn[i].tab) >= 0) { t.to = RL_TO_STACK; t.id = stack_of(pn[i].tab); break; }
            if (i == npn && stack_of(TAB_NET) >= 0) {
                RECT rc;
                GetClientRect(workwin, &rc);
                t.id = stack_of(TAB_NET);
                if (rc.right < DPX(800)) t.to = RL_TO_STACK;  /* (a narrow screen -- 640 x 480: a tab beside the net, which keeps its width) */
                else { t.to = RL_TO_SPLIT; t.side = RL_RIGHT; }
            }
        }
        rl_add(&ws, tab, &t);
        if (tab == TAB_PROPS) {                          /* (the layers above it a fixed height -- a few rows; the properties the rest:
                                                            the tallest form and its notes) */
            int st = rl_find_tab(&ws, TAB_TREE, 0), sp = rl_find_tab(&ws, TAB_PROPS, 0);
            if (st >= 0 && sp >= 0 && st != sp) ws.node[st].size = DPX(170);
        }
        if (tab == TAB_CONSOLE) {                        /* (the console: a few lines high) */
            int st = rl_find_tab(&ws, TAB_CONSOLE, 0);
            if (st >= 0 && ws.node[st].ntab == 1) ws.node[st].size = DPX(150);
        }
        if (tab == TAB_TREE) {                           /* (the layers: a fixed width, as the list had) */
            int st = rl_find_tab(&ws, TAB_TREE, 0);
            if (st >= 0) ws.node[st].size = DPX(190);
        }
    }
    rl_activate(&ws, tab);
    {   int fid; if (rl_find_tab(&ws, tab, &fid) >= 0 && fid >= 0) rl_raise(&ws, ws.fl[fid].id); }   /* (floating: its float on top) */
    if (tab == TAB_NET || tab >= TAB_CHART0) last_fig = tab;
    if (held) return;
    work_layout();
    {   panel *p = find_panel(tab); if (p && p->w && IsWindowVisible(GetParent(workwin))) SetFocus(p->w); }   /* (not while the frame is hidden, at the start:
                                                            focus there activates it, slowly -- given once it is shown, main.c) */
}
void work_reset(void)                                    /* the arrangement a new document starts with */
{
    rl_init(&ws);
    held = 1;
    work_show(TAB_TREE);
    work_show(TAB_NET);
    work_show(TAB_TABLE);
    rl_activate(&ws, TAB_NET);
    {   int i; for (i = 0; i < npn; i++) if (pn[i].tab >= TAB_TEXT0) work_show(pn[i].tab); }
    rl_activate(&ws, TAB_NET);
    {   int st = rl_find_tab(&ws, TAB_TREE, 0);          /* (the layers' width fixed after the rest is placed: wrapping a node in a
                                                            split moves its size to the split -- rails's placeStack) */
        if (st >= 0) ws.node[st].size = DPX(190); }
    held = 0;
    work_layout();
}

/* ---- the strips and the splitters, drawn ---- */
/* a stack's tabs along a strip from x0 (top y) to xmax: each one's rectangle, and its close box (empty: none) */
static int tab_rects(HDC dc, const rl_node *n, int x0, int y, int xmax, RECT *r, RECT *xb)
{
    int k, x = x0 + DPX(2);
    HFONT old = (HFONT)SelectObject(dc, tabfont);
    for (k = 0; k < n->ntab; k++) {
        panel *p = find_panel(n->tab[k]);
        const char *t = p ? p->title : "?";
        SIZE z;
        int act = n->active == n->tab[k], wd;
        GetTextExtentPoint(dc, t, (int)strlen(t), &z);
        wd = z.cx + DPX(16) + (p && p->closable ? DPX(14) : 0);
        r[k].left = x; r[k].right = x + wd; r[k].top = y + (act ? DPX(2) : DPX(4)); r[k].bottom = y + TAB_H;
        if (r[k].right > xmax) r[k].right = xmax;
        SetRectEmpty(&xb[k]);
        if (p && p->closable) {                          /* (the close box: a small x, its hit a little bigger) */
            xb[k].right = r[k].right - DPX(5); xb[k].left = xb[k].right - DPX(8);
            xb[k].top = r[k].top + (r[k].bottom - r[k].top) / 2 - DPX(4); xb[k].bottom = xb[k].top + DPX(8);
            InflateRect(&xb[k], DPX(2), DPX(2));
        }
        x = r[k].right + DPX(1);
    }
    SelectObject(dc, old);
    return n->ntab;
}
/* a strip drawn at (x, y), w wide; record: its tabs kept for the mouse (a docked stack's: th) */
static void draw_strip(HDC dc, const rl_node *n, int x, int y, int w, int record)
{
    RECT s, r[RL_MAXT], xb[RL_MAXT];
    int k, nt;
    HFONT old;
    s.left = x; s.top = y; s.right = x + w; s.bottom = y + TAB_H;
    fill_sys(dc, &s, COLOR_BTNFACE);
    nt = tab_rects(dc, n, x, y, s.right, r, xb);
    old = (HFONT)SelectObject(dc, tabfont);
    SetBkMode(dc, TRANSPARENT);
    for (k = 0; k < nt; k++) {
        panel *p = find_panel(n->tab[k]);
        const char *t = p ? p->title : "?";
        SIZE z;
        int act = n->active == n->tab[k];
        GetTextExtentPoint(dc, t, (int)strlen(t), &z);
        fill_sys(dc, &r[k], act ? COLOR_WINDOW : COLOR_BTNFACE);
        {   HPEN hp = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNSHADOW)), op = (HPEN)SelectObject(dc, hp);
            MoveToEx(dc, r[k].left, r[k].bottom, 0); LineTo(dc, r[k].left, r[k].top); LineTo(dc, r[k].right - 1, r[k].top); LineTo(dc, r[k].right - 1, r[k].bottom);
            SelectObject(dc, op); DeleteObject(hp); }
        SetTextColor(dc, GetSysColor(act ? COLOR_WINDOWTEXT : COLOR_BTNTEXT));
        TextOut(dc, r[k].left + DPX(8), r[k].top + (r[k].bottom - r[k].top - z.cy) / 2, t, (int)strlen(t));
        if (!IsRectEmpty(&xb[k])) {
            RECT c = xb[k];
            HPEN hp = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNTEXT)), op = (HPEN)SelectObject(dc, hp);
            InflateRect(&c, -DPX(2), -DPX(2));
            MoveToEx(dc, c.left, c.top, 0); LineTo(dc, c.right, c.bottom); MoveToEx(dc, c.left, c.bottom - 1, 0); LineTo(dc, c.right, c.top - 1);
            SelectObject(dc, op); DeleteObject(hp);
        }
        if (record && nth < (int)(sizeof th / sizeof th[0])) { th[nth].tab = n->tab[k]; th[nth].r = r[k]; th[nth].x = xb[k]; nth++; }
    }
    SelectObject(dc, old);
    {   HPEN hp = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNSHADOW)), op = (HPEN)SelectObject(dc, hp);   /* the strip's foot */
        MoveToEx(dc, s.left, s.bottom - 1, 0); LineTo(dc, s.right, s.bottom - 1);
        SelectObject(dc, op); DeleteObject(hp); }
}
static void strip(HDC dc, const rl_rect *r) { draw_strip(dc, &ws.node[r->node], (int)r->x, (int)r->y, (int)r->w, 1); }

/* ---- the splitters: the gap after child k of a split ---- */
typedef struct { int split, k, row; long a0, len; RECT bar; } gaphit;
static int gap_at(int x, int y, gaphit *g)
{
    int i, k, j;
    for (i = 0; i < nrect; i++) {
        const rl_node *n = &ws.node[rects[i].node];
        if (n->kind != RL_SPLIT) continue;
        for (k = 0; k + 1 < n->nchild; k++) {
            const rl_rect *a = 0, *b = 0;
            for (j = 0; j < nrect; j++) { if (rects[j].node == n->child[k]) a = &rects[j]; if (rects[j].node == n->child[k + 1]) b = &rects[j]; }
            if (!a || !b) continue;
            g->row = n->dir == RL_ROW;
            if (g->row) { g->bar.left = (int)(a->x + a->w); g->bar.right = (int)b->x; g->bar.top = (int)a->y; g->bar.bottom = (int)(a->y + a->h); }
            else { g->bar.top = (int)(a->y + a->h); g->bar.bottom = (int)b->y; g->bar.left = (int)a->x; g->bar.right = (int)(a->x + a->w); }
            if (x >= g->bar.left && x < g->bar.right && y >= g->bar.top && y < g->bar.bottom) {
                g->split = n->id; g->k = k;
                g->a0 = g->row ? a->x : a->y;
                g->len = g->row ? a->w + b->w + GAP : a->h + b->h + GAP;
                return 1;
            }
        }
    }
    return 0;
}

static gaphit drag;
static int dragging = 0, drag_at = 0;
static void drag_bar(HWND w, int at)                     /* the bar, inverted (twice: gone) */
{
    HDC dc = GetDC(w);
    if (drag.row) PatBlt(dc, at - GAP / 2, drag.bar.top, GAP, drag.bar.bottom - drag.bar.top, DSTINVERT);
    else PatBlt(dc, drag.bar.left, at - GAP / 2, drag.bar.right - drag.bar.left, GAP, DSTINVERT);
    ReleaseDC(w, dc);
}

/* ---- floats (stage 6): a stack over the others, inside the workspace -- its frame (a border, a caption holding the
   stack's tabs, minimise and maximise) and its active panel above it, both children of the workspace as every panel
   is (never reparented: rails's rule, Win32s's comfort). The caption's empty part moves it, the border sizes it, a
   double click there docks it back; a click anywhere in it brings it to the top ---- */
#define FB DPX(4)                                        /* a float's border */
enum { FH_NONE, FH_TAB, FH_CLOSE, FH_MIN, FH_MAX, FH_MOVE, FH_SIZE };
static void float_order(void)
{
    int i, j;
    nford = 0;
    for (i = 0; i < ws.nfl; i++) {
        for (j = nford; j > 0 && ws.fl[ford[j - 1]].z > ws.fl[i].z; j--) ford[j] = ford[j - 1];
        ford[j] = i; nford++;
    }
}
static void float_rect(int k, RECT *r)                   /* (kept reachable: its caption inside the workspace) */
{
    RECT rc;
    const rl_float *f = &ws.fl[k];
    long x = f->x, y = f->y, w = f->w, h = f->minimized ? TAB_H + 2 * FB : f->h;
    GetClientRect(workwin, &rc);
    if (w < DPX(140)) w = DPX(140);
    if (h < TAB_H + 2 * FB) h = TAB_H + 2 * FB;
    if (x > rc.right - DPX(60)) x = rc.right - DPX(60);
    if (x + w < DPX(60)) x = DPX(60) - w;
    if (y > rc.bottom - TAB_H - FB) y = rc.bottom - TAB_H - FB;
    if (y < 0) y = 0;
    r->left = (int)x; r->top = (int)y; r->right = (int)(x + w); r->bottom = (int)(y + h);
}
static void float_inner(const RECT *fr, RECT *in) { in->left = fr->left + FB; in->top = fr->top + FB + TAB_H; in->right = fr->right - FB; in->bottom = fr->bottom - FB; }
static void float_buttons(const RECT *fr, RECT *mn, RECT *mx)
{
    int sz = TAB_H - DPX(8);
    mx->right = fr->right - FB - DPX(3); mx->left = mx->right - sz; mx->top = fr->top + FB + DPX(4); mx->bottom = mx->top + sz;
    *mn = *mx; OffsetRect(mn, -(sz + DPX(3)), 0);
}
static HWND frame_of(int id) { int i; for (i = 0; i < nff; i++) if (ff[i].id == id) return ff[i].w; return 0; }
static int float_of_frame(HWND w)
{
    int i, k;
    for (i = 0; i < nff; i++) if (ff[i].w == w) for (k = 0; k < ws.nfl; k++) if (ws.fl[k].id == ff[i].id) return k;
    return -1;
}
/* what is at (x, y), workspace pixels, among the floats (topmost first): FH_, the float (*fk), a tab (*tab), the edges
   for a resize (*edges: 1 left 2 right 4 top 8 bottom) */
static int float_hit(int x, int y, int *fk, int *tab, int *edges)
{
    int o;
    POINT pt;
    pt.x = x; pt.y = y;
    float_order();
    for (o = nford - 1; o >= 0; o--) {
        int k = ford[o], nt, j;
        RECT fr, mn, mx, rr[RL_MAXT], xb[RL_MAXT];
        float_rect(k, &fr);
        if (!PtInRect(&fr, pt)) continue;
        *fk = k; *edges = 0; *tab = 0;
        float_buttons(&fr, &mn, &mx);
        if (PtInRect(&mx, pt)) return FH_MAX;
        if (PtInRect(&mn, pt)) return FH_MIN;
        if (y >= fr.top + FB && y < fr.top + FB + TAB_H && x >= fr.left + FB && x < fr.right - FB) {
            HDC dc = GetDC(workwin);
            nt = tab_rects(dc, &ws.node[ws.fl[k].stack], fr.left + FB, fr.top + FB, mn.left - DPX(2), rr, xb);
            ReleaseDC(workwin, dc);
            for (j = 0; j < nt; j++) if (PtInRect(&rr[j], pt)) {
                *tab = ws.node[ws.fl[k].stack].tab[j];
                return !IsRectEmpty(&xb[j]) && PtInRect(&xb[j], pt) ? FH_CLOSE : FH_TAB;
            }
            return FH_MOVE;
        }
        if (!ws.fl[k].minimized) {
            if (x < fr.left + FB) *edges |= 1;
            if (x >= fr.right - FB) *edges |= 2;
            if (y < fr.top + FB) *edges |= 4;
            if (y >= fr.bottom - FB) *edges |= 8;
            if (*edges) return FH_SIZE;
        }
        return FH_MOVE;
    }
    return FH_NONE;
}
static void float_paint(HWND w)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps);
    int k = float_of_frame(w);
    if (k >= 0) {
        RECT fr, mn, mx;
        int top = nford && ford[nford - 1] == k;
        HPEN lt, dk, ink, op;
        float_rect(k, &fr);
        SetViewportOrgEx(dc, -fr.left, -fr.top, NULL);   /* (drawn in the workspace's pixels) */
        fill_sys(dc, &fr, COLOR_BTNFACE);
        lt = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNHIGHLIGHT)); dk = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNSHADOW));
        ink = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_WINDOWFRAME));
        op = (HPEN)SelectObject(dc, ink);                /* the border: a frame line, raised inside it (3.1's sizing frame) */
        MoveToEx(dc, fr.left, fr.top, 0); LineTo(dc, fr.right - 1, fr.top); LineTo(dc, fr.right - 1, fr.bottom - 1); LineTo(dc, fr.left, fr.bottom - 1); LineTo(dc, fr.left, fr.top);
        SelectObject(dc, lt); MoveToEx(dc, fr.left + 1, fr.bottom - 2, 0); LineTo(dc, fr.left + 1, fr.top + 1); LineTo(dc, fr.right - 2, fr.top + 1);
        SelectObject(dc, dk); LineTo(dc, fr.right - 2, fr.bottom - 2); LineTo(dc, fr.left + 1, fr.bottom - 2);
        if (top) {                                       /* (the one on top: its caption's line in the active caption's colour) */
            RECT c; c.left = fr.left + 2; c.right = fr.right - 2; c.top = fr.top + 2; c.bottom = fr.top + FB;
            fill_sys(dc, &c, COLOR_ACTIVECAPTION);
        }
        float_buttons(&fr, &mn, &mx);
        draw_strip(dc, &ws.node[ws.fl[k].stack], fr.left + FB, fr.top + FB, mn.left - DPX(2) - (fr.left + FB), 0);
        {   RECT c = mn;                                 /* minimise: a bar; maximise: a box (restore: two) */
            SelectObject(dc, ink);
            fill_sys(dc, &mn, COLOR_BTNFACE); fill_sys(dc, &mx, COLOR_BTNFACE);
            MoveToEx(dc, mn.left, mn.top, 0); LineTo(dc, mn.right, mn.top); LineTo(dc, mn.right, mn.bottom); LineTo(dc, mn.left, mn.bottom); LineTo(dc, mn.left, mn.top);
            MoveToEx(dc, mx.left, mx.top, 0); LineTo(dc, mx.right, mx.top); LineTo(dc, mx.right, mx.bottom); LineTo(dc, mx.left, mx.bottom); LineTo(dc, mx.left, mx.top);
            InflateRect(&c, -DPX(3), -DPX(3));
            MoveToEx(dc, c.left, c.bottom, 0); LineTo(dc, c.right + 1, c.bottom);
            c = mx; InflateRect(&c, -DPX(3), -DPX(3));
            MoveToEx(dc, c.left, c.top, 0); LineTo(dc, c.right, c.top); LineTo(dc, c.right, c.bottom); LineTo(dc, c.left, c.bottom); LineTo(dc, c.left, c.top);
            MoveToEx(dc, c.left, c.top + 1, 0); LineTo(dc, c.right, c.top + 1);
        }
        SelectObject(dc, op); DeleteObject(lt); DeleteObject(dk); DeleteObject(ink);
    }
    EndPaint(w, &ps);
}
static LRESULT CALLBACK FloatProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_PAINT: float_paint(w); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR: {
        POINT pt;
        int k, tab, e;
        GetCursorPos(&pt); ScreenToClient(workwin, &pt);
        if (float_hit(pt.x, pt.y, &k, &tab, &e) == FH_SIZE) {
            LPCSTR c = (e == 1 || e == 2) ? IDC_SIZEWE : (e == 4 || e == 8) ? IDC_SIZENS : (e == 5 || e == 10) ? IDC_SIZENWSE : IDC_SIZENESW;
            SetCursor(LoadCursor(NULL, c));
            return TRUE;
        }
        break;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_MOUSEMOVE: case WM_RBUTTONUP: case WM_LBUTTONDBLCLK: {
        POINT pt;                                        /* (the workspace's to handle: the tabs, the moves, as a docked strip's) */
        pt.x = (short)LOWORD(lp); pt.y = (short)HIWORD(lp);
        MapWindowPoints(w, workwin, &pt, 1);
        return SendMessage(workwin, m, wp, MAKELPARAM(pt.x, pt.y));
    }
    }
    return DefWindowProc(w, m, wp, lp);
}

/* a float moved or sized: an outline, inverted, until the button comes up (3.1's way) */
static int fdrag = 0, fdrag_k = -1, fdrag_edges = 0;
static POINT fdrag_pt;
static RECT fdrag_r0, fdrag_r;

/* ---- a tab dragged to another place ---- */
typedef struct { rl_target t; RECT show; int none, move; } dock;   /* move: the float the tab is in, moved to show */
static int press_tab = 0, tabdrag = 0;
static POINT press_pt, press_off;                        /* (press_off: where a floating tab was grabbed, from its float's corner) */
static dock cur_dock;

/* where a tab let go at (x, y) would go, and the rectangle that shows it; none: back where it was */
static void dock_at(int tab, int x, int y, dock *d)
{
    RECT rc;
    int i, k, o, from = rl_find_tab(&ws, tab, 0), edge = DPX(12);
    POINT pt;
    memset(d, 0, sizeof *d);
    d->t.at = -1; d->none = 1;
    GetClientRect(workwin, &rc);
    pt.x = x; pt.y = y;
    if (GetKeyState(VK_CONTROL) < 0) {                   /* Ctrl held: a float of its own, where it's let go */
        long w = DPX(380), h = DPX(300);
        d->t.to = RL_TO_NEWFLOAT; d->t.w = w; d->t.h = h; d->t.x = x - w / 2; d->t.y = y - TAB_H / 2;
        if (d->t.y < 0) d->t.y = 0;
        d->show.left = (int)d->t.x; d->show.top = (int)d->t.y; d->show.right = (int)(d->t.x + w); d->show.bottom = (int)(d->t.y + h);
        d->none = 0;
        return;
    }
    {   int ffk = -1;                                    /* a tab from a float: docked only by a strip or an edge (aimed at, never
                                                            by chance); anywhere else its float follows the mouse -- or, a tab of
                                                            several, comes off as a float of its own there */
        if (rl_find_tab(&ws, tab, &ffk) >= 0 && ffk >= 0) {
            RECT fr, mn, mx, rr[RL_MAXT], xb[RL_MAXT];
            int nt;
            float_order();
            for (o = nford - 1; o >= 0; o--) {           /* a float's caption: into its stack, between its tabs */
                int fk = ford[o], st = ws.fl[fk].stack;
                const rl_node *n = &ws.node[st];
                float_rect(fk, &fr);
                if (!PtInRect(&fr, pt)) continue;
                if (y >= fr.top + FB + TAB_H || (fk == ffk && n->ntab == 1)) break;   /* (its body, or its own: a move) */
                d->show = fr; d->t.to = RL_TO_STACK; d->t.id = n->id; d->t.at = -1;
                {   HDC dc = GetDC(workwin);
                    float_buttons(&fr, &mn, &mx);
                    nt = tab_rects(dc, n, fr.left + FB, fr.top + FB, mn.left - DPX(2), rr, xb);
                    ReleaseDC(workwin, dc); }
                for (k = 0; k < nt; k++) if (x < (rr[k].left + rr[k].right) / 2) { d->t.at = k; break; }
                d->none = 0;
                return;
            }
            if (o < 0) {
                for (i = 0; i < nrect; i++) {            /* a docked strip: into that stack */
                    const rl_rect *r = &rects[i];
                    const rl_node *n = &ws.node[r->node];
                    if (n->kind != RL_STACK || x < r->x || x >= r->x + r->w || y < r->y || y >= r->y + TAB_H) continue;
                    d->show.left = (int)r->x; d->show.top = (int)r->y; d->show.right = (int)(r->x + r->w); d->show.bottom = (int)(r->y + r->h);
                    d->t.to = RL_TO_STACK; d->t.id = n->id; d->t.at = -1;
                    for (k = 0; k < nth; k++) if (th[k].r.top >= r->y && th[k].r.top < r->y + TAB_H && th[k].r.left >= r->x && th[k].r.left < r->x + r->w
                                                   && x < (th[k].r.left + th[k].r.right) / 2) {
                        int j;
                        for (j = 0; j < n->ntab; j++) if (n->tab[j] == th[k].tab) { d->t.at = j; break; }
                        break;
                    }
                    d->none = 0;
                    return;
                }
                if (x < edge || y < edge || x >= rc.right - edge || y >= rc.bottom - edge) {   /* the workspace's edge: along it */
                    d->t.to = RL_TO_SPLIT; d->t.id = -1;
                    d->show = rc;
                    if (x < edge) { d->t.side = RL_LEFT; d->show.right = rc.right / 4; }
                    else if (x >= rc.right - edge) { d->t.side = RL_RIGHT; d->show.left = rc.right - rc.right / 4; }
                    else if (y < edge) { d->t.side = RL_TOP; d->show.bottom = rc.bottom / 4; }
                    else { d->t.side = RL_BOTTOM; d->show.top = rc.bottom - rc.bottom / 4; }
                    d->none = 0;
                    return;
                }
            }
            float_rect(ffk, &fr);                        /* anywhere else: the float, where the grab puts it */
            d->show.left = x - press_off.x; d->show.top = y - press_off.y;
            d->show.right = d->show.left + (fr.right - fr.left); d->show.bottom = d->show.top + (ws.fl[ffk].minimized ? ws.fl[ffk].h : fr.bottom - fr.top);
            if (ws.node[ws.fl[ffk].stack].ntab == 1) d->move = 1;
            else { d->t.to = RL_TO_NEWFLOAT; d->t.x = d->show.left; d->t.y = d->show.top; d->t.w = d->show.right - d->show.left; d->t.h = d->show.bottom - d->show.top; }
            d->none = 0;
            return;
        }
    }
    float_order();
    for (o = nford - 1; o >= 0; o--) {                   /* a float, the topmost first: into its stack */
        RECT fr, rr[RL_MAXT], xb[RL_MAXT], mn, mx;
        int fk = ford[o], st = ws.fl[fk].stack, nt;
        const rl_node *n = &ws.node[st];
        float_rect(fk, &fr);
        if (!PtInRect(&fr, pt)) continue;
        d->show = fr;
        if (st == from && n->ntab == 1) return;          /* (its own float, holding only it) */
        d->t.to = RL_TO_STACK; d->t.id = n->id; d->t.at = -1;
        if (y < fr.top + FB + TAB_H) {                   /* (its caption: between its tabs) */
            HDC dc = GetDC(workwin);
            float_buttons(&fr, &mn, &mx);
            nt = tab_rects(dc, n, fr.left + FB, fr.top + FB, mn.left - DPX(2), rr, xb);
            ReleaseDC(workwin, dc);
            for (k = 0; k < nt; k++) if (x < (rr[k].left + rr[k].right) / 2) { d->t.at = k; break; }
        }
        d->none = 0;
        return;
    }
    for (i = 0; i < nrect; i++) {                        /* a strip first: the edges' zones overlap the top strips */
        const rl_rect *r = &rects[i];
        const rl_node *n = &ws.node[r->node];
        if (n->kind != RL_STACK || x < r->x || x >= r->x + r->w || y < r->y || y >= r->y + TAB_H) continue;
        d->show.left = (int)r->x; d->show.top = (int)r->y; d->show.right = (int)(r->x + r->w); d->show.bottom = (int)(r->y + r->h);
        if (r->node == from && n->ntab == 1) return;     /* (its own stack, holding only it) */
        d->t.to = RL_TO_STACK; d->t.id = n->id; d->t.at = -1;
        for (k = 0; k < nth; k++) if (th[k].r.top >= r->y && th[k].r.top < r->y + TAB_H && th[k].r.left >= r->x && th[k].r.left < r->x + r->w
                                       && x < (th[k].r.left + th[k].r.right) / 2) {
            int j;
            for (j = 0; j < n->ntab; j++) if (n->tab[j] == th[k].tab) { d->t.at = j; break; }
            break;
        }
        d->none = 0;
        return;
    }
    if (x < edge || y < edge || x >= rc.right - edge || y >= rc.bottom - edge) {   /* the workspace's edge: along it */
        d->t.to = RL_TO_SPLIT; d->t.id = -1;
        d->show = rc;
        if (x < edge) { d->t.side = RL_LEFT; d->show.right = rc.right / 4; }
        else if (x >= rc.right - edge) { d->t.side = RL_RIGHT; d->show.left = rc.right - rc.right / 4; }
        else if (y < edge) { d->t.side = RL_TOP; d->show.bottom = rc.bottom / 4; }
        else { d->t.side = RL_BOTTOM; d->show.top = rc.bottom - rc.bottom / 4; }
        d->none = 0;
        return;
    }
    for (i = 0; i < nrect; i++) {
        const rl_rect *r = &rects[i];
        const rl_node *n = &ws.node[r->node];
        int alone = r->node == from && n->ntab == 1;    /* (its own stack, holding only it) */
        if (n->kind != RL_STACK || x < r->x || x >= r->x + r->w || y < r->y || y >= r->y + r->h) continue;
        d->show.left = (int)r->x; d->show.top = (int)r->y; d->show.right = (int)(r->x + r->w); d->show.bottom = (int)(r->y + r->h);
        {   long fx = ((long)(x - r->x) << 8) / (r->w ? r->w : 1), fy = ((long)(y - r->y - TAB_H) << 8) / (r->h - TAB_H > 0 ? r->h - TAB_H : 1);
            long dl = fx, dr = 256 - fx, dt = fy, db = 256 - fy, m = dl;
            int side = RL_LEFT;
            if (dr < m) { m = dr; side = RL_RIGHT; }
            if (dt < m) { m = dt; side = RL_TOP; }
            if (db < m) { m = db; side = RL_BOTTOM; }
            if (m < 64) {                                /* its outer quarter: beside it, that side */
                if (alone) return;
                d->t.to = RL_TO_SPLIT; d->t.id = n->id; d->t.side = side;
                if (side == RL_LEFT) d->show.right = d->show.left + (int)r->w / 2;
                else if (side == RL_RIGHT) d->show.left = d->show.right - (int)r->w / 2;
                else if (side == RL_TOP) d->show.bottom = d->show.top + (int)r->h / 2;
                else d->show.top = d->show.bottom - (int)r->h / 2;
            } else {                                     /* its middle: into it */
                if (r->node == from) return;
                d->t.to = RL_TO_STACK; d->t.id = n->id; d->t.at = -1;
            }
            d->none = 0;
            return;
        }
    }
}
/* the outline, inverted (twice: gone) -- over the panels: a DC that doesn't clip the children (no DCX_USESTYLE) */
static void dock_frame(const dock *d)
{
    HDC dc;
    int t = DPX(3);
    const RECT *r = &d->show;
    if (d->none) return;
    dc = GetDCEx(workwin, NULL, DCX_CACHE | DCX_CLIPSIBLINGS);
    PatBlt(dc, r->left, r->top, r->right - r->left, t, DSTINVERT);
    PatBlt(dc, r->left, r->bottom - t, r->right - r->left, t, DSTINVERT);
    PatBlt(dc, r->left, r->top + t, t, r->bottom - r->top - 2 * t, DSTINVERT);
    PatBlt(dc, r->right - t, r->top + t, t, r->bottom - r->top - 2 * t, DSTINVERT);
    ReleaseDC(workwin, dc);
}
static void dock_end(int apply)
{
    dock_frame(&cur_dock);
    if (apply && cur_dock.move) {                        /* (a floating tab's float, moved: not docked) */
        int fid = -1;
        if (rl_find_tab(&ws, press_tab, &fid) >= 0 && fid >= 0) {
            const RECT *r = &cur_dock.show;
            ws.fl[fid].maximized = 0;
            rl_float_bounds(&ws, ws.fl[fid].id, r->left, r->top, r->right - r->left, ws.fl[fid].minimized ? ws.fl[fid].h : r->bottom - r->top);
            work_layout();
        }
    } else if (apply && !cur_dock.none && rl_move(&ws, press_tab, &cur_dock.t)) {
        int fid;
        rl_activate(&ws, press_tab);
        if (rl_find_tab(&ws, press_tab, &fid) >= 0 && fid >= 0) rl_raise(&ws, ws.fl[fid].id);   /* (into a float: it on top) */
        work_layout();
        {   panel *p = find_panel(press_tab); if (p) SetFocus(p->w); }
    }
    tabdrag = 0; press_tab = 0;
    if (GetCapture() == workwin) ReleaseCapture();
}

static int menu_tab = 0;                                 /* the tab whose menu is up */
static void tab_command(int r);
static void tab_menu(HWND w, int tab, int x, int y)
{
    HMENU m = CreatePopupMenu();
    POINT pt;
    panel *p = find_panel(tab);
    int fid = -1;
    rl_find_tab(&ws, tab, &fid);
    if (fid < 0) {
        AppendMenu(m, MF_STRING, 1, "Move to the &right");
        AppendMenu(m, MF_STRING, 2, "Move &below");
        AppendMenu(m, MF_STRING, 3, "Move to the &left");
        AppendMenu(m, MF_STRING, 4, "Move &above");
        AppendMenu(m, MF_STRING, 5, "&Float");
    } else AppendMenu(m, MF_STRING, 6, "&Dock");
    if (p && p->closable) { AppendMenu(m, MF_SEPARATOR, 0, 0); AppendMenu(m, MF_STRING, 9, "&Close"); }
    pt.x = x; pt.y = y; ClientToScreen(w, &pt);
    menu_tab = tab;
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, w, NULL);   /* (its choice comes as WM_COMMAND) */
    DestroyMenu(m);
}
static void tab_command(int r)
{
    int tab = menu_tab, st;
    if (r >= 1 && r <= 4 && (st = rl_find_tab(&ws, tab, 0)) >= 0) {   /* beside its own stack: a stack of its own there */
        rl_target t;
        static const int side[5] = { 0, RL_RIGHT, RL_BOTTOM, RL_LEFT, RL_TOP };
        memset(&t, 0, sizeof t);
        t.to = RL_TO_SPLIT; t.id = ws.node[st].id; t.side = side[r]; t.at = -1;
        if (ws.node[st].ntab > 1) rl_move(&ws, tab, &t);
        work_layout();
    } else if (r == 5 || r == 6) work_float_tab(tab, r == 5);
    else if (r == 9) work_close(tab);
}
/* a tab floated (in the middle of the workspace) or docked again (where rails puts a new one: the first stack) */
void work_float_tab(int tab, int on)
{
    if (on) {
        RECT rc;
        long w = DPX(380), h = DPX(300);
        GetClientRect(workwin, &rc);
        rl_float_tab(&ws, tab, (rc.right - w) / 2, (rc.bottom - h) / 2, w, h);
    } else {
        rl_target t;
        memset(&t, 0, sizeof t); t.to = RL_TO_DEFAULT; t.at = -1;
        rl_move(&ws, tab, &t);
    }
    rl_activate(&ws, tab);
    work_layout();
}
/* Window > Float or dock this panel: the one with the keyboard (else the figure last brought forward) */
void work_float_toggle(void)
{
    HWND f = GetFocus();
    int i, tab = 0, fid = -1;
    for (i = 0; i < npn; i++) if (f && (pn[i].w == f || IsChild(pn[i].w, f))) { tab = pn[i].tab; break; }
    if (!tab) tab = work_figure();
    if (rl_find_tab(&ws, tab, &fid) < 0) return;
    work_float_tab(tab, fid < 0);
}

static LRESULT CALLBACK WorkProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT rc;
        int i;
        GetClientRect(w, &rc);
        nth = 0;
        if (ws.root < 0) fill_sys(dc, &rc, COLOR_APPWORKSPACE);
        else {
            fill_sys(dc, &rc, COLOR_BTNFACE);                          /* (the gaps: what shows between the panels) */
            for (i = 0; i < nrect; i++) if (ws.node[rects[i].node].kind == RL_STACK) strip(dc, &rects[i]);
        }
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: work_layout(); return 0;
    case WM_SETCURSOR: {
        POINT pt;
        gaphit g;
        GetCursorPos(&pt); ScreenToClient(w, &pt);
        if (LOWORD(lp) == HTCLIENT && gap_at(pt.x, pt.y, &g)) { SetCursor(LoadCursor(NULL, g.row ? IDC_SIZEWE : IDC_SIZENS)); return TRUE; }
        break;
    }
    case WM_PARENTNOTIFY:                                /* a click in a float's panel: that float on top */
        if (LOWORD(wp) == WM_LBUTTONDOWN && nford > 1) {
            int k, tab, e, x = (short)LOWORD(lp), y = (short)HIWORD(lp);
            if (float_hit(x, y, &k, &tab, &e) != FH_NONE && ford[nford - 1] != k) { rl_raise(&ws, ws.fl[k].id); work_layout(); }
        }
        break;
    case WM_LBUTTONDBLCLK: {                             /* a float's caption, double-clicked: docked again, its tabs and all */
        int k, tab, e, x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (float_hit(x, y, &k, &tab, &e) == FH_MOVE) {
            int list[RL_MAXT], n = ws.node[ws.fl[k].stack].ntab, j;
            memcpy(list, ws.node[ws.fl[k].stack].tab, (size_t)n * sizeof list[0]);
            for (j = 0; j < n; j++) { rl_target t; memset(&t, 0, sizeof t); t.to = RL_TO_DEFAULT; t.at = -1; rl_move(&ws, list[j], &t); }
            work_layout();
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp), i;
        POINT pt;
        pt.x = x; pt.y = y;
        {   int k, tab, e, h = float_hit(x, y, &k, &tab, &e);
            if (h != FH_NONE) {
                int id = ws.fl[k].id;
                if (ford[nford - 1] != k) { rl_raise(&ws, id); work_layout(); }
                if (h == FH_CLOSE) work_close(tab);
                else if (h == FH_TAB) {
                    rl_activate(&ws, tab); work_layout(); { panel *p = find_panel(tab); if (p) SetFocus(p->w); }
                    if (tab == TAB_NET || tab >= TAB_CHART0) last_fig = tab;
                    {   RECT fr; float_rect(k, &fr); press_off.x = x - fr.left; press_off.y = y - fr.top; }
                    press_tab = tab; press_pt = pt; tabdrag = 0; SetCapture(w);
                } else if (h == FH_MIN) { rl_toggle_min(&ws, id); work_layout(); }
                else if (h == FH_MAX) { RECT rc; GetClientRect(w, &rc); rl_toggle_max(&ws, id, rc.right, rc.bottom); work_layout(); }
                else {                                   /* the caption: moved; the border: sized */
                    for (k = 0; k < ws.nfl && ws.fl[k].id != id; k++) ;
                    fdrag = 1; fdrag_k = k; fdrag_edges = h == FH_SIZE ? e : 0; fdrag_pt = pt;
                    float_rect(k, &fdrag_r0); fdrag_r = fdrag_r0;
                    SetCapture(w);
                    {   dock d; d.none = 0; d.show = fdrag_r; dock_frame(&d); }
                }
                return 0;
            }
        }
        for (i = 0; i < nth; i++) if (PtInRect(&th[i].r, pt)) {
            if (!IsRectEmpty(&th[i].x) && PtInRect(&th[i].x, pt)) work_close(th[i].tab);
            else {
                rl_activate(&ws, th[i].tab); work_layout(); { panel *p = find_panel(th[i].tab); if (p) SetFocus(p->w); }
                if (th[i].tab == TAB_NET || th[i].tab >= TAB_CHART0) last_fig = th[i].tab;
                press_tab = th[i].tab; press_pt = pt; tabdrag = 0; SetCapture(w);   /* (and perhaps a drag: once it moves) */
            }
            return 0;
        }
        if (gap_at(x, y, &drag)) {
            dragging = 1; SetCapture(w);
            drag_at = drag.row ? x : y;
            drag_bar(w, drag_at);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (fdrag) {                                     /* a float moved or sized: the outline follows */
            int dx = (short)LOWORD(lp) - fdrag_pt.x, dy = (short)HIWORD(lp) - fdrag_pt.y, mw = DPX(140), mh = TAB_H + 2 * FB + DPX(40);
            RECT r = fdrag_r0;
            dock d;
            if (!fdrag_edges) OffsetRect(&r, dx, dy);
            else {
                if (fdrag_edges & 1) r.left = r.right - mw < r.left + dx ? r.right - mw : r.left + dx;
                if (fdrag_edges & 2) r.right = r.left + mw > r.right + dx ? r.left + mw : r.right + dx;
                if (fdrag_edges & 4) r.top = r.bottom - mh < r.top + dy ? r.bottom - mh : r.top + dy;
                if (fdrag_edges & 8) r.bottom = r.top + mh > r.bottom + dy ? r.top + mh : r.bottom + dy;
            }
            if (!EqualRect(&r, &fdrag_r)) { d.none = 0; d.show = fdrag_r; dock_frame(&d); fdrag_r = r; d.show = fdrag_r; dock_frame(&d); }
            return 0;
        }
        if (press_tab) {                                 /* a tab held: dragged, once it has moved a little */
            int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
            dock d;
            if (!tabdrag) {
                if (abs(x - press_pt.x) < DPX(6) && abs(y - press_pt.y) < DPX(6)) return 0;
                tabdrag = 1; cur_dock.none = 1;
                SetCursor(LoadCursor(NULL, IDC_SIZEALL));
            }
            if (GetAsyncKeyState(VK_ESCAPE) < 0) { dock_end(0); return 0; }   /* (Escape: back where it was) */
            dock_at(press_tab, x, y, &d);
            if (d.none != cur_dock.none || memcmp(&d.show, &cur_dock.show, sizeof d.show) || memcmp(&d.t, &cur_dock.t, sizeof d.t)) {
                dock_frame(&cur_dock); cur_dock = d; dock_frame(&cur_dock);
            }
            return 0;
        }
        if (dragging) {
            int at = drag.row ? (short)LOWORD(lp) : (short)HIWORD(lp), lo = (int)drag.a0 + DPX(60), hi = (int)(drag.a0 + drag.len) - DPX(60);
            if (at < lo) at = lo;
            if (at > hi) at = hi;
            if (at != drag_at) { drag_bar(w, drag_at); drag_at = at; drag_bar(w, drag_at); }
        }
        return 0;
    case WM_LBUTTONUP:
        if (fdrag) {                                     /* where the outline was let go: the float's bounds (no longer maximised) */
            dock d;
            d.none = 0; d.show = fdrag_r; dock_frame(&d);
            fdrag = 0; ReleaseCapture();
            if (fdrag_k >= 0 && fdrag_k < ws.nfl && !EqualRect(&fdrag_r, &fdrag_r0)) {
                ws.fl[fdrag_k].maximized = 0;
                rl_float_bounds(&ws, ws.fl[fdrag_k].id, fdrag_r.left, fdrag_r.top, fdrag_r.right - fdrag_r.left,
                                ws.fl[fdrag_k].minimized ? ws.fl[fdrag_k].h : fdrag_r.bottom - fdrag_r.top);
                work_layout();
            }
            return 0;
        }
        if (press_tab) { if (tabdrag) dock_end(1); else { press_tab = 0; ReleaseCapture(); } return 0; }
        if (dragging) {
            int i = rl_find_node(&ws, drag.split);
            drag_bar(w, drag_at);
            dragging = 0; ReleaseCapture();
            if (i >= 0) {                                /* the split's two children: their weights at the bar's place (once) */
                const rl_node *a = &ws.node[ws.node[i].child[drag.k]];
                long first = drag_at - GAP / 2 - drag.a0, span = drag.len - GAP;
                if (a->size != RL_UNSET) ws.node[ws.node[i].child[drag.k]].size = first > DPX(40) ? first : DPX(40);   /* (a fixed width: the new width) */
                else if (ws.node[ws.node[i].child[drag.k + 1]].size != RL_UNSET) ws.node[ws.node[i].child[drag.k + 1]].size = span - first > DPX(40) ? span - first : DPX(40);
                else if (span > 0) rl_split_at(&ws, drag.split, drag.k, (s32)((first << 16) / span));
                work_layout();
            }
        }
        return 0;
    case WM_COMMAND: if (LOWORD(wp) >= 1 && LOWORD(wp) <= 9) tab_command(LOWORD(wp)); return 0;
    case WM_RBUTTONUP: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp), i;
        POINT pt;
        pt.x = x; pt.y = y;
        {   int k, tab, e;                               /* (a floating tab's menu, as a docked one's) */
            if (float_hit(x, y, &k, &tab, &e) != FH_NONE) { if (tab) tab_menu(w, tab, x, y); return 0; } }
        for (i = 0; i < nth; i++) if (PtInRect(&th[i].r, pt)) { tab_menu(w, th[i].tab, x, y); return 0; }
        return 0;
    }
    }
    return DefWindowProc(w, m, wp, lp);
}

int work_register(void)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WorkProc; wc.hInstance = hinst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = "StarStereoWork";
    if (!RegisterClass(&wc)) return 0;
    wc.style = CS_DBLCLKS;                               /* (a float's frame: a double click on its caption docks it) */
    wc.lpfnWndProc = FloatProc; wc.lpszClassName = "StarStereoFloat";
    return RegisterClass(&wc) != 0;
}
HWND work_create(HWND parent)
{
    rl_init(&ws);
    tabfont = CreateFont(-DPX(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face());
    workwin = CreateWindow("StarStereoWork", NULL, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 0, 0, parent, NULL, hinst, NULL);
    return workwin;
}

/* ---- the layout kept with the document (SSD.H's hooks): an account's tab is named by its result's PLACE in the list
   (TAB_TEXT0 + 1 + index) -- uids are this session's -- and named again by the new uids when it comes back ---- */
static int res_index_of_uid(int uid) { int i; for (i = 0; i < nres; i++) if (results[i].uid == uid) return i; return -1; }
const char *work_layout_text(void)
{
    static rl_state c;
    static char buf[6000];
    int i, k;
    c = ws;
    for (i = 0; i < RL_MAXN; i++) if (c.node[i].kind == RL_STACK)
        for (k = c.node[i].ntab - 1; k >= 0; k--) {
            int tab = c.node[i].tab[k], ri;
            long base = tab >= TAB_CHART0 ? TAB_CHART0 : TAB_TEXT0;
            if (tab < TAB_TEXT0 || tab == TAB_CHART0) continue;   /* (the panels, the Mohr diagram: as they are) */
            if ((ri = res_index_of_uid((int)(tab - base))) < 0) { rl_close(&c, tab); continue; }
            rl_rename_tab(&c, tab, -(int)(base + 1 + ri));   /* (negative while renaming: no clash with an id not yet done) */
        }
    for (i = 0; i < RL_MAXN; i++) if (c.node[i].kind == RL_STACK) {
        for (k = 0; k < c.node[i].ntab; k++) if (c.node[i].tab[k] < 0) c.node[i].tab[k] = -c.node[i].tab[k];
        if (c.node[i].active < 0) c.node[i].active = -c.node[i].active;
    }
    if (!rl_write(&c, buf, sizeof buf)) return 0;
    return buf;
}
void work_layout_load(const char *t)
{
    static rl_state L;
    int i, k;
    if (!rl_read(&L, t)) return;
    for (i = 0; i < RL_MAXN; i++) if (L.node[i].kind == RL_STACK)
        for (k = L.node[i].ntab - 1; k >= 0; k--) {
            int tab = L.node[i].tab[k], id;
            if (tab == TAB_CONSOLE) con_make();          /* (made the first time they are wanted: here, the document's) */
            if (tab == TAB_PROPS) props_make();
            if (tab < TAB_TEXT0) { if (!find_panel(tab)) rl_close(&L, tab); continue; }
            if (tab == TAB_CHART0) { if (!(show_mohr && fault_have && chart_make(-1))) rl_close(&L, tab); continue; }
            id = tab > TAB_CHART0 ? chart_make((int)(tab - TAB_CHART0 - 1)) : text_make(tab - TAB_TEXT0 - 1);   /* (the result at that place: its tab made, by its new uid) */
            if (!id) { rl_close(&L, tab); continue; }
            rl_rename_tab(&L, tab, -id);
        }
    for (i = 0; i < RL_MAXN; i++) if (L.node[i].kind == RL_STACK) {
        for (k = 0; k < L.node[i].ntab; k++) if (L.node[i].tab[k] < 0) L.node[i].tab[k] = -L.node[i].tab[k];
        if (L.node[i].active < 0) L.node[i].active = -L.node[i].active;
    }
    rl_cleanup(&L);
    ws = L;
    work_layout();
}

/* a panel as a float sized to hold cw x ch (a tool's form), in the upper middle -- or, in the layout already, brought
   forward (docked or floating, wherever it was put) */
void work_float_new(int tab, int cw, int ch)
{
    if (rl_find_tab(&ws, tab, 0) < 0) {
        RECT rc;
        rl_target t;
        long w = cw + 2 * FB, h = ch + 2 * FB + TAB_H;
        GetClientRect(workwin, &rc);
        memset(&t, 0, sizeof t);
        t.to = RL_TO_NEWFLOAT; t.w = w; t.h = h;
        t.x = (rc.right - w) / 2 + (ws.nfl % 6) * DPX(24); t.y = (rc.bottom - h) / 3 + (ws.nfl % 6) * DPX(24);   /* (cascaded: one more down and right, as 3.1 placed new windows) */
        if (t.x + w > rc.right) t.x = rc.right - w;
        if (t.y + h > rc.bottom) t.y = rc.bottom - h;
        if (t.x < 0) t.x = 0;
        if (t.y < 0) t.y = 0;
        rl_add(&ws, tab, &t);
    }
    work_show(tab);
}

/* another scale (from olddpi to dpi): the tabs' font again, and every panel's fixed size and float's place scaled,
   so each is the same size to the eye on the new monitor */
void work_rescale(int olddpi)
{
    HFONT n = CreateFont(-DPX(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face());
    if (tabfont) DeleteObject(tabfont);
    tabfont = n;
    rl_scale(&ws, dpi, olddpi);
}
