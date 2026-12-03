/*
 * NETWIN.C -- the net's window: the lasso, measuring, turning the view, snapping to the data, Look down, and
 * the net's own menu.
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

/* a lasso drawn on the net: its corners (window pixels); a short drag or a click picks the nearest point instead */
#define LASSO 400
static int lx[LASSO], ly[LASSO], nlx, lassoing;
static void net_menu(HWND w, int x, int y);
static void lasso_to(HWND w, int x, int y)               /* a corner more, its segment drawn (XOR: erased by the repaint) */
{
    HDC dc;
    if (nlx && (lx[nlx - 1] - x) * (lx[nlx - 1] - x) + (ly[nlx - 1] - y) * (ly[nlx - 1] - y) < 9) return;
    if (nlx == LASSO) return;
    lx[nlx] = x; ly[nlx] = y; nlx++;
    if (nlx < 2) return;
    dc = GetDC(w);
    SetROP2(dc, R2_NOT);
    MoveToEx(dc, lx[nlx - 2], ly[nlx - 2], NULL); LineTo(dc, x, y);
    ReleaseDC(w, dc);
}

/* the measurement: what the keys held say it is (Shift a small circle on A-B, Ctrl one about A) */
static int meas_mode_of(WPARAM wp) { return (wp & MK_SHIFT) ? MS_DIAM : (wp & MK_CONTROL) ? MS_ABOUT : MS_GC; }
static void meas_clear(void)
{
    if (!meas.on) return;
    meas.on = 0; measuring = 0;
    if (netwin) InvalidateRect(netwin, NULL, FALSE);
    set_status("the measurement cleared");
}
/* the view turned (Rotate on the net): a drag turns the sphere about the net's centre, the point grabbed staying under
   the mouse (the turn taking where it was to where it is, added to the turn there was); the contours wait for the
   button to come up */
static int turning = 0;
static dvec turn_from, turn_was[3];
static int view_dir(int x, int y, dvec *d)               /* the direction under a point of the net, in the view's frame */
{
    int ok;
    st_hold = 1; ok = net_dir(&last, x, y, d); st_hold = 0;
    return ok;
}
static void turned_say(void)
{
    char t[80], a[16];
    dvec d;
    if (!st_turned) { set_status("the view: north up, the centre straight down"); return; }
    d.e = 0; d.n = 0; d.u = -FRAC_ONE;
    st_from_view(&d, &d); st_lower(&d); fatt(a, &d, 0);
    sprintf(t, "the view turned: its centre looks at %s (Home: north up again)", a);
    set_status(t);
}
static int net_slow;                                     /* the last whole picture took long: turning, the data alone */
static void view_changed(int quick)
{
    net_turning = quick;                                 /* (a drag: the lattice's contours turn with it, live) */
    net_quick = quick && net_slow;
    if (!quick) doc_counts_view_stale();                 /* (let go: the square grid's counted again in the view as it is;
                                                            the lattice's are the world's, and stand) */
    net_dirty = 1;
    if (netwin) InvalidateRect(netwin, NULL, FALSE);
}
static void view_reset(void)
{
    st_view_reset();
    view_changed(0);
    turned_say();
}
/* snapping: a measurement's end (or the direction to look down) pulled onto a datum drawn near the mouse -- a pole or a
   line of any shown layer whose points are on -- so the angle between two planes is theirs, not the hand's. The
   directions gathered when a drag starts (the layers can't change during it); Ctrl+Shift+M turns it off and on */
