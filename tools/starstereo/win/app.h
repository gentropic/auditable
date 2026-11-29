/*
 * APP.H -- what the parts of StarStereo 93 for Windows share: the frame and
 * its MDI client, the status line, and "the data changed: redraw what shows it".
 */
#ifndef APP_H
#define APP_H

#include <windows.h>

extern HINSTANCE hinst;
extern HWND frame, mdi;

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
