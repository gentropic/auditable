/*
 * APP.H -- what the parts of StarStereo 93 for Windows share: the frame and
 * its workspace, the status line, and "the data changed: redraw what shows it".
 */
#ifndef APP_H
#define APP_H

#include <windows.h>
#include "uni.h"                                         /* (text and paths to Windows: Unicode on NT -- UNI.C) */

extern HINSTANCE hinst;
extern HWND frame;
/* the screen's DPI: sizes are written for 96 and scaled (DPX); the toolbar's 16-pixel glyphs scale only by whole
   numbers (KS), so they stay crisp. app_quality: the fonts' quality -- ClearType where Windows has it (XP on) */
extern int dpi;
void   con_rescale(void);                                  /* the window moved to a monitor of another scale (WM_DPICHANGED): */
void   props_rescale(void);                                /* each part's kept fonts made again, at DPX's new scale */
void   table_rescale(void);
void   textab_rescale(void);
void   layers_rescale(void);
void   work_rescale(int olddpi);
#define DPX(v) ((int)((long)(v) * dpi / 96))
#define KS (dpi >= 192 ? dpi / 96 : 1)
int app_quality(void);
/* the look (look.c): the interface's font face (the system's message font; Arial where Windows can't say), a dialog
   shown in that font, the title bar dark when the user's apps are */
const char *app_ui_face(void);
int  app_dialog(int id, DLGPROC proc);
int  app_msgbox(HWND w, const char *text, const char *cap, UINT flags);   /* MessageBox, as a task dialog on Vista on (VISTA.C) */
int  app_ask_save(HWND w, const char *text, const char *cap);             /* "Save the changes?": Save, Don't save, Cancel */
int  app_classic(void);                        /* STAR93_CLASSIC: the 1993 look (LOOK.C) */
HWND app_form(int id, HWND parent, DLGPROC proc, LPARAM lp, int child);   /* a modeless form in the system's font (LOOK.C) */
void *app_template_font(const void *t, unsigned long size);   /* LOOK.C: a dialog template in the interface's font
                                                                 (malloc'd; 0: keep its own -- the classic look) */
int  file_dialog(OPENFILENAME *of, int save);                  /* WIDE.C: the Open/Save dialogs, Unicode on NT */
int  win_form(const char *title, struct gcs_field_ *f, int n); /* FORM.C: a script's parameters (GCS.H) */
void app_title_theme(HWND w);
void app_look_init(void);                /* before the first window (STAR93_CLASSIC: the 1993 look) */
/* the theme where there is one (XP on, themes on): NULL otherwise -- then draw as in 1993 */
HANDLE app_theme_open(HWND w, const WCHAR *cls);
int    app_theme_size(HANDLE t, HDC dc, int part, int state, SIZE *z);   /* a part's own size (LOOK.C) */
void   app_taskbar_progress(HWND w, int done, int of);   /* a long count on the taskbar button (VISTA.C: Windows 7 on) */
void   app_taskbar_end(HWND w, int stopped);
void   app_jumplist_soon(HWND w);
void   scripts_menu(HMENU sm);                             /* SCRIPTS.C: the Scripts menu, as it opens */
int    scripts_command(int id);                           /* one of its commands: 1 if it was */
void   scripts_ran(const char *path);                     /* a script run: first in the last five */
void   scripts_mine(char *dir);                           /* My scripts' folder */                          /* the recent files changed: the jump list made again */
int    app_themed(void);                  /* the theme in use: the toolbar drawn for it (LOOK.C) */
int    app_high_contrast(void);           /* high contrast on: the interface and the net's paper in the system's colours */
void   app_high_contrast_again(void);     /* (the settings changed: asked again) */
int    app_bar_h(void);                   /* the toolbar's height (BAR.C) */
void app_theme_close(HANDLE t);
int  app_theme_draw(HANDLE t, HDC dc, int part, int state, const RECT *r);
void app_track_leave(HWND w);            /* WM_MOUSELEAVE when the mouse leaves w (NT 4 / 98 on) */

void app_refresh(void);                  /* the data or a setting changed: the net, the list, the table, the bar */
int  app_save_doc(const char *p, char *m);   /* the document saved as p (an .SSD); m: what happened */
int  app_open(const char *path);         /* 1 opened */
const char *app_status_text(void);       /* what the status line says */
int  save_picture(const char *path);     /* the net, 1000 x 700: PNG when the name ends .png, else BMP; 1 written (FIGURE.C) */
int  is_png(const char *path);           /* the name ends .png, any case */
int  picture_wh(const char *path, int w, int h);   /* the figure shown, w x h (0: 1000 x 700); 1 written (FIGURE.C) */
int  con_piping(void);                   /* STAR93 /PIPE running (or a live line): no one to ask */
int  con_live(char *line, HANDLE out);   /* CONSOLE.C: a line from a program driving this window, answered to out */
int  con_live_running(void);             /* ... one is running now */
int  live_supported(void);               /* LIVE.C: other programs can drive this window here (NT on) */
int  live_on(void);                      /* ... they can, now */
int  live_start(char *msg);              /* ... let them (\\.\pipe\starstereo-PID, this user only); msg: what happened */
void live_stop(void);
int  install_cmdline(const char *cmd);   /* INSTALL.C: /INSTALL, /UNINSTALL -- WinMain's return; -1: neither */
void app_open_dummy_(void);         /* a file opened as the document (an .SSD, or data: a new one) -- the changes asked about */
void app_status(const char *s);
const char *app_dataset_name(void);      /* the active dataset's name, for titles */
const COLORREF *app_palette(HDC dc);     /* the roles' colours for this device (16-colour safe on a VGA) */