int snap_on = 1;
#define SNAP_PX 8
static dvec *snap_d = 0;
static long snap_n = 0;
static void snap_gather(void)
{
    int keep = active, i;
    long k = 0, j;
    for (i = 0; i < nlayers; i++) if (layers[i].visible && layers[i].points) k += doc_count(layers[i].ds, 0, 0);
    free(snap_d); snap_d = 0; snap_n = 0;
    if (!snap_on || !k || !(snap_d = (dvec *)malloc((size_t)k * sizeof *snap_d))) return;
    for (i = 0; i < nlayers; i++) {
        if (!layers[i].visible || !layers[i].points) continue;
        doc_select(layers[i].ds);
        for (j = 0; j < nrows && snap_n < k; j++) if (data_valid(&rows[j])) snap_d[snap_n++] = rows[j].d;
    }
    doc_select(keep);
}
static int snap_to(int x, int y, dvec *d)                /* d: the direction under (x, y), or the datum drawn there */
{
    long i, best = -1, bd = (long)SNAP_PX * SNAP_PX + 1, e;
    int px, py;
    if (!net_dir(&last, x, y, d)) return -1;
    if (!snap_on) return 0;
    for (i = 0; i < snap_n; i++) {
        net_dot(&last, &snap_d[i], &px, &py);
        e = (long)(px - x) * (px - x) + (long)(py - y) * (py - y);
        if (e < bd) { bd = e; best = i; }
    }
    if (best < 0) return 0;
    if (st_dot(d, &snap_d[best]) < 0) { d->e = -snap_d[best].e; d->n = -snap_d[best].n; d->u = -snap_d[best].u; }
    else *d = snap_d[best];                              /* (the datum's end on the mouse's side) */
    return 1;
}
static int snapped_a, snapped_b;
static void snap_say(char *t)                            /* which ends were snapped, after the measurement's words */
{
    if (snapped_a && snapped_b) strcat(t, "  (both ends on data)");
    else if (snapped_a || snapped_b) strcat(t, snapped_a ? "  (A on a datum)" : "  (B on a datum)");
}
static void snap_toggle(void)
{
    snap_on = !snap_on;
    set_status(snap_on ? "the measurement snaps to the data near the mouse (Ctrl+Shift+M: not)"
                       : "the measurement goes where the mouse is, the data let be (Ctrl+Shift+M: snap again)");
}
/* the view turned to look down d: the turn taking where d is now to the centre, as a drag from it to there would */
static void look_down(const dvec *d)
{
    dvec v, down, ax;
    s32 ang;
    int i;
    char t[120], a[16];
    st_to_view(d, &v);
    if (v.u > 0) { v.e = -v.e; v.n = -v.n; v.u = -v.u; }  /* (an axis: the end in the lower half of the view) */
    down.e = 0; down.n = 0; down.u = -FRAC_ONE;
    if ((ang = geo_angle(&v, &down, 0)) > FIX(1) / 64) {
        dvec was[3];
        st_cross(&v, &down, &ax); st_unit(&ax);
        for (i = 0; i < 3; i++) was[i] = st_vc[i];
        for (i = 0; i < 3; i++) geo_rotate(&was[i], &ax, ang, &st_vc[i]);
        st_view_tidy();
        st_turned = 1;
    }
    view_changed(0);
    v = *d; st_lower(&v); fatt(a, &v, 0);
    sprintf(t, "looking down %s (Home: north up again)", a);
    set_status(t);
}
/* the console's look: north up first, then down d (0: north up, the centre straight down) -- the same view from any
   view before it, so a script's figure comes out the same */
void net_look(const dvec *d)
{
    st_view_reset();
    if (d) look_down(d); else view_reset();
}
static void meas_overlay(HDC dc)                         /* the measurement over the net's picture, on the screen only */
{
    gdi g;
    canvas c = last;
    if (!meas.on || last.r <= 0) return;
    gdi_open(&g, dc, last.u, 1);
    c.ctx = &g;
    c.line = g_line; c.dline = g_dline; c.circle = g_circle; c.fill = g_fill; c.rect = g_rect; c.text = g_text; c.clip = g_clip; c.twidth = g_twidth; c.lineq = 0;
    c.poly = g_poly;
    meas_draw(&c);
    gdi_close(&g);
}
static void net_tool_set(int t)
{
    static const char *const SAY[3] = {
        "Select: drag a lasso round points, or click one (Shift adds, Ctrl takes away)",
        "Measure: drag from one direction to another (Shift: the small circle on them; Ctrl: about the first). Esc clears",
        "Rotate: drag the net to turn the view (the data stay as they are); Home puts north up again" };
    if (t == net_tool && t) t = 0;                       /* (Ctrl+M again: back to selecting) */
    meas.on = 0; measuring = 0;
    net_tool = t;
    if (netwin) InvalidateRect(netwin, NULL, FALSE);
    if (bar) InvalidateRect(bar, NULL, FALSE);
    set_status(SAY[t]);
}

