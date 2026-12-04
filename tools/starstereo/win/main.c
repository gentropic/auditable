/*
 * MAIN.C -- StarStereo 93 for Windows (STAR93.EXE): one 32-bit program for
 * Windows 3.1 with Win32s and every Windows after it.
 *
 * The frame is an MDI window of the day: a menu bar, our own toolbar and
 * status bar (BAR.C: 3.1 has no common controls to lend us), and inside
 * it the net's window (NETWIN.C). The net is drawn by the engine both editions
 * share (core/net.c) through a GDI canvas (GDI.C) -- the same calls that draw
 * the DOS edition's VGA screen draw this window, the printer's page and the
 * metafile put on the clipboard.
 *
 * This file: the frame, the picture, the commands and WinMain. Its other parts:
 * GDI.C, LAYERS.C (the layer tree), NETWIN.C, BAR.C, FILES.C (open, save) and
 * FIGURE.C (copy, print, export); what they share is in STAR93.H.
 *
 * The Win32s rules these files keep (and the build checks its imports for):
 * no threads, no comctl32, ANSI calls only, no enhanced metafiles, GDI
 * coordinates within 16 bits.
 */
#include <windows.h>
#include <shellapi.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doc.h"
#include "stats.h"
#include "lattice.h"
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


HINSTANCE hinst;
HWND frame;
int dpi = 96;
/* ClearType on NT 5.1 (XP) and later; elsewhere (3.1 + Win32s, 95, 98) the default -- an unknown quality there is
   left to chance */
int app_quality(void)
{
    DWORD v = GetVersion();
    int major = LOBYTE(LOWORD(v)), minor = HIBYTE(LOWORD(v));
    return !(v & 0x80000000UL) && (major > 5 || (major == 5 && minor >= 1)) ? 5 /* CLEARTYPE_QUALITY */ : DEFAULT_QUALITY;
}
HWND bar, sbar, netwin, list, treewin;
HMENU menu;
char status_text[200], hover_text[200];
static int show_bar = 1, show_status = 1;
char msg[160];
/* ---------------------------------------------------------------- the picture: the net and its panel */
canvas last;              /* where the net was last drawn on screen (for the mouse) */
int net_tool = 0;         /* what a drag on the net does: 0 select (the lasso), 1 measure, 2 rotate (NET.H's meas) */
int measuring = 0;        /* a measurement being dragged */
#define LIST_W DPX(190)          /* the layer list, left of the net */

/* the layer showing the active dataset: what the toolbar's toggles and the panel speak of */
layer *cur(void) { int i = doc_layer_of(active); return i >= 0 ? &layers[i] : 0; }
int circles_on(const layer *L) { return L->circles > 0 || (L->circles < 0 && nplanes && nplanes <= 60); }
void app_sync(int to_layer)
{
    layer *L = cur();
    if (!L) return;
    if (to_layer) {
        L->points = show_data; L->circles = show_gc == 2 || show_gc < 0 ? -1 : show_gc;
        L->contour = contour; L->stats = show_stats; L->faults = show_faults;
    } else {
        show_data = L->points; show_gc = L->circles < 0 ? (nplanes && nplanes <= 60 ? 2 : -1) : L->circles;
        contour = L->contour; show_stats = L->stats; show_faults = L->faults;
    }
}

const char *base_name(void)
{
    const char *b = strrchr(fname, '\\'), *c = strrchr(fname, '/');
    if (c > b) b = c;
    return fname[0] ? (b ? b + 1 : fname) : active >= 0 && ds_name[active][0] ? ds_name[active] : "(untitled)";   /* (a made layer: its name) */
}

/* the panel's key and statistics: the active layer's */
void prepare(void) { if (cur()) { contour = cur()->contour; show_stats = cur()->stats; } }
/* the net drawn smooth (smooth.c)? -1 by itself: where Windows is of the XP years or later; 0 / 1 as View says. Only on a
   screen of more than 256 colours, whatever is chosen */
static int smooth_lines = -1;
int smooth_on(HDC dc)
{
    if (GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES) <= 8) return 0;
    return smooth_lines < 0 ? app_quality() != DEFAULT_QUALITY : smooth_lines;
}
/* the net and its panel in a rectangle, at u device units a "pixel" */
void picture(HDC dc, const RECT *rc, int u, int clipping, canvas *out)
{
    gdi g;
    canvas c;
    gdi_open(&g, dc, u, clipping);
    c.ctx = &g;
    {   RECT all = *rc; FillRect(dc, &all, g.brush[C_BG]); }
    prepare();
    c.u = u; c.mini = 0; c.tall = 0; c.lh = g.th + 4 * u; c.cw = 8 * u;
    c.line = g_line; c.dline = g_dline; c.circle = g_circle; c.fill = g_fill; c.rect = g_rect; c.text = g_text; c.clip = g_clip; c.twidth = g_twidth; c.lineq = 0;
    c.poly = g_poly;
    net_figure(&c, rc->left, rc->top, rc->right - rc->left, rc->bottom - rc->top, base_name(), "File > Open (F2)");
    if (out) *out = c;
    gdi_close(&g);
}

/* ---------------------------------------------------------------- the net's window */
static void net_title(void)
{
    char t[120];
    if (!netwin) return;
    sprintf(t, "Net - %s", base_name());
    SetWindowText(netwin, t);
    if (!ssd_path[0]) { sprintf(t, "%s - %s", PRODUCT, base_name()); ui_text(t); SetWindowText(frame, t); }   /* (a document: frame_title names it) */
}
int net_dirty = 1;                /* the net's picture (kept in a bitmap) needs drawing again */
void refresh(void)
{
    list_fill();
    table_refresh();
    net_dirty = 1;
    if (netwin) InvalidateRect(netwin, NULL, FALSE);
    if (bar) InvalidateRect(bar, NULL, FALSE);
    net_title();
    chart_sync();                                        /* (the charts' tabs follow the results) */
    lprops_sync();                                       /* (a layer gone: its properties window with it) */
}
void set_status(const char *s) { strncpy(status_text, s, sizeof status_text - 1); ui_text(status_text); if (sbar) InvalidateRect(sbar, NULL, FALSE); }
/* app.h: what the table (table.c) needs from here */
void app_refresh(void) { refresh(); }
void app_tree_refresh(void) { list_fill(); }
void app_status(const char *s) { set_status(s); }
int measure = 0;
long t_net = 0;
static FILE *slog;
void star_log(const char *what, int method, int edge)
{
    if (!slog) return;
    if (method) fprintf(slog, "%s %d%c %lu\n", what, method, edge, (unsigned long)GetTickCount());
    else fprintf(slog, "%s%c %lu\n", what, edge, (unsigned long)GetTickCount());
    fflush(slog);
}
static void count_log(const char *what, int method, int edge) { star_log(what, method, edge); }
void star_log_open(void)
{
    char p[260];
    if (!GetEnvironmentVariable("STARLOG", p, sizeof p) || !p[0] || !(slog = file_open(p, "a"))) return;
    fprintf(slog, "start %lu\n", (unsigned long)GetTickCount());
    data_log = count_log;
}
/* A long count -- kernel density on a 386, or tens of thousands of planes anywhere -- keeps the window alive: past
   0.4 s the status line shows how far it is and that Esc stops it, and between rows the messages go on being taken.
   Windows 3.1's way (a printing job's abort procedure), so the same on Win32s and on Windows 11. While it counts,
   nothing else is done: the keys and the mouse are set aside but for Esc, and every window but the status line waits
   to repaint until it's over -- the count runs inside the net's drawing, with a dataset swapped in that another
   panel mustn't see half-way. Stopped, its layer's contours are turned off (doc.c), and the status line says so. */
