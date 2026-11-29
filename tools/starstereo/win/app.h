/*
 * APP.H -- what the parts of StarStereo 93 for Windows share: the frame and
 * its MDI client, the status line, and "the data changed: redraw what shows it".
 */
#ifndef APP_H
#define APP_H

#include <windows.h>

extern HINSTANCE hinst;
extern HWND frame, mdi;
/* the screen's DPI: sizes are written for 96 and scaled (DPX); the toolbar's 16-pixel glyphs scale only by whole
   numbers (KS), so they stay crisp. app_quality: the fonts' quality -- ClearType where Windows has it (XP on) */
extern int dpi;
#define DPX(v) ((int)((long)(v) * dpi / 96))
#define KS (dpi >= 192 ? dpi / 96 : 1)
int app_quality(void);
/* the look (look.c): the interface's font face (the system's message font; Arial where Windows can't say), a dialog
   shown in that font, the title bar dark when the user's apps are */
const char *app_ui_face(void);
int  app_dialog(int id, DLGPROC proc);
void app_title_theme(HWND w);
void app_look_init(void);                /* before the first window (STAR93_CLASSIC: the 1993 look) */
/* the theme where there is one (XP on, themes on): NULL otherwise -- then draw as in 1993 */
HANDLE app_theme_open(HWND w, const WCHAR *cls);
void app_theme_close(HANDLE t);
int  app_theme_draw(HANDLE t, HDC dc, int part, int state, const RECT *r);
void app_track_leave(HWND w);            /* WM_MOUSELEAVE when the mouse leaves w (NT 4 / 98 on) */

void app_refresh(void);                  /* the data or a setting changed: the net, the list, the table, the bar */
void app_status(const char *s);
const char *app_dataset_name(void);      /* the active dataset's name, for titles */
const COLORREF *app_palette(HDC dc);     /* the roles' colours for this device (16-colour safe on a VGA) */

/* the table (table.c) */
extern HWND tablewin;
int  table_register(HICON icon);
void table_open(void);
void table_refresh(void);                /* the data changed (or the active dataset did) */
HWND table_editor(void);                 /* the cell being edited, or 0 (keys then go to it, not the menu) */

#endif