LRESULT CALLBACK NetProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_SETCURSOR:
        if (net_tool && LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursor(NULL, IDC_CROSS)); return TRUE; }
        break;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && turning) {                /* the drag let go: the view as it was before it */
            ReleaseCapture(); turning = 0;
            st_vc[0] = turn_was[0]; st_vc[1] = turn_was[1]; st_vc[2] = turn_was[2];
            view_changed(0); turned_say();
            return 0;
        }
        if (wp == VK_ESCAPE && meas.on) { if (measuring) ReleaseCapture(); meas_clear(); return 0; }
        if (wp == VK_HOME && st_turned) { view_reset(); return 0; }
        break;
    case WM_LBUTTONDOWN:
        SetFocus(w);
        if (net_tool == 2) {                             /* turning the view: from here */
            if (!view_dir((short)LOWORD(lp), (short)HIWORD(lp), &turn_from)) return 0;
            SetCapture(w);
            turn_was[0] = st_vc[0]; turn_was[1] = st_vc[1]; turn_was[2] = st_vc[2];
            turning = 1;
            return 0;
        }
        if (net_tool) {                                  /* measuring: A here, B where the mouse goes */
            dvec d;
            snap_gather();
            if ((snapped_a = snap_to((short)LOWORD(lp), (short)HIWORD(lp), &d)) < 0) return 0;
            snapped_b = snapped_a;
            SetCapture(w);
            meas.on = 1; meas.mode = meas_mode_of(wp); meas.a = meas.b = d;
            measuring = 1;
            InvalidateRect(w, NULL, FALSE);
            return 0;
        }
        SetCapture(w);
        lassoing = 1; nlx = 0;
        lasso_to(w, (short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_LBUTTONUP:
        if (turning) {
            ReleaseCapture();
            turning = 0;
            hover_text[0] = 0;
            view_changed(0);
            turned_say();
            return 0;
        }
        if (measuring) {
            char t[200];
            ReleaseCapture();
            measuring = 0;
            hover_text[0] = 0;
            free(snap_d); snap_d = 0; snap_n = 0;
            if (geo_angle(&meas.a, &meas.b, 0) < FIX(1) / 8) { meas_clear(); return 0; }   /* (a click, not a drag: cleared) */
            meas_describe(t);
            snap_say(t);
            set_status(t);
            if (net_tool == 1) con_print(t);             /* (the console's record keeps what was measured) */
            InvalidateRect(w, NULL, FALSE);
            return 0;
        }
        if (lassoing) {
            int mode = (wp & MK_SHIFT) ? SEL_ADD : (wp & MK_CONTROL) ? SEL_SUB : SEL_SET, i, x0 = 32767, x1 = -32767, y0 = 32767, y1 = -32767;
            ReleaseCapture();
            lassoing = 0;
            for (i = 0; i < nlx; i++) { if (lx[i] < x0) x0 = lx[i]; if (lx[i] > x1) x1 = lx[i]; if (ly[i] < y0) y0 = ly[i]; if (ly[i] > y1) y1 = ly[i]; }
            if (nlx < 3 || (x1 - x0 < 6 && y1 - y0 < 6)) sel_pick(&last, (short)LOWORD(lp), (short)HIWORD(lp), 6, mode == SEL_SET ? SEL_SET : mode);
            else sel_lasso(&last, lx, ly, nlx, mode);
            sel_status();
            refresh();
        }
        return 0;
    case WM_RBUTTONUP: net_menu(w, (short)LOWORD(lp), (short)HIWORD(lp)); return 0;
    case WM_PAINT:
        if (star_counting) { PAINTSTRUCT gp; BeginPaint(w, &gp); EndPaint(w, &gp); return 0; }   /* (mid-count: after it -- main.c) */
    {
        /* the picture kept in a bitmap: drawn again only when the data, a setting or the size changed (net_dirty);
           otherwise a copy -- a tab brought forward, a window uncovered cost nothing on any machine */
        static HBITMAP cache = 0;
        static int cw = 0, ch = 0;
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps), mem;
        HBITMAP old;
        RECT rc;
        GetClientRect(w, &rc);
        mem = CreateCompatibleDC(dc);
        if (!cache || cw != rc.right || ch != rc.bottom) {
            if (cache) DeleteObject(cache);
            cw = rc.right; ch = rc.bottom;
            cache = CreateCompatibleBitmap(dc, cw > 0 ? cw : 1, ch > 0 ? ch : 1);
            net_dirty = 1;
        }
        old = (HBITMAP)SelectObject(mem, cache);
        if (net_dirty) {
            DWORD t0 = GetTickCount();
            star_log("net", 0, '<');
            prepare();
            fig_kind = 1;                                /* (the net only: the charts have tabs of their own) */
            if (!smooth_on(mem) || !smooth_picture(mem, &rc, KS, base_name(), "File > Open (F2)", pal_of(mem), &last)) picture(mem, &rc, KS, 1, &last);
            net_dirty = 0;
            star_log("net", 0, '>');
            {   long ms = (long)(GetTickCount() - t0);
                if (!net_turning) net_slow = ms > 150;   /* (a slow machine: the next drag shows the data alone) */
                else if (ms > 150) net_quick = 1;      /* (a frame of a drag too slow: the rest of it the data alone) */
                if (measure) { t_net = ms; app_timing(); }
            }
        }
        BitBlt(dc, 0, 0, cw, ch, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteDC(mem);
        meas_overlay(dc);                                /* (over the copy: a drag redraws only this) */
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: InvalidateRect(w, NULL, FALSE); break;
    case WM_MOUSEMOVE: {
        dvec d;
        char t1[16], t2[16];
        if (lassoing) lasso_to(w, (short)LOWORD(lp), (short)HIWORD(lp));
        if (turning) {
            dvec to, ax;
            s32 ang;
            int i;
            if (view_dir((short)LOWORD(lp), (short)HIWORD(lp), &to) && (ang = geo_angle(&turn_from, &to, 0)) > FIX(1) / 16) {
                st_cross(&turn_from, &to, &ax); st_unit(&ax);
                for (i = 0; i < 3; i++) geo_rotate(&turn_was[i], &ax, ang, &st_vc[i]);
                st_view_tidy();
                st_turned = 1;
                view_changed(1);
            }
            return 0;
        }
        if (measuring) {
            int s = snap_to((short)LOWORD(lp), (short)HIWORD(lp), &d);
            if (s >= 0) { meas.b = d; snapped_b = s; meas.mode = meas_mode_of(wp); }
            meas_describe(hover_text);
            snap_say(hover_text);
            if (sbar) InvalidateRect(sbar, NULL, FALSE);
            InvalidateRect(w, NULL, FALSE);
            return 0;
        }
        if (net_dir(&last, (short)LOWORD(lp), (short)HIWORD(lp), &d)) {
            fatt(t1, &d, 1); fatt(t2, &d, 0);
            sprintf(hover_text, "plane %s   pole %s   (as a line: %s)", t1, t2, t2);
        } else hover_text[0] = 0;
        if (sbar) InvalidateRect(sbar, NULL, FALSE);
        return 0;
    }
    case WM_DESTROY: netwin = 0; break;
    }
    return DefWindowProc(w, m, wp, lp);
}
dvec click_dir;                   /* where the net was right-clicked (for a cone or a band) */
int click_ok;
static dvec look_d;                      /* ... and what Look down would look down: a datum there (look_on 1), the spot (0) */
static int look_on = -1;
static void net_menu(HWND w, int x, int y)
{
    HMENU m = CreatePopupMenu(), cone = CreatePopupMenu(), band = CreatePopupMenu();
    POINT pt;
    long k = sel_count();
    UINT some = k ? 0 : MF_GRAYED;
    if (!m || !cone || !band) return;
    click_ok = net_dir(&last, x, y, &click_dir);
    snap_gather();
    look_on = snap_to(x, y, &look_d);
    free(snap_d); snap_d = 0; snap_n = 0;
    if (meas.on) {                                /* the measurement: kept as data, kept drawn, or let go */
        dvec p;
        if (meas.mode == MS_GC) {
            UINT g = meas_pole(&p) ? 0 : MF_GRAYED;
            AppendMenu(m, MF_STRING | g, IDM_MPLANE, "The &plane through them, as a layer");
            AppendMenu(m, MF_STRING | g, IDM_MPOLE, "Its p&ole, as a layer");
        } else AppendMenu(m, MF_STRING, IDM_MAXIS, "The circle's &axis, as a layer");
        AppendMenu(m, MF_STRING, IDM_MENDS, "The &two ends, as a layer");
        AppendMenu(m, MF_STRING, IDM_MKEEP, meas.mode == MS_GC ? "&Keep the great circle drawn" : "&Keep the small circle drawn");
        AppendMenu(m, MF_STRING, IDM_MCLEAR, "&Clear the measurement\tEsc");
        AppendMenu(m, MF_SEPARATOR, 0, NULL);
    }
    AppendMenu(m, MF_STRING | (net_tool == 0 ? MF_CHECKED : 0), IDM_NSELECT, "Se&lect on the net");
    AppendMenu(m, MF_STRING | (net_tool == 1 ? MF_CHECKED : 0), IDM_NMEASURE, "Meas&ure on the net\tCtrl+M");
    AppendMenu(m, MF_STRING | (net_tool == 2 ? MF_CHECKED : 0), IDM_NROTATE, "Rotat&e on the net\tCtrl+R");
    AppendMenu(m, MF_STRING | (snap_on ? MF_CHECKED : 0), IDM_MSNAP, "S&nap the measurement to the data\tCtrl+Shift+M");
    AppendMenu(m, MF_STRING | (look_on < 0 ? MF_GRAYED : 0), IDM_NLOOK, look_on > 0 ? "Look do&wn this datum" : "Look do&wn here");
    AppendMenu(m, MF_STRING | (st_turned ? 0 : MF_GRAYED), IDM_NRESET, "North &up again\tHome");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(cone, MF_STRING, IDM_CONE5, "&5 degrees"); AppendMenu(cone, MF_STRING, IDM_CONE10, "&10 degrees");
    AppendMenu(cone, MF_STRING, IDM_CONE15, "1&5 degrees"); AppendMenu(cone, MF_STRING, IDM_CONE20, "&20 degrees");
    AppendMenu(cone, MF_STRING, IDM_CONE30, "&30 degrees");
    AppendMenu(band, MF_STRING, IDM_BAND10, "&10 degrees either side"); AppendMenu(band, MF_STRING, IDM_BAND20, "&20 degrees either side");
    AppendMenu(m, MF_POPUP | (click_ok ? 0 : MF_GRAYED), (UINT)cone, "&Cone round here");
    AppendMenu(m, MF_POPUP | (click_ok ? 0 : MF_GRAYED), (UINT)band, "&Band along the plane whose pole is here");
    AppendMenu(m, MF_STRING, IDM_SELEXPR, "By &expression...");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(m, MF_STRING, IDM_SELALL, "Select &all\tCtrl+A");
    AppendMenu(m, MF_STRING | some, IDM_SELNONE, "Select &none");
    AppendMenu(m, MF_STRING, IDM_SELINV, "&Invert the selection");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(m, MF_STRING | some, IDM_SELLAYER, "The selection to a new &layer");
    AppendMenu(m, MF_STRING | some, IDM_SELSET, "&Set a column for the selection...");
    AppendMenu(m, MF_STRING | some, IDM_SELDEL, "&Delete the selected rows");
    pt.x = x; pt.y = y;
    ClientToScreen(w, &pt);
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, frame, NULL);
    DestroyMenu(m);                                      /* (with its submenus) */
}
/* a direction as the console types it, whatever the dataset's convention: a line plunge->trend, a plane by its pole */
static void typed_line(char *s, const dvec *d)
{
    s32 tr, pl;
    char a[16], b[16];
    dvec w = *d;
    st_lower(&w); st_to_line(&w, &tr, &pl);
    fdec(a, pl, 16, 1); fdec(b, tr, 16, 1);
    sprintf(s, "%s->%s", a, b);
}
static void typed_plane(char *s, const dvec *pole)
{
    s32 dd, dip;
    char a[16], b[16];
    dvec w = *pole;
    st_lower(&w); st_to_plane(&w, &dd, &dip);
    if (data_conv) dd = deg_norm(dd - FIX(90));          /* (a strike, by the right-hand rule) */
    fdec(a, dd, 16, 1); fdec(b, dip, 16, 1);
    sprintf(s, "%s/%s", a, b);
}
void meas_command(int id)
{
    char c[160], a[24], b[24], t[200];
    dvec p, ax;
    s32 half;
    if (id == IDM_NSELECT || id == IDM_NMEASURE || id == IDM_NROTATE) { net_tool_set(id - IDM_NSELECT); return; }
    if (id == IDM_MCLEAR) { meas_clear(); return; }
    if (id == IDM_NRESET) { view_reset(); return; }
    if (id == IDM_MSNAP) { snap_toggle(); return; }
    if (id == IDM_NLOOK) { if (look_on >= 0) look_down(&look_d); return; }
    if (!meas.on) return;
    if (id == IDM_MKEEP) {                        /* a construction: Plot > Clear the constructions takes it */
        int ok;
        if (meas.mode == MS_GC) ok = meas_pole(&p) && ov_add(OV_PLANE, &p, 0, C_HI, 0, "");
        else if ((ok = meas_circle(&ax, &half)) != 0) {
            ok = ov_add(OV_SMALL, &ax, half, C_HI, 0, "");
            ax.e = -ax.e; ax.n = -ax.n; ax.u = -ax.u;
            if (ok) ov_add(OV_SMALL, &ax, half, C_HI, 0, "");
        }
        meas.on = 0;
        net_dirty = 1; if (netwin) InvalidateRect(netwin, NULL, FALSE);
        set_status(ok ? "kept drawn (Plot > Clear the constructions takes it away)" : "no room for another construction");
        return;
    } else {                                             /* as data: a layer of its own, the rows added as the console adds them */
        if (id == IDM_MPLANE) { if (!meas_pole(&p)) return; typed_plane(a, &p); sprintf(c, "add %s", a); }
        else if (id == IDM_MPOLE) { if (!meas_pole(&p)) return; typed_line(a, &p); sprintf(c, "add l %s", a); }
        else if (id == IDM_MAXIS) { if (!meas_circle(&ax, &half)) return; typed_line(a, &ax); sprintf(c, "add l %s", a); }
        else { typed_line(a, &meas.a); typed_line(b, &meas.b); sprintf(c, "add l %s %s", a, b); }
        if (!doc_new("measured")) { set_status("a document holds 16 datasets at most"); return; }
    }
    con_echo(c);
    strcpy(t, c);
    cmd_run(t);
    meas.on = 0;
    app_refresh();
}