int star_counting = 0;
static DWORD cnt_t0;
static int cnt_shown;
static char cnt_kept[sizeof status_text];
static void count_progress(int done, int of)
{
    MSG m;
    char s[96];
    if (done == 0 && of == 1) { cnt_t0 = GetTickCount(); cnt_shown = 0; star_counting = 1; return; }
    if (done < 0) {                                      /* its end */
        star_counting = 0;
        if (cnt_shown) {
            app_taskbar_end(frame, data_cancel != 0);
            set_status(cnt_kept);
            RedrawWindow(frame, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        }
        if (data_cancel) PostMessage(frame, WM_APP_COUNTED, 0, 0);
        cnt_shown = 0;
        return;
    }
    if (!cnt_shown) {
        if (GetTickCount() - cnt_t0 < 400) return;
        cnt_shown = 1;
        strcpy(cnt_kept, status_text);
    }
    sprintf(s, "Counting the contours ... %d%%   (Esc stops it)", (int)(100L * done / (of > 0 ? of : 1)));
    set_status(s);
    app_taskbar_progress(frame, done, of);
    SetCursor(LoadCursor(NULL, IDC_WAIT));
    while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) {
        if (m.message == WM_QUIT) { PostQuitMessage((int)m.wParam); break; }
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { data_cancel = 1; continue; }
        if (m.message == WM_PAINT) { if (m.hwnd == sbar) DispatchMessage(&m); else ValidateRect(m.hwnd, NULL); continue; }
        if ((m.message >= WM_KEYFIRST && m.message <= WM_KEYLAST) || (m.message >= 0x0200 && m.message <= 0x020E)
            || (m.message >= WM_NCMOUSEMOVE && m.message <= WM_NCMBUTTONDBLCLK) || m.message == WM_TIMER) continue;
        DispatchMessage(&m);
    }
}
/* Every processor counting, on Windows NT with more than one (DATA.C's data_parallel, STATS.C's stat_parallel): a
   thread for each, taking the next item as it finishes one; the window's own thread waits, telling the progress (and
   taking the messages: count_progress), Esc stopping them all between items. Each item is the same integer work
   whichever thread does it, so the counts are the same as on one. Win32s has no threads, Windows 95 one processor:
   both count as they always have -- the calls are found at run time, so they never see them. */
typedef HANDLE (WINAPI *ct_fn)(LPSECURITY_ATTRIBUTES, DWORD, LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD);
typedef DWORD (WINAPI *wm_fn)(DWORD, const HANDLE *, BOOL, DWORD);
typedef LONG (WINAPI *ii_fn)(LONG *);
static ct_fn p_create; static wm_fn p_waitall; static ii_fn p_incr;
static struct { long items; void (*work)(void *, long, int); void *ctx; LONG next, done; } PJ;
static DWORD WINAPI par_worker(LPVOID slot)
{
    long it;
    while (!data_cancel && (it = (long)p_incr(&PJ.next) - 1) < PJ.items) {
        PJ.work(PJ.ctx, it, (int)(long)slot);
        p_incr(&PJ.done);
    }
    return 0;
}
static int par_go(long items, void (*work)(void *, long, int), void *ctx, void (*progress)(void *, int, int), void *pctx, int base, int of)
{
    HANDLE h[64];
    DWORD id;
    int k, nt = 0;
    PJ.items = items; PJ.work = work; PJ.ctx = ctx; PJ.next = 0; PJ.done = 0;
    for (k = 0; k < data_threads && k < 64; k++) if ((h[nt] = p_create(NULL, 0, par_worker, (LPVOID)(long)k, 0, &id)) != 0) nt++;
    if (!nt) return 0;                                   /* (none started: the caller counts on its own) */
    while (p_waitall((DWORD)nt, h, TRUE, 40) == WAIT_TIMEOUT) if (progress) progress(pctx, base + (int)PJ.done, of);
    for (k = 0; k < nt; k++) CloseHandle(h[k]);
    if (progress) progress(pctx, base + (int)PJ.done, of);
    return 1;
}
static int par_count(long items, void (*work)(void *, long, int), void *ctx, void (*progress)(void *, int, int), void *pctx, int base, int of)
{
    if (!par_go(items, work, ctx, progress, pctx, base, of)) {   /* (no threads after all: one after another) */
        long it;
        for (it = 0; it < items && !data_cancel; it++) { work(ctx, it, 0); if (progress) progress(pctx, base + (int)it + 1, of); }
    }
    return !data_cancel;
}
static int par_stat(long items, void (*work)(void *, long, int), void *ctx) { return par_go(items, work, ctx, 0, 0, 0, 0); }
void star_count_progress(void)
{
    SYSTEM_INFO si;
    HMODULE k32 = GetModuleHandle("KERNEL32.DLL");
    data_progress = count_progress;
    if ((GetVersion() & 0x80000000UL) || !k32) return;   /* (Win32s, Windows 95: one at a time, as ever) */
    GetSystemInfo(&si);
    p_create = (ct_fn)GetProcAddress(k32, "CreateThread");
    p_waitall = (wm_fn)GetProcAddress(k32, "WaitForMultipleObjects");
    p_incr = (ii_fn)GetProcAddress(k32, "InterlockedIncrement");
    if (si.dwNumberOfProcessors < 2 || !p_create || !p_waitall || !p_incr) return;
    data_threads = si.dwNumberOfProcessors > 64 ? 64 : (int)si.dwNumberOfProcessors;
    if (getenv("STARTHREADS")) { int t = atoi(getenv("STARTHREADS")); if (t >= 1 && t < data_threads) data_threads = t; }
    if (data_threads < 2) return;
    data_parallel = par_count;
    stat_parallel = par_stat;
}
void app_timing(void)
{
    char t[80];
    (void)t;
    if (sbar) InvalidateRect(sbar, NULL, FALSE);
}
const char *app_dataset_name(void) { return base_name(); }
const COLORREF *app_palette(HDC dc) { return pal_of(dc); }

/* the panels made (children of the workspace, for good) and known to it by their tabs */
static void make_panels(void)
{
    if (!treewin) { treewin = CreateWindow("StarStereoTree", NULL, WS_CHILD | WS_CLIPSIBLINGS | WS_BORDER, 0, 0, 0, 0, workwin, NULL, hinst, NULL); work_panel(TAB_TREE, treewin, "Layers", 0); }
    if (!netwin) { netwin = CreateWindow("StarStereoNet", "Net", WS_CHILD | WS_CLIPSIBLINGS | WS_BORDER, 0, 0, 0, 0, workwin, NULL, hinst, NULL); work_panel(TAB_NET, netwin, "Net", 0); }
    table_make();
}   /* (the console and the properties: made the first time they are shown -- con_make, props_make) */
void open_net(void)
{
    make_panels();
    work_show(TAB_NET);
    net_title();
}