/* the workspace (work.c): the panels in tab stacks, laid out by core/rails (RAILS.H) */
enum { TAB_TREE = 1, TAB_NET, TAB_TABLE, TAB_CONSOLE, TAB_PROPS, TAB_TEXT0 = 100 };
#define TAB_CHART0 0x10000L                     /* a chart's tab: + its result's uid; the Mohr diagram's: itself (chart.c) */
#define WM_APP_COUNTED (WM_USER + 42)           /* (posted to the frame: a count was stopped -- its contours are off) */
#define WM_APP_REFRESH (WM_USER + 40)           /* (posted to the frame: refresh, when it's safe) */
int  work_figure(void);
int  work_small(void);
void work_float_tab(int tab, int on);           /* a tab floated (1) over the workspace, or docked again (0) */
void work_float_toggle(void);                   /* Window > Float or dock this panel: the one with the keyboard */                          /* a short workspace (640 x 480): the properties a tab beside the layers */                         /* the figure tab last brought forward: TAB_NET, or a chart's */
extern HWND workwin;
int  work_register(void);
HWND work_create(HWND parent);
void work_panel(int tab, HWND w, const char *title, int closable);   /* a panel (a child of workwin) known by its tab */
void work_title(int tab, const char *title);
void work_show(int tab);                 /* brought to the front -- put back at its usual place if it was closed */
void work_close(int tab);
void work_forget(int tab);
void work_layout(void);                  /* the panels moved where the layout says */
void work_reset(void);                   /* the arrangement a document starts with */

/* /M: the last layout's and net picture's times on the status line (a test switch: the slow-machine check) */
extern int measure;
extern long t_layout, t_net;
void app_timing(void);
/* STARLOG=FILE: the developers' timing log, as STAR30 keeps one -- each event as it starts (<) and ends (>), Windows'
   milliseconds (GetTickCount), the count's method with it: where a slow machine's time goes */
void star_log(const char *what, int method, int edge);
void star_log_open(void);
void star_count_progress(void);
void app_show_frame(void);                 /* the frame shown, if the start still holds it hidden (MAIN.C) */
void star_mark(const char *what);           /* (STARLOG: a start-up step's time) */
extern int star_counting;                /* a count is running (its progress shown, the messages taken between rows): the
                                            panels that read the data don't paint till it's over -- a dataset is swapped in */

/* the accounts in tabs (textab.c) */
int  text_register(void);
void text_open(int ri);                  /* result ri's account in its tab, brought forward */
int  text_make(int ri);                  /* ... made, not shown: its tab's id (0: none) */
const char *work_layout_text(void);      /* the layout as the .SSD keeps it (an account's tab by its result's place) */
void work_layout_load(const char *t);    /* ... and back, the accounts' tabs made again */
void text_news(int what, int uid);       /* RESULT.H's res_hook */

/* the console (console.c): the command language at a prompt */
extern HWND conwin;
int  con_register(void);
void con_make(void);                     /* its panel made, not shown */
void con_open(void);                     /* shown, the typing there */
void con_print(const char *s);           /* lines into its record, above the prompt */
void con_echo(const char *cmd);          /* a menu's action, said as its command */
void con_run(const char *path);          /* STAR93 /RUN SCRIPT: run in the console, as if typed */
void con_pipe(void);                     /* STAR93 /PIPE: commands from stdin, replies to stdout, until stdin ends */
void app_sync(int to_layer);             /* the language's display globals <-> the current layer's settings (STAR93
                                            keeps them per layer; STAR30's verbs set the globals) */

/* the charts as tabs (chart.c): a rose, a histogram, the Mohr diagram */
int  chart_register(void);
int  chart_make(int ri);                 /* result ri's chart tab made (ri -1: the Mohr diagram's): its id, 0 if none */
void chart_sync(void);                   /* the tabs follow the results (shown = a tab open); all drawn again */
void chart_news(int what, int uid);      /* RESULT.H's res_hook, for the charts */
void app_figure(HDC dc, RECT *rc, int kind, int ri);   /* a figure drawn: NET.H's fig_kind / fig_res */

