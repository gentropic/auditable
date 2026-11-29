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
typedef struct { int tab; HWND w; char title[48]; int closable; } panel;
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
    strncpy(p->title, title, sizeof p->title - 1); p->title[sizeof p->title - 1] = 0;
}
void work_title(int tab, const char *title)
{
    panel *p = find_panel(tab);
    if (!p) return;
    strncpy(p->title, title, sizeof p->title - 1); p->title[sizeof p->title - 1] = 0;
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
    work_layout_();
    if (measure) { t_layout = (long)(GetTickCount() - t0); app_timing(); }
}
static void work_layout_(void)
{
    RECT rc;
    HDWP dw;
    int i, k, fid, st;
    if (!workwin) return;
    GetClientRect(workwin, &rc);
    rl_layout(&ws, 0, 0, rc.right, rc.bottom, GAP, rects, &nrect);
    dw = BeginDeferWindowPos(npn);
    for (i = 0; i < npn; i++) {
        int shown = 0;
        st = rl_find_tab(&ws, pn[i].tab, &fid);
        if (st >= 0 && fid < 0 && ws.node[st].active == pn[i].tab) {
            for (k = 0; k < nrect; k++) if (rects[k].node == st) break;
            if (k < nrect && rects[k].h > TAB_H) {
                if (dw) dw = DeferWindowPos(dw, pn[i].w, HWND_TOP, (int)rects[k].x, (int)rects[k].y + TAB_H, (int)rects[k].w, (int)rects[k].h - TAB_H, SWP_SHOWWINDOW | SWP_NOACTIVATE);
                shown = 1;
            }
        }
        if (!shown && dw) dw = DeferWindowPos(dw, pn[i].w, 0, 0, 0, 0, 0, SWP_HIDEWINDOW | SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (dw) EndDeferWindowPos(dw);
    InvalidateRect(workwin, NULL, TRUE);
}

/* a short workspace (640 x 480): too low for the layers and a form one above the other */
int work_small(void) { RECT rc; if (!workwin) return 0; GetClientRect(workwin, &rc); return rc.bottom < DPX(600); }

/* ---- the figure last brought forward (Copy, Print, Export act on it) ---- */
static long last_fig = TAB_NET;
int work_figure(void) { return find_panel(last_fig) && rl_find_tab(&ws, last_fig, 0) >= 0 ? (int)last_fig : TAB_NET; }

/* ---- where a panel goes when it is shown and isn't in the layout ---- */
static int stack_of(int tab) { int fid, st = rl_find_tab(&ws, tab, &fid); return st >= 0 ? ws.node[st].id : -1; }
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
        else if (tab == TAB_CONSOLE && stack_of(TAB_NET) >= 0) { t.to = RL_TO_SPLIT; t.id = stack_of(TAB_NET); t.side = RL_BOTTOM; }   /* (the console: under the net) */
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
    if (tab == TAB_NET || tab >= TAB_CHART0) last_fig = tab;
    work_layout();
    {   panel *p = find_panel(tab); if (p && p->w) SetFocus(p->w); }
}
void work_reset(void)                                    /* the arrangement a new document starts with */
{
    rl_init(&ws);
    work_show(TAB_TREE);
    work_show(TAB_NET);
    work_show(TAB_TABLE);
    rl_activate(&ws, TAB_NET);
    {   int i; for (i = 0; i < npn; i++) if (pn[i].tab >= TAB_TEXT0) work_show(pn[i].tab); }
    rl_activate(&ws, TAB_NET);
    {   int st = rl_find_tab(&ws, TAB_TREE, 0);          /* (the layers' width fixed after the rest is placed: wrapping a node in a
                                                            split moves its size to the split -- rails's placeStack) */
        if (st >= 0) ws.node[st].size = DPX(190); }
    work_layout();
}

/* ---- the strips and the splitters, drawn ---- */
static void strip(HDC dc, const rl_rect *r)
{
    const rl_node *n = &ws.node[r->node];
    RECT s;
    int k, x = (int)r->x + DPX(2);
    HFONT old;
    s.left = (int)r->x; s.top = (int)r->y; s.right = (int)(r->x + r->w); s.bottom = (int)r->y + TAB_H;
    fill_sys(dc, &s, COLOR_BTNFACE);
    old = (HFONT)SelectObject(dc, tabfont);
    SetBkMode(dc, TRANSPARENT);
    for (k = 0; k < n->ntab && nth < (int)(sizeof th / sizeof th[0]); k++) {
        panel *p = find_panel(n->tab[k]);
        const char *t = p ? p->title : "?";
        SIZE z;
        RECT b;
        int act = n->active == n->tab[k], wd;
        GetTextExtentPoint(dc, t, (int)strlen(t), &z);
        wd = z.cx + DPX(16) + (p && p->closable ? DPX(14) : 0);
        b.left = x; b.right = x + wd; b.top = s.top + (act ? DPX(2) : DPX(4)); b.bottom = s.bottom;
        if (b.right > s.right) b.right = s.right;
        fill_sys(dc, &b, act ? COLOR_WINDOW : COLOR_BTNFACE);
        {   HPEN hp = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNSHADOW)), op = (HPEN)SelectObject(dc, hp);
            MoveToEx(dc, b.left, b.bottom, 0); LineTo(dc, b.left, b.top); LineTo(dc, b.right - 1, b.top); LineTo(dc, b.right - 1, b.bottom);
            SelectObject(dc, op); DeleteObject(hp); }
        SetTextColor(dc, GetSysColor(act ? COLOR_WINDOWTEXT : COLOR_BTNTEXT));
        TextOut(dc, b.left + DPX(8), b.top + (b.bottom - b.top - z.cy) / 2, t, (int)strlen(t));
        th[nth].tab = n->tab[k]; th[nth].r = b;
        SetRectEmpty(&th[nth].x);
        if (p && p->closable) {                          /* the close box: a small x */
            RECT c;
            HPEN hp = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNTEXT)), op = (HPEN)SelectObject(dc, hp);
            c.right = b.right - DPX(5); c.left = c.right - DPX(8); c.top = b.top + (b.bottom - b.top) / 2 - DPX(4); c.bottom = c.top + DPX(8);
            MoveToEx(dc, c.left, c.top, 0); LineTo(dc, c.right, c.bottom); MoveToEx(dc, c.left, c.bottom - 1, 0); LineTo(dc, c.right, c.top - 1);
            SelectObject(dc, op); DeleteObject(hp);
            InflateRect(&c, DPX(2), DPX(2));
            th[nth].x = c;
        }
        nth++;
        x = b.right + DPX(1);
    }
    SelectObject(dc, old);
    {   HPEN hp = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNSHADOW)), op = (HPEN)SelectObject(dc, hp);   /* the strip's foot */
        MoveToEx(dc, s.left, s.bottom - 1, 0); LineTo(dc, s.right, s.bottom - 1);
        SelectObject(dc, op); DeleteObject(hp); }
}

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

/* ---- a tab dragged to another place ---- */
typedef struct { rl_target t; RECT show; int none; } dock;
static int press_tab = 0, tabdrag = 0;
static POINT press_pt;
static dock cur_dock;

/* where a tab let go at (x, y) would go, and the rectangle that shows it; none: back where it was */
static void dock_at(int tab, int x, int y, dock *d)
{
    RECT rc;
    int i, k, from = rl_find_tab(&ws, tab, 0), edge = DPX(12);
    memset(d, 0, sizeof *d);
    d->t.at = -1; d->none = 1;
    GetClientRect(workwin, &rc);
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
    if (apply && !cur_dock.none && rl_move(&ws, press_tab, &cur_dock.t)) {
        rl_activate(&ws, press_tab);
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
    AppendMenu(m, MF_STRING, 1, "Move to the &right");
    AppendMenu(m, MF_STRING, 2, "Move &below");
    AppendMenu(m, MF_STRING, 3, "Move to the &left");
    AppendMenu(m, MF_STRING, 4, "Move &above");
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
    } else if (r == 9) work_close(tab);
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
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp), i;
        POINT pt;
        pt.x = x; pt.y = y;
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
