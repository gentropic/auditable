/*
 * STAR93.H -- what the parts of MAIN.C share with each other (STAR93.EXE alone; APP.H is what the
 * workspace's other panels see): the gdi canvas, the frame's windows and status, the picture, and each
 * part's functions the others call. The parts: MAIN.C (the frame, the commands, WinMain), GDI.C, LAYERS.C,
 * NETWIN.C, BAR.C, FILES.C, FIGURE.C.
 */
#ifndef STAR93_H
#define STAR93_H

#define PRODUCT  "StarStereo 93"
#define EDITION  "StarStereo 93 for Windows 1.0"
#define BAR_H    (app_bar_h())
#define STATUS_H DPX(22)

/* the GDI canvas (GDI.C): the engine's canvas, drawn on a device context */
typedef struct {
    HDC dc;
    HPEN pen[NCOL];
    HBRUSH brush[NCOL];
    HFONT font;
    int clipping;                /* 0 in a metafile: a region there is in the wrong units */
    int th;                      /* the text's height */
    int meta;                    /* drawing into a metafile: it can't measure text, so Arial's widths are given */
    const COLORREF *pal;         /* PAL, or PAL16 on a 16-colour display */
} gdi;
extern const COLORREF PAL[NCOL];         /* the paper palette, by role (GDI.C) */

/* the frame's windows and words (MAIN.C) */
extern HWND bar, sbar, netwin, list, treewin;    /* toolbar, status bar, the net, the layer list and its panel */
extern HMENU menu;
extern char status_text[200], hover_text[200];   /* the status line; what the mouse is over (shown instead) */
extern char msg[160];                            /* a message being put together */
/* the net's picture (MAIN.C) and what the mouse does on it */
extern canvas last;                              /* where the net was last drawn on screen (for the mouse) */
extern int net_dirty;                            /* its picture needs drawing again */
extern int net_tool;                             /* a drag on the net: 0 select, 1 measure, 2 rotate */
extern int measuring;                            /* a measurement being dragged */
/* NETWIN.C's, for the commands */
extern dvec click_dir;                           /* where the net was right-clicked ... */
extern int click_ok;                             /* ... if it was on the net */
extern int snap_on;                              /* a measurement snaps to the data */
/* LAYERS.C's */
extern int cur_group;                            /* the group whose row is selected (-1: a layer's) */

/* MAIN.C */
const char *base_name(void);
int circles_on(const layer *L);
layer *cur(void);
void open_net(void);
void picture(HDC dc, const RECT *rc, int u, int clipping, canvas *out);
void prepare(void);
void refresh(void);
void sel_status(void);
void set_status(const char *s);
int smooth_on(HDC dc);

/* GDI.C */
void g_circle(canvas *c, int x, int y, int r, int col);
void g_clip(canvas *c, int cx, int cy, int r);
void g_dline(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off);
void g_fill(canvas *c, int x0, int y0, int x1, int y1, int col);
void g_line(canvas *c, int x0, int y0, int x1, int y1, int col);
void g_poly(canvas *c, const int *xy, int k, int col);
void g_rect(canvas *c, int x0, int y0, int x1, int y1, int col);
void g_text(canvas *c, int x, int y, const char *s, int col, int tall);
int g_twidth(canvas *c, const char *s);
void gdi_close(gdi *g);
void gdi_open(gdi *g, HDC dc, int u, int clipping);
const COLORREF *pal_of(HDC dc);

/* LAYERS.C */
BOOL CALLBACK GroupDlg(HWND d, UINT m, WPARAM wp, LPARAM lp);
LRESULT CALLBACK TreeProc(HWND w, UINT m, WPARAM wp, LPARAM lp);
void layer_props(void);
void list_fill(void);
void result_command(int id);

/* NETWIN.C */
LRESULT CALLBACK NetProc(HWND w, UINT m, WPARAM wp, LPARAM lp);
void meas_command(int id);

/* BAR.C */
LRESULT CALLBACK BarProc(HWND w, UINT m, WPARAM wp, LPARAM lp);
LRESULT CALLBACK StatusProc(HWND w, UINT m, WPARAM wp, LPARAM lp);

/* FILES.C */
BOOL CALLBACK CoreDlg(HWND d, UINT m, WPARAM wp, LPARAM lp);
void do_core(void);
void do_core_go(void);
void do_open(void);
void frame_title(void);
int is_ssd(const char *p);
int keep_changes(void);
int load(const char *p, int fresh);
void paste_layer(void);
void pick_file(int fresh);
void recent_menu(void);
void save_csv(void);
int save_doc(int as);

/* FIGURE.C */
void copy_rtf_too(HWND ed);
void do_copy(void);
void do_export(void);
void do_print(void);
void do_report(void);
void do_reptpl(void);
void do_runscript(void);
void do_savebmp(void);
void do_saverep(void);
void fig_current(void);
void res_news(int what, int uid);

#endif