/* the Properties panel (props.c): the selected result's settings and notes; Apply computes it again */
extern HWND propswin;
int  props_register(void);
void props_make(void);
void props_show(int ri);                 /* result ri's (-1: nothing selected) */
void props_new(int kind);                /* a new analysis's form (RESULT.H's RK_), brought forward */
void props_open(void);
void props_notes(int ri);                /* result ri's, the typing in its notes */
void props_apply(void);                  /* the form's Apply / Compute (TOOLS.C's procedures call it) */
void props_news(int what, int uid);      /* RESULT.H's res_hook, for the panel */
HWND props_form(void);                   /* the form showing (for IsDialogMessage), or 0 */
void props_show_layer(void);             /* the active layer's properties, in the panel (if it is shown) */
void props_layer_heading(void);          /* ... after its Apply: the heading again, the form as it is */
void props_layer(void);                  /* ... the panel brought forward, the typing in its form */
HWND app_layer_form(HWND parent);        /* the active layer's form (LAYERS.C's LayerDlg, as a child) */
void app_tree_refresh(void);             /* the layers' list drawn again (a result's notes marker) */

/* the tools as panels (toolpan.c): each a dialog's form, floating, Run and Close */
enum { T_GEOM, T_BLIND, T_ROT, T_WEIGHTS, T_TEND, T_SETS, T_SPLIT, T_COMPARE, T_SPACING, T_CORE, T_LEVELS, NTOOL };
#define TAB_TOOL0 50                            /* a tool's panel: + its T_ */
#define TAB_LPROP0 70                           /* a layer's properties window: + its slot (LPROPS.C) */
#define NLPROP 8
int  lprops_register(void);
void fonts_init(void);                   /* FONTS.C: Windows' fonts for the figure files' letters (EXPORT.H's exp_font) */
int  wide_on(void);                      /* WIDE.C: Unicode file names (NT) -- FILEIO.H */
void ui_text(char *s);                   /* s readied for a window, in place: the code page's on 3.1 and 95; on NT as it is */
const char *ui_copy(const char *s);      /* ... a copy of s, so (four of them in turn) */
int  ui_to_wide(const char *s, wchar_t *w, int n);       /* a cell's text as UTF-16 (the clipboard, NT on) */
void ui_from_wide(const wchar_t *w, char *s, int size);  /* ... and back, as UTF-8 */
void table_copy(int whole);              /* TABLE.C: the selected cells (or rows, or the current cell; whole: the
                                            table) on the clipboard, tab-separated */
void table_paste(void);                  /* ... the clipboard's tab-separated text into the cells at the cursor */
char *clip_text(void);                   /* ... the clipboard's text (UTF-8; malloc'd, 0 if none), CR LF made LF */
const char *wide_cmdline(const char *cmd);
int  assoc_supported(void);              /* ASSOC.C: .SSD files by a double click (Windows 2000 on, per user) */
int  assoc_state(void);                  /* 0 not; 1 this copy's; 2 another copy's */
int  assoc_set(int on, char *msg);
void assoc_for(const char *exe);         /* (Setup: register this exe, not the running one; "" again after) */
int  install_is_installed(void);         /* INSTALL.C: this copy is the one Setup installed (its PACKING.LST says so) */
void install_run(HWND w);                /* File > Install: STAR93 /INSTALL, as its own process */
int  app_shortcut(const char *lnk, const char *target, const char *desc);   /* VISTA.C: a .LNK (95 / NT 4 on) */
void lprops_open(int li);                /* layer li's properties in a window bound to it */
void lprops_changed(int uid, HWND except); /* layer uid's settings changed: its windows filled again (not except) */
void lprops_sync(void);                  /* a window whose layer is gone, closed */
int  lprops_uid_of(HWND d);              /* a bound form's layer uid, or 0 */
void lprops_close(HWND d);
HWND lprops_form_of(HWND h);
HWND app_layer_form_for(HWND parent, int uid);   /* LAYERS.C's LayerDlg as a child, bound to layer uid (0: the current one) */
int  tool_register(void);
void tool_def(int t, int dlg, DLGPROC proc, const char *title, const char *run, void (*go)(void));
void tool_open(int t);
void tool_end(HWND d, int r);                   /* a dialog's EndDialog -- or a panel's Run (r) / Close */
HWND tool_form_of(HWND h);
void tools_define(void);                        /* TOOLS.C's tools, defined (FILES.C's Oriented Core too) */
void work_float_new(int tab, int cw, int ch);   /* a panel as a float sized to cw x ch (a form) -- or brought forward */

/* the table (table.c) */
extern HWND tablewin;
int  table_register(HICON icon);
void table_make(void);                   /* the table's panel made, not shown */
void table_open(void);
void table_refresh(void);                /* the data changed (or the active dataset did) */
HWND table_editor(void);                 /* the cell being edited, or 0 (keys then go to it, not the menu) */

#endif