/* ---------------------------------------------------------------- the commands */
/* ---------------------------------------------------------------- choosing rows (core/select.c) */
void sel_status(void)
{
    char t[80];
    sprintf(t, "%ld of %ld selected", sel_count(), nrows);
    set_status(t);
}
static char last_expr[200] = "dip > 60";
static BOOL CALLBACK ExprDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char t[200], err[120];
    long k;
    int mode;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        SetDlgItemText(d, IDC_EXPR, last_expr);
        CheckRadioButton(d, IDC_MSET, IDC_MSUB, IDC_MSET);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            GetDlgItemText(d, IDC_EXPR, t, sizeof t);
            mode = IsDlgButtonChecked(d, IDC_MADD) == BST_CHECKED ? SEL_ADD : IsDlgButtonChecked(d, IDC_MSUB) == BST_CHECKED ? SEL_SUB : SEL_SET;
            if (!sel_expr(t, mode, &k, err)) { app_msgbox(d, err, "Select by Expression", MB_OK | MB_ICONEXCLAMATION); SetFocus(GetDlgItem(d, IDC_EXPR)); return TRUE; }
            strcpy(last_expr, t);
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
/* one column (the label, or one of the dataset's own) set to one value in every selected row: one undo step */
static BOOL CALLBACK SetColDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char v[200], what[60];
    int c, ok = 1;
    long i;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        SendDlgItemMessage(d, IDC_SCOL, CB_ADDSTRING, 0, (LPARAM)"Label");
        for (c = 0; c < ncols; c++) SendDlgItemMessage(d, IDC_SCOL, CB_ADDSTRING, 0, (LPARAM)cols[c].name);
        SendDlgItemMessage(d, IDC_SCOL, CB_SETCURSEL, ncols ? 1 : 0, 0);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            c = (int)SendDlgItemMessage(d, IDC_SCOL, CB_GETCURSEL, 0, 0) - 1;
            GetDlgItemText(d, IDC_SVAL, v, sizeof v);
            sprintf(what, "set %.24s for %ld rows", c < 0 ? "label" : cols[c].name, sel_count());
            ed_begin(what);
            for (i = 0; i < nrows && ok; i++) if (rows[i].flags & ROW_SEL) { if (c < 0) ed_label(i, v); else ok = ed_cell(i, c, v); }
            ed_end();
            if (!ok) {                                   /* a value the column won't take: nothing set */
                ed_undo(0);
                app_msgbox(d, cols[c].type == CT_DATE ? "That isn't a date (2007-03-14, 14/03/2007)." : "That isn't a number.", "Set a Column", MB_OK | MB_ICONEXCLAMATION);
                SetFocus(GetDlgItem(d, IDC_SVAL));
                return TRUE;
            }
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
static void select_command(int id)
{
    char name[40];
    long k;
    switch (id) {
    case IDM_SELALL: sel_all(); break;
    case IDM_SELNONE: sel_none(); break;
    case IDM_SELINV: sel_invert(); break;
    case IDM_CONE5: case IDM_CONE10: case IDM_CONE15: case IDM_CONE20: case IDM_CONE30: {
        static const int deg[5] = { 5, 10, 15, 20, 30 };
        if (click_ok) sel_cone(&click_dir, (s32)deg[id - IDM_CONE5] << 16, GetKeyState(VK_SHIFT) < 0 ? SEL_ADD : SEL_SET);
        break;
    }
    case IDM_BAND10: case IDM_BAND20:
        if (click_ok) sel_band(&click_dir, (id == IDM_BAND10 ? 10L : 20L) << 16, GetKeyState(VK_SHIFT) < 0 ? SEL_ADD : SEL_SET);
        break;
    case IDM_SELEXPR: if (app_dialog(IDD_SELEXPR, (DLGPROC)ExprDlg) != 1) return; break;
    case IDM_SELSET: if (!sel_count() || app_dialog(IDD_SETCOL, (DLGPROC)SetColDlg) != 1) return; break;
    case IDM_SELDEL:
        if ((k = sel_delete()) > 0) { sprintf(name, "%ld rows deleted (Edit > Undo brings them back)", k); set_status(name); return; }
        break;
    case IDM_SELLAYER:
        sprintf(name, "%.20s (selected)", ds_name[active]);
        k = sel_to_layer(name);
        if (k < 0) set_status("a document holds " MAXDS_SAY " datasets at most");
        else { sprintf(name, "%ld rows in a new layer", k); set_status(name); }
        return;
    }
    sel_status();
}

/* a menu item's action, said as the command that does the same -- read from what it left (so a toggle says where it went) */
static void echo_menu(int id)
{
    static const char *const CN[7] = { "off", "kamb", "1%", "dihedra", "modified", "kernel", "kalsbeek" };
    const layer *L = cur();
    char t[80];
    t[0] = 0;
    switch (id) {
    case IDM_POINTS: if (L) sprintf(t, "poles %s", L->points ? "on" : "off"); break;
    case IDM_CIRCLES: if (L) sprintf(t, "circles %s", L->circles < 0 ? "auto" : L->circles ? "on" : "off"); break;
    case IDM_STATS: if (L) sprintf(t, "stats %s", L->stats ? "on" : "off"); break;
    case IDM_SCHMIDT: case IDM_WULFF: case IDM_PROJ: sprintf(t, "net %s", proj == ST_EQUAL_AREA ? "schmidt" : "wulff"); break;
    case IDM_COFF: case IDM_KAMB: case IDM_PCT: case IDM_DIHEDRA: case IDM_CNEXT: case IDM_MKAMB: case IDM_KERNEL: case IDM_KALSBEEK:
        if (L) sprintf(t, "contour %s", CN[L->contour >= 0 && L->contour < 6 ? L->contour : 0]); break;
    case IDM_CFILL: sprintf(t, "contour filled %s", cnt_fill ? "on" : "off"); break;
    case IDM_CSPHERE: if (cnt_lattice) sprintf(t, "contour grid lattice %d", cnt_lattice); else strcpy(t, "contour grid square"); break;
    case IDM_SLIP: if (L) sprintf(t, "slip %s", L->faults & 1 ? "on" : "off"); break;
    case IDM_PTAXES: if (L) sprintf(t, "pt %s", L->faults & 2 ? "on" : "off"); break;
    case IDM_MOHR: sprintf(t, "mohr %s", show_mohr ? "on" : "off"); break;
    case IDM_OFPLANES: case IDM_OFLINES: sprintf(t, "of %s", akind ? "lines" : "planes"); break;
    case IDM_SELALL: strcpy(t, "select all"); break;
    case IDM_SELNONE: strcpy(t, "select none"); break;
    case IDM_SELINV: strcpy(t, "select invert"); break;
    case IDM_UNDO: strcpy(t, "undo"); break;
    case IDM_REDO: strcpy(t, "redo"); break;
    case IDM_CLEAROV: strcpy(t, "clear"); break;
    case IDM_CONE: strcpy(t, "cone"); break;
    case IDM_KENT: strcpy(t, "kent"); break;
    case IDM_BINGHAM: strcpy(t, "bingham"); break;
    case IDM_FOLD: strcpy(t, "fold"); break;
    case IDM_FAULTS: strcpy(t, "faults"); break;
    case IDM_STRESS: strcpy(t, "stress"); break;
    case IDM_STRESSOPT: strcpy(t, "stress optimise"); break;
    case IDM_PHASES: strcpy(t, "phases"); break;
    case IDM_REPORT: strcpy(t, "report"); break;
    case IDM_TABLE: strcpy(t, "table"); break;
    case IDM_NEW: strcpy(t, "new"); break;
    }
    if (t[0]) con_echo(t);
}
static void command_(int id);
static void command(int id) { command_(id); echo_menu(id); }
static void command_(int id)
{
    if (scripts_command(id)) return;                     /* (the Scripts menu's scripts, the last five, its folder) */
    switch (id) {
    case IDM_OPEN: do_open(); break;
    case IDM_NEW: if (keep_changes()) { doc_clear(); ssd_path[0] = 0; frame_title(); set_status("a new document: F2 opens a file, F8 adds one"); } break;
    case IDM_SAVEDOC: save_doc(0); break;
    case IDM_SAVEDOCAS: save_doc(1); break;
    case IDM_SAVECSV: save_csv(); break;
    case IDM_RECENT0: case IDM_RECENT0 + 1: case IDM_RECENT0 + 2: case IDM_RECENT0 + 3: {
        char p[260];
        ini_recent(id - IDM_RECENT0, p, sizeof p);
        if (p[0] && keep_changes()) load(p, 1);
        return;
    }
    case IDM_SAVEBMP: fig_current(); do_savebmp(); break;
    case IDM_EXPORT: fig_current(); do_export(); break;
    case IDM_SAVEREP: do_saverep(); break;
    case IDM_RUNSCRIPT: do_runscript(); break;
    case IDM_REPTPL: do_reptpl(); break;
    case IDM_PRINT: fig_current(); do_print(); break;
    case IDM_EXIT: PostMessage(frame, WM_CLOSE, 0, 0); break;
    case IDM_COPY: {                                     /* what has the keyboard: a text's selection, the table, else the net */
        HWND fw = GetFocus();
        char cls[16];
        if (fw && GetClassName(fw, cls, sizeof cls) && !lstrcmpi(cls, "Edit")) { SendMessage(fw, WM_COPY, 0, 0); copy_rtf_too(fw); break; }
        if (fw && fw == tablewin) { table_copy(0); break; }
        fig_current(); do_copy(); break;
    }
    case IDM_PASTE: {                                    /* into a text box; into the table's cells; else a new layer */
        HWND fw = GetFocus();
        char cls[16];
        if (fw && GetClassName(fw, cls, sizeof cls) && !lstrcmpi(cls, "Edit")) { SendMessage(fw, WM_PASTE, 0, 0); break; }
        if (fw && fw == tablewin) { table_paste(); break; }
        paste_layer(); break;
    }
    case IDM_PASTELAYER: paste_layer(); break;
    case IDM_POINTS: if (cur()) cur()->points = !cur()->points; break;
    case IDM_CIRCLES: if (cur()) cur()->circles = circles_on(cur()) ? 0 : 1; break;
    case IDM_STATS: if (cur()) cur()->stats = !cur()->stats; break;
    case IDM_SCHMIDT: proj = ST_EQUAL_AREA; cdirty = 1; break;
    case IDM_WULFF: proj = ST_EQUAL_ANGLE; cdirty = 1; break;
    case IDM_PROJ: proj = proj == ST_EQUAL_AREA ? ST_EQUAL_ANGLE : ST_EQUAL_AREA; cdirty = 1; break;
    case IDM_COFF: if (cur()) cur()->contour = 0; break;
    case IDM_KAMB: if (cur()) cur()->contour = cur()->contour == 1 ? 0 : 1; break;
    case IDM_PCT: if (cur()) cur()->contour = cur()->contour == 2 ? 0 : 2; break;
    case IDM_DIHEDRA: if (cur()) cur()->contour = cur()->contour == 3 ? 0 : 3; break;
    case IDM_MKAMB: if (cur()) cur()->contour = cur()->contour == 4 ? 0 : 4; break;
    case IDM_KERNEL: if (cur()) cur()->contour = cur()->contour == 5 ? 0 : 5; break;
    case IDM_KALSBEEK: if (cur()) cur()->contour = cur()->contour == 6 ? 0 : 6; break;
    case IDM_CFILL: cnt_fill = !cnt_fill; changed = 1; break;
    case IDM_CSPHERE: cnt_lattice = cnt_lattice ? 0 : LAT_DEFAULT; cdirty = 1; doc_counts_stale(); changed = 1; break;   /* (the lattice, or the square grid: LATTICE.H) */
    case IDM_CLEVELS: tool_open(T_LEVELS); break;
    case IDM_SLIP: if (cur()) cur()->faults ^= 1; break;
    case IDM_PTAXES: if (cur()) cur()->faults ^= 2; break;
    case IDM_CNEXT: if (cur()) cur()->contour = cur()->contour == 0 ? 1 : cur()->contour == 1 ? 2 : 0; break;   /* (off, Kamb, 1%, off -- as STAR30's F6; any other method: off) */
    case IDM_ADD: pick_file(0); break;
    case IDM_LPROPS: layer_props(); break;
    case IDM_LPROPWIN: lprops_open(doc_layer_of(active)); break;   /* (a layer's right click: a window bound to it) */
    case IDM_LIVE:                                       /* on (the pipe made, its name said) or off (closed) */
        if (live_on()) { live_stop(); set_status("other programs can no longer drive this window"); con_print("(other programs can no longer drive this window)"); }
        else { char t[200]; live_start(t); set_status(t); con_print(t); }
        break;
    case IDM_INSTALL: install_run(frame); break;          /* (Setup, its own process: this window goes on) */
    case IDM_ASSOC: assoc_set(assoc_state() != 1, msg); set_status(msg); break;   /* (registered: undone; else made this copy's) */   /* (a layer's right click: a window bound to it) */
    case IDM_LVIS: if (cur()) cur()->visible = !cur()->visible; break;
    case IDM_LUP: case IDM_LDOWN:                        /* the selected group or layer, past its neighbour in the tree */
        if (cur_group >= 0) doc_step(1, cur_group, id == IDM_LUP); else doc_step(0, doc_layer_of(active), id == IDM_LUP);
        break;
    case IDM_LGROUP: {
        char t[32];
        int li = doc_layer_of(active);
        sprintf(t, "Group %d", ngroups + 1);
        if (li < 0 || doc_group_new(li, t) < 0) app_status(ngroups >= MAXGRP ? "16 groups at most" : "no layer to group");
        break;
    }
    case IDM_LOUT: { int li = doc_layer_of(active); if (li >= 0 && layers[li].group >= 0) doc_group_join(li, groups[layers[li].group].parent); break; }
    case IDM_GRENAME: if (cur_group >= 0) app_dialog(IDD_GNAME, (DLGPROC)GroupDlg); break;
    case IDM_GUNGROUP: if (cur_group >= 0) { doc_ungroup(cur_group); cur_group = -1; } break;
    case IDM_GSHOW: case IDM_GHIDE: if (cur_group >= 0) doc_group_show(cur_group, id == IDM_GSHOW); break;
    case IDM_LREMOVE: doc_remove(doc_layer_of(active)); break;
    case IDM_OFPLANES: akind = 0; data_refresh(); break;
    case IDM_OFLINES: akind = 1; data_refresh(); break;
    case IDM_REPORT: do_report(); break;
    case IDM_CORE: do_core(); break;
    case IDM_GEOM: tools_geometry(); break;
    case IDM_FOLD: tools_fold(); break;
    case IDM_BLIND: tools_blind(); break;
    case IDM_ROTATE: tools_rotate(); break;
    case IDM_CLEAROV: tools_clear(); break;
    case IDM_WEIGHTS: tools_weights(); break;
    case IDM_CONE: tools_cone(); break;
    case IDM_KENT: tools_kent(); break;
    case IDM_BINGHAM: tools_bingham(); break;
    case IDM_FAULTS: tools_faults(); break;
    case IDM_STRESS: tools_stress(0); break;
    case IDM_STRESSOPT: tools_stress(1); break;
    case IDM_PHASES: tools_phases(); break;
    case IDM_KIN: props_new(RK_KIN); break;              /* (the analyses with settings: a form in the Properties panel) */
    case IDM_ROSE: props_new(RK_ROSE); break;
    case IDM_UNC: props_new(RK_UNC); break;
    case IDM_HIST: props_new(RK_HIST); break;
    case IDM_TEND: tools_tendency(); break;
    case IDM_MOHR: show_mohr = !show_mohr; if (show_mohr && !fault_have) app_status("No stress held: Analysis > Stress inversion first"); break;
    case IDM_SETS: tools_sets(); break;
    case IDM_SPLIT: tools_split(); break;
    case IDM_COMPARE: tools_compare(); break;
    case IDM_SPACING: tools_spacing(); break;
    case IDM_TOOLBAR: show_bar = !show_bar; ShowWindow(bar, show_bar ? SW_SHOW : SW_HIDE); SendMessage(frame, WM_SIZE, 0, 0); break;
    case IDM_STATUSBAR: show_status = !show_status; ShowWindow(sbar, show_status ? SW_SHOW : SW_HIDE); SendMessage(frame, WM_SIZE, 0, 0); break;
    case IDM_NET: open_net(); break;
    case IDM_TABLE: table_open(); break;
    case IDM_SMOOTH: { HDC sc = GetDC(NULL); smooth_lines = !smooth_on(sc); ReleaseDC(NULL, sc); break; }
    case IDM_SELALL: case IDM_SELNONE: case IDM_SELINV: case IDM_SELEXPR: case IDM_SELLAYER: case IDM_SELSET: case IDM_SELDEL:
    case IDM_CONE5: case IDM_CONE10: case IDM_CONE15: case IDM_CONE20: case IDM_CONE30: case IDM_BAND10: case IDM_BAND20:
        select_command(id); break;
    case IDM_NSELECT: case IDM_NMEASURE: case IDM_NROTATE: case IDM_MCLEAR: case IDM_MPLANE: case IDM_MPOLE: case IDM_MENDS:
    case IDM_MAXIS: case IDM_MKEEP: case IDM_NRESET: case IDM_MSNAP: case IDM_NLOOK:
        meas_command(id); break;
    case IDM_UNDO: case IDM_REDO: {
        char what[60], t[80];
        if ((id == IDM_UNDO ? ed_undo(what) : ed_redo(what))) { sprintf(t, "%s: %s", id == IDM_UNDO ? "undone" : "redone", what); set_status(t); }
        else set_status(id == IDM_UNDO ? "nothing to undo" : "nothing to redo");
        break;
    }
    case IDM_CASCADE: work_reset(); break;               /* Window > Reset the layout */
    case IDM_RACCOUNT: case IDM_RSHOW: case IDM_RNOTES: case IDM_RREMOVE: case IDM_RREPORT: result_command(id); break;
    case IDM_LAYERS: make_panels(); work_show(TAB_TREE); break;
    case IDM_CONSOLE: con_open(); break;
    case IDM_PROPS: props_open(); break;
    case IDM_FLOATTOG: work_float_toggle(); break;
    case IDM_KEYS:
        app_msgbox(frame,
            "F1\tthese keys\r\nF2\topen a file\r\nF3\tSchmidt / Wulff\r\nF4\tpoints\r\nF5\tgreat circles\r\n"
            "F6\tcontours: off, Kamb, 1%\r\nF7\tstatistics\r\nCtrl+P\tprint the net\r\nCtrl+C\tcopy the net\r\n"
            "Ctrl+M\tmeasure on the net (again: select)\r\nCtrl+Shift+M\tsnap the measurement to the data, or not\r\nCtrl+R\tturn the view on the net\r\nHome\tnorth up again\r\nEsc\tthe measurement cleared\r\n"
            "Shift+F5\tcascade the windows\r\nShift+F4\ttile them\r\n\r\nOver the net, the status bar reads the attitude under the mouse.",
            "Keys - " PRODUCT, MB_OK);
        break;
    case IDM_ABOUT:
        app_msgbox(frame,
            EDITION "\r\n\r\nStereographic projection for structural geology.\r\n"
            "One 32-bit program for Windows 3.1 (with Win32s) and every Windows after it.\r\n"
            "Its sibling for DOS, StarStereo 3.0 (STAR30.EXE), is on the same disk.\r\n\r\n"
            "Every number here is an integer: no maths coprocessor needed.\r\n\r\n"
            "(c) 1989-1993 Geoscientific Chaos Union.\r\n\r\n"
            "A design fiction, written in 2026: wuffle's imagined ancestor (gentropic.org/wuffle). MIT licence.",
            "About " PRODUCT, MB_OK | MB_ICONINFORMATION);
        break;
    default: return;
    }
    refresh();
}
static void check(UINT id, int on) { CheckMenuItem(menu, id, MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED)); }
static void menu_state(void)
{
    if (install_is_installed()) DeleteMenu(menu, IDM_INSTALL, MF_BYCOMMAND);   /* (the installed copy: nothing to install) */
    {   int st = assoc_state();                          /* (.SSD files by a double click: this copy's, another's, or none) */
        ModifyMenu(menu, IDM_ASSOC, MF_BYCOMMAND | MF_STRING | (st == 1 ? MF_CHECKED : 0) | (assoc_supported() ? 0 : MF_GRAYED), IDM_ASSOC,
                   !assoc_supported() ? "Open .SSD &files with StarStereo (Windows 2000 on)" :
                   st == 2 ? "Open .SSD &files with this copy (another has them)" : "Open .SSD &files with StarStereo"); }
    ModifyMenu(menu, IDM_LIVE, MF_BYCOMMAND | MF_STRING | (live_on() ? MF_CHECKED : 0) | (live_supported() ? 0 : MF_GRAYED), IDM_LIVE,
               live_supported() ? "Let other pro&grams drive this window" : "Let other pro&grams drive this window (Windows NT on)");
    check(IDM_POINTS, cur() && cur()->points); check(IDM_CIRCLES, cur() && circles_on(cur())); check(IDM_STATS, cur() && cur()->stats);
    check(IDM_LVIS, cur() && cur()->visible);
    check(IDM_TOOLBAR, show_bar); check(IDM_STATUSBAR, show_status);
    check(IDM_NSELECT, net_tool == 0); check(IDM_NMEASURE, net_tool == 1); check(IDM_NROTATE, net_tool == 2);
    EnableMenuItem(menu, IDM_MCLEAR, MF_BYCOMMAND | (meas.on ? MF_ENABLED : MF_GRAYED));
    check(IDM_MSNAP, snap_on);
    EnableMenuItem(menu, IDM_NRESET, MF_BYCOMMAND | (st_turned ? MF_ENABLED : MF_GRAYED));
    {   HDC sc = GetDC(NULL); check(IDM_SMOOTH, smooth_on(sc)); ReleaseDC(NULL, sc); }
    check(IDM_SCHMIDT, proj == ST_EQUAL_AREA); check(IDM_WULFF, proj == ST_EQUAL_ANGLE);
    check(IDM_COFF, !cur() || cur()->contour == 0); check(IDM_KAMB, cur() && cur()->contour == 1); check(IDM_PCT, cur() && cur()->contour == 2);
    check(IDM_MOHR, show_mohr);
    check(IDM_ROSE, !show_mohr && res_chart() >= 0 && results[res_chart()].kind == RK_ROSE);
    check(IDM_HIST, !show_mohr && res_chart() >= 0 && results[res_chart()].kind == RK_HIST);
    check(IDM_DIHEDRA, cur() && cur()->contour == 3); check(IDM_MKAMB, cur() && cur()->contour == 4); check(IDM_KERNEL, cur() && cur()->contour == 5); check(IDM_KALSBEEK, cur() && cur()->contour == 6);
    check(IDM_CFILL, cnt_fill); check(IDM_CSPHERE, cnt_lattice != 0); check(IDM_SLIP, cur() && (cur()->faults & 1)); check(IDM_PTAXES, cur() && (cur()->faults & 2));
    check(IDM_OFPLANES, akind == 0); check(IDM_OFLINES, akind == 1);
    {   /* Undo and Redo say what they would do */
        char t[80];
        sprintf(t, ed_undo_name()[0] ? "&Undo %s\tCtrl+Z" : "&Undo\tCtrl+Z", ed_undo_name());
        ModifyMenu(menu, IDM_UNDO, MF_BYCOMMAND | MF_STRING | (ed_undo_name()[0] ? 0 : MF_GRAYED), IDM_UNDO, t);
        sprintf(t, ed_redo_name()[0] ? "&Redo %s\tCtrl+Y" : "&Redo\tCtrl+Y", ed_redo_name());
        ModifyMenu(menu, IDM_REDO, MF_BYCOMMAND | MF_STRING | (ed_redo_name()[0] ? 0 : MF_GRAYED), IDM_REDO, t);
    }
    EnableMenuItem(menu, IDM_OFPLANES, MF_BYCOMMAND | (nplanes > 1 ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(menu, IDM_OFLINES, MF_BYCOMMAND | (nlines > 1 ? MF_ENABLED : MF_GRAYED));
}

/* ---------------------------------------------------------------- the frame */
/* files dropped on the window (from the File Manager, Explorer): a document (.SSD) opens in its place -- the first one,
   unsaved changes asked about as Open asks -- and data comes in as layers, onto it. One window, one document: a file
   double-clicked opens a window of its own; a file dropped goes into this one */
static void drop_files(HDROP h)
{
    char p[260], t[300];
    UINT n = DragQueryFile(h, 0xFFFFFFFFU, NULL, 0), k;
    int docs = 0, added = 0, skipped = 0;
    for (k = 0; k < n; k++) {                            /* the document first, whatever order they came in */
        if (!wide_dropped(h, k, p, sizeof p) || !is_ssd(p)) continue;
        if (docs++) { skipped++; continue; }
        if (!keep_changes()) { DragFinish(h); return; }
        sprintf(t, "open \"%.280s\"", p); con_echo(t);
        load(p, 1);
    }
    for (k = 0; k < n; k++) {
        if (!wide_dropped(h, k, p, sizeof p) || is_ssd(p)) continue;
        load(p, 0);
        added++;
    }
    DragFinish(h);
    SetForegroundWindow(frame);
    if (skipped) { sprintf(t, "one document at a time: %d other .SSD file%s not opened (each opens in its own window)", skipped, skipped == 1 ? "" : "s"); set_status(t); }
    else if (added > 1) { sprintf(t, "%d files added as layers", added); set_status(t); }
}

/* the window on a monitor of another scale (Windows 8.1 on; the manifest says per monitor): DPX's scale changed, each
   part's kept fonts made again, the panels scaled so they look the same size, and everything laid out and drawn
   again. Windows scales the title bar, the menus, the scroll bars and the dialogs itself (per monitor, v2) */
static void dpi_to(int nd)
{
    int old = dpi;
    if (nd < 96) nd = 96;
    if (nd == dpi) return;
    dpi = nd;
    con_rescale(); props_rescale(); table_rescale(); textab_rescale(); layers_rescale(); work_rescale(old);
    net_dirty = 1;
}
static LRESULT CALLBACK FrameProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_APP_REFRESH) { refresh(); return 0; }
    if (m == WM_APP_COUNTED) {                           /* a count stopped: its layer's contours are off (doc.c) */
        app_sync(0); props_show_layer(); refresh();
        set_status("Counting stopped: that layer's contours are off (its method on the Plot menu turns them on again)");
        return 0;
    }
    switch (m) {
    case WM_SETTINGCHANGE:                               /* (WM_WININICHANGE: "ImmersiveColorSet" when the theme changes) */
        app_title_theme(w);
        /* fall through: high contrast may have been turned on or off */
    case WM_SYSCOLORCHANGE:                              /* the system's colours changed (high contrast among them) */
        app_high_contrast_again();
        net_dirty = 1;
        RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
        break;
    case WM_CREATE: {
            work_create(w);                                  /* the workspace: the panels' home (WORK.C) */
            bar = CreateWindow("StarStereoBar", NULL, WS_CHILD | (show_bar ? WS_VISIBLE : 0), 0, 0, 0, 0, w, NULL, hinst, NULL);
            sbar = CreateWindow("StarStereoStatus", NULL, WS_CHILD | (show_status ? WS_VISIBLE : 0), 0, 0, 0, 0, w, NULL, hinst, NULL);
        return 0;
    }
    case WM_SIZE: {
        RECT rc;
        int top, bottom;
        GetClientRect(w, &rc);
        top = show_bar ? BAR_H : 0; bottom = rc.bottom - (show_status ? STATUS_H : 0);
        if (bar) MoveWindow(bar, 0, 0, rc.right, BAR_H, TRUE);
        if (sbar) MoveWindow(sbar, 0, rc.bottom - STATUS_H, rc.right, STATUS_H, TRUE);
        if (workwin) MoveWindow(workwin, 0, top, rc.right, bottom - top, TRUE);
        return 0;
    }
    case 0x02E0: {                                       /* WM_DPICHANGED: the size Windows suggests for the new scale */
        const RECT *r = (const RECT *)lp;
        dpi_to(HIWORD(wp));
        SetWindowPos(w, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        SendMessage(w, WM_SIZE, 0, 0); work_layout();
        RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
        return 0;
    }
    case WM_DROPFILES: drop_files((HDROP)wp); return 0;
    case WM_INITMENUPOPUP:
        menu_state();
        if (GetMenuState((HMENU)wp, IDM_SCRDIR, MF_BYCOMMAND) != (UINT)-1) scripts_menu((HMENU)wp);   /* (Scripts: looked through as it opens) */
        break;
    case WM_MENUSELECT: hover_text[0] = 0; break;
    case WM_COMMAND:
        if (LOWORD(wp) >= IDM_OPEN && LOWORD(wp) < IDM_FIRSTCHILD) { command(LOWORD(wp)); return 0; }
        break;
    case WM_CLOSE: {                                     /* unsaved changes asked about; what to remember, written down */
        WINDOWPLACEMENT wp_;
        if (!keep_changes()) return 0;
        wp_.length = sizeof wp_;
        if (GetWindowPlacement(w, &wp_)) {
            ini_set_int("Maximized", wp_.showCmd == SW_SHOWMAXIMIZED);
            ini_set_int("X", wp_.rcNormalPosition.left); ini_set_int("Y", wp_.rcNormalPosition.top);
            ini_set_int("Width", wp_.rcNormalPosition.right - wp_.rcNormalPosition.left);
            ini_set_int("Height", wp_.rcNormalPosition.bottom - wp_.rcNormalPosition.top);
        }
        ini_set_int("Projection", proj); ini_set_int("SmoothLines", smooth_lines);
        ini_set_int("Toolbar", show_bar); ini_set_int("StatusBar", show_status);
        ini_set_str("ReportTemplate", report_tpl);
        DestroyWindow(w);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProc(w, m, wp, lp);
}

static int reg(const char *name, WNDPROC proc, HBRUSH bg, HICON icon)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = proc; wc.hInstance = hinst; wc.hIcon = icon;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.hbrBackground = bg; wc.lpszClassName = name;
    return RegisterClass(&wc) != 0;
}

/* STAR_TRACE builds only (STAR93T.EXE, for finding where a Windows stops it): started with /T<n>, the program
   stops at stage n with a box saying it got there */
#ifdef STAR_TRACE
static int stop_at = 0;
#define STAGE(k, what) do { if (stop_at == (k)) { app_msgbox(NULL, "reached: " what, "StarStereo trace", MB_OK); ExitProcess(0); } } while (0)
#else
#define STAGE(k, what) do { } while (0)
#endif

/* STARLOG's start-up marks: each step's time from WinMain, in microseconds (QueryPerformanceCounter, looked up -- Win32s
   may lack it: GetTickCount then), kept here and written when the message loop starts, so the log costs nothing on the
   way */
typedef BOOL (WINAPI *qpc_fn)(LARGE_INTEGER *);
static qpc_fn p_qpc;
static DWORD mk_freq, mk_t0, mk_us[32];
static const char *mk_what[32];
static int mk_n;
static DWORD mk_now(void)
{
    LARGE_INTEGER t;
    if (p_qpc && mk_freq >= 1000000UL && p_qpc(&t)) return t.LowPart / (mk_freq / 1000000UL);
    return GetTickCount() * 1000UL;
}
void star_mark(const char *what)
{
    if (!mk_n) {
        LARGE_INTEGER f;
        typedef BOOL (WINAPI *qpf_fn)(LARGE_INTEGER *);
        HMODULE k = GetModuleHandle("KERNEL32.DLL");
        qpf_fn qpf = k ? (qpf_fn)GetProcAddress(k, "QueryPerformanceFrequency") : 0;
        p_qpc = k ? (qpc_fn)GetProcAddress(k, "QueryPerformanceCounter") : 0;
        if (qpf && qpf(&f) && !f.HighPart) mk_freq = f.LowPart;
        mk_t0 = mk_now();
    }
    if (mk_n < 32) { mk_us[mk_n] = mk_now() - mk_t0; mk_what[mk_n++] = what; }
}
static void star_marks_out(void)
{
    int i;
    if (!slog) return;
    fprintf(slog, "start at %lu us (QueryPerformanceCounter)\n", (unsigned long)mk_t0);
    for (i = 0; i < mk_n; i++) fprintf(slog, "start %-26s %6lu us\n", mk_what[i], (unsigned long)mk_us[i]);
    fflush(slog);
}
/* the frame held hidden while the start makes and places everything, then shown: its first paint the finished window.
   Anything that asks the user something before then (a file's columns to be chosen, its dialog) shows it first, so
   that the question has the program behind it (LOOK.C) */
static int show_held = 0, show_how = SW_SHOWNORMAL;
void app_show_frame(void)
{
    if (!show_held || !frame) return;
    show_held = 0;
    ShowWindow(frame, show_how);
    star_mark("ShowWindow");
    UpdateWindow(frame);
    if (netwin && IsWindowVisible(netwin)) SetFocus(netwin);
    star_mark("UpdateWindow");
}
int PASCAL WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    MSG mg;
    HACCEL acc;
    HICON icon;
    char file[260];
    int pipe_mode = 0;                                   /* (/PIPE: commands on stdin, no window) */
    (void)prev;
    hinst = inst;
    star_mark("WinMain");
#ifdef STAR_TRACE
    while (*cmd == ' ') cmd++;
    if ((cmd[0] == '/' || cmd[0] == '-') && (cmd[1] == 'T' || cmd[1] == 't')) { stop_at = cmd[2] - '0'; cmd += 3; }
#endif
    STAGE(7, "WinMain");
    fonts_init();                                        /* (the figure files' letters past Helvetica: Windows' fonts) */
    star_mark("fonts_init");
    cmd = (LPSTR)wide_cmdline(cmd);                      /* (NT: the Unicode command line, as UTF-8 -- each argument quoted) */
    {   /* /RTF IN [OUT]: Markdown (a saved report, notes) made into RTF, and done -- no window; a box only if it failed */
        char *c = cmd, in[260], o[260];
        while (*c == ' ') c++;
        if ((c[0] == '/' || c[0] == '-') && (c[1] == 'R' || c[1] == 'r') && (c[2] == 'T' || c[2] == 't') && (c[3] == 'F' || c[3] == 'f') && c[4] == ' ') {
            char *dst[2];
            int k;
            dst[0] = in; dst[1] = o; in[0] = o[0] = 0;
            c += 4;
            for (k = 0; k < 2; k++) {
                size_t n = 0;
                while (*c == ' ') c++;
                if (*c == '"') { c++; while (*c && *c != '"' && n < 259) dst[k][n++] = *c++; if (*c) c++; }
                else while (*c && *c != ' ' && n < 259) dst[k][n++] = *c++;
                dst[k][n] = 0;
            }
            if (in[0] && md_file_to_rtf(in, o, msg)) return 0;
            app_msgbox(NULL, in[0] ? msg : "STAR93 /RTF in.txt [out.rtf]: a Markdown file (a saved report, notes) made into RTF", "StarStereo 93", MB_OK | MB_ICONEXCLAMATION);
            return 1;
        }
    }
    {   /* high-DPI screens: say we draw for the DPI ourselves (looked up: Vista on; Win32s and the rest lack it), and read it */
        typedef BOOL (WINAPI *aware_fn)(void);
        HMODULE user = GetModuleHandle("USER32.DLL");
        aware_fn aware = user ? (aware_fn)GetProcAddress(user, "SetProcessDPIAware") : 0;
        HDC sc;
        if (aware) aware();
        sc = GetDC(NULL); dpi = GetDeviceCaps(sc, LOGPIXELSY); ReleaseDC(NULL, sc);
        {   char t[8];                                   /* STAR93_DPI=144: laid out as for that DPI (for trying it) */
            if (GetEnvironmentVariable("STAR93_DPI", t, sizeof t) && atoi(t) >= 96 && atoi(t) <= 480) dpi = atoi(t); }
        if (dpi < 96) dpi = 96;
    }
    app_look_init();
    star_mark("dpi, app_look_init");
    {   int r = install_cmdline(cmd);                    /* Setup (INSTALL.C): the program's other job, then done */
        if (r >= 0) return r; }
    icon = LoadIcon(inst, MAKEINTRESOURCE(IDI_STAR));
    STAGE(8, "the icon");
    if (!reg("StarStereoFrame", FrameProc, (HBRUSH)(COLOR_APPWORKSPACE + 1), icon) ||
        !reg("StarStereoNet", NetProc, NULL, icon) || !reg("StarStereoTree", TreeProc, NULL, NULL) || !work_register() || !text_register() || !con_register() || !chart_register() || !props_register() || !tool_register() || !lprops_register() ||
        !reg("StarStereoBar", BarProc, NULL, NULL) || !reg("StarStereoStatus", StatusProc, NULL, NULL) || !table_register(icon)) return 1;
    STAGE(1, "the window classes");
    star_mark("window classes");
    menu = LoadMenu(inst, MAKEINTRESOURCE(IDR_MENU));
    if (install_is_installed()) DeleteMenu(menu, IDM_INSTALL, MF_BYCOMMAND);   /* (the installed copy: nothing to install) */
    acc = LoadAccelerators(inst, MAKEINTRESOURCE(IDR_ACCEL));
    LoadString(inst, IDS_READY, status_text, sizeof status_text);
    STAGE(2, "the menu and the keys");
    star_mark("menu, keys");
    ini_open();                                          /* STAR93.INI: what was there last time */
    star_mark("ini_open");
    star_log_open();                                     /* (STARLOG: the developers' timing log) */
    star_count_progress();                               /* (a long count: progress, and Esc stops it) */
    proj = ini_int("Projection", ST_EQUAL_AREA) ? ST_EQUAL_ANGLE : ST_EQUAL_AREA;
    smooth_lines = ini_int("SmoothLines", -1);
    show_bar = ini_int("Toolbar", 1) != 0; show_status = ini_int("StatusBar", 1) != 0;
    ini_str("ReportTemplate", report_tpl, sizeof report_tpl);   /* (the template reports are made by: "" StarStereo's own) */
    {   int x = ini_int("X", -32000), y = ini_int("Y", -32000), wd = ini_int("Width", DPX(820)), ht = ini_int("Height", DPX(600));
        if (wd < 200 || ht < 150) { wd = DPX(820); ht = DPX(600); }
        frame = CreateWindow("StarStereoFrame", PRODUCT, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             x == -32000 ? CW_USEDEFAULT : x, x == -32000 ? CW_USEDEFAULT : y, wd, ht, NULL, menu, inst, NULL);
        if (frame && ini_int("Maximized", 0) && show == SW_SHOWNORMAL) show = SW_SHOWMAXIMIZED;
    }
    {   typedef UINT (WINAPI *gdw_fn)(HWND);              /* (Windows 10 on: the scale of the monitor it opened on, which
                                                            STAR93.INI's place may make another than the main one's) */
        HMODULE u = GetModuleHandle("USER32.DLL");
        gdw_fn gdw = u && frame ? (gdw_fn)GetProcAddress(u, "GetDpiForWindow") : 0;
        char t[8];
        if (gdw && !GetEnvironmentVariable("STAR93_DPI", t, sizeof t)) dpi_to((int)gdw(frame));
    }
    star_mark("frame created");
    recent_menu();
    star_mark("recent_menu");
    if (!frame) return 1;
    STAGE(3, "the frame created");
    app_title_theme(frame);
    star_mark("app_title_theme");
    DragAcceptFiles(frame, TRUE);                        /* (files dropped on it: DROP_FILES) */
    star_mark("DragAcceptFiles");
    {   const char *q;                                   /* /PIPE: no window at all -- commands on stdin (CONSOLE.C con_pipe) */
        for (q = cmd; *q; q++) if ((q == cmd || q[-1] == ' ') && (q[0] == '/' || q[0] == '-') && !strnicmp(q + 1, "PIPE", 4) && (q[5] == 0 || q[5] == ' ')) pipe_mode = 1;
        if (pipe_mode) show = SW_HIDE; }
    if (!pipe_mode) { show_held = 1; show_how = show; }   /* (shown when everything is made, or when a question needs it: app_show_frame) */
    data_new();
    res_hook = res_news;                                 /* (a result's account changed, or it went: its tabs follow) */
    res_charts_many = 1;                                 /* (each chart its own tab, beside the net) */
    tools_define();                                      /* (the tools as panels) */
    tool_def(T_CORE, IDD_CORE, (DLGPROC)CoreDlg, "Oriented Core", "&Run", do_core_go);
    ssd_layout_out = work_layout_text; ssd_layout_in = work_layout_load;   /* (the workspace kept with the document) */
    make_panels();
    star_mark("make_panels");
    work_reset();                                        /* the layers, the net, the table: where a document starts them */
    star_mark("work_reset");
    /* the command line: files to open, the first as the document, the rest as layers on it (quotes allowed) */
    {   int first = 1, want_run = 0, want_listen = 0;
        static char script[600];                      /* (the script's path and its parameters) */
        for (;;) {
            size_t k = 0;
            while (*cmd == ' ') cmd++;
            if (!*cmd) break;
            if (*cmd == '"') { cmd++; while (*cmd && *cmd != '"' && k < sizeof file - 1) file[k++] = *cmd++; if (*cmd) cmd++; }
            else while (*cmd && *cmd != ' ' && k < sizeof file - 1) file[k++] = *cmd++;
            file[k] = 0;
            if ((file[0] == '/' || file[0] == '-') && (file[1] == 'M' || file[1] == 'm') && !file[2]) { measure = 1; continue; }   /* /M: the timings on the status line (the slow-machine check) */
            if ((file[0] == '/' || file[0] == '-') && !lstrcmpi(file + 1, "RUN")) { want_run = 1; continue; }   /* /RUN SCRIPT: STAR30's switch, the script in the console */
            if ((file[0] == '/' || file[0] == '-') && !lstrcmpi(file + 1, "PIPE")) continue;
            if ((file[0] == '/' || file[0] == '-') && !lstrcmpi(file + 1, "STRICT")) { gcs_strict = 1; continue; }   /* (scripts strict: GCS.H) */
            if ((file[0] == '/' || file[0] == '-') && !lstrcmpi(file + 1, "LISTEN")) { want_listen = 1; continue; }   /* (LIVE.C: driven from the start) */
            if (want_run == 1) { sprintf(script, "\"%.200s\"", file); want_run = 2; continue; }
            if (want_run == 2 && strchr(file, '=') && strlen(script) + strlen(file) + 2 < sizeof script) { strcat(script, " "); strcat(script, file); continue; }   /* (the script's parameters: name=value) */
            load(file, first);
            first = 0;
        }
        if (first) open_net();
        if (pipe_mode) { con_pipe(); return 0; }         /* (a pipe session: over when its stdin is; nothing saved) */
        /* shown now, everything in it made and placed while it was hidden: its first paint the finished window, and
           the message loop straight after -- ready as soon as it is seen (a script, though, runs in sight: below) */
        star_mark("files, open_net (hidden)");
        app_show_frame();
        STAGE(4, "the frame shown");
        if (want_listen) { char t[200]; live_start(t); set_status(t); con_print(t); }
        if (want_run == 2) con_run(script);
    }
    STAGE(5, "the net window");
    star_mark("the message loop");
    star_marks_out();
    while (GetMessage(&mg, NULL, 0, 0)) {
#ifdef STAR_TRACE
        if (stop_at == 6 && mg.message == WM_PAINT) { static int np = 0; if (++np > 20) STAGE(6, "twenty paints"); }
#endif
        if (mg.message == WM_CHAR && mg.wParam == ':') {    /* ':' -- STAR30's key for its command line: the console (not while typing in a field) */
            char cls[16];
            HWND f = GetFocus();
            if (!f || !GetClassName(f, cls, sizeof cls) || lstrcmpi(cls, "Edit")) { con_open(); continue; }
        }
        {   HWND pf = props_form();                      /* the Properties form: Tab and Enter, as a modeless dialog's */
            if (pf && (mg.hwnd == pf || IsChild(pf, mg.hwnd)) && IsDialogMessage(pf, &mg)) continue;
            if ((pf = tool_form_of(mg.hwnd)) != 0 && IsDialogMessage(pf, &mg)) continue;
            if ((pf = lprops_form_of(mg.hwnd)) != 0 && IsDialogMessage(pf, &mg)) continue; }   /* (a tool's, the same) */
        /* (a cell being edited keeps its keys: Ctrl+Z there undoes the typing, not the data) */
        if (GetFocus() == table_editor() && table_editor() || !TranslateAccelerator(frame, acc, &mg)) {
            TranslateMessage(&mg);
            DispatchMessage(&mg);
        }
    }
    return (int)mg.wParam;
}
