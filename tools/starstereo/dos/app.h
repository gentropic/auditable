/*
 * APP.H -- StarStereo 93's shared state: the data, what is shown, the screen's
 * layout, the commands the menus and keys send. (STARSTER.EXE is its 8.3 name.)
 */
#ifndef APP_H
#define APP_H

#include <stdio.h>
#include "data.h"
#include "net.h"
#include "gfx.h"
#include "vga.h"

#define PRODUCT   "StarStereo 93"
#define ENGINE    "Professional DOS Engine 3.0"

/* ---- what is shown ---- */
extern int vmode, view_table;   /* (what the net shows: net.h) */
extern char msg[120];
extern FILE *klog;                       /* STARLOG=<file>: BIOS ticks around each key, for timing */

/* ---- colours: the roles are net.h's; two palettes -- paper for 12h, a dark preview for Mode X ---- */
extern unsigned char pal12[256 * 3], palx[256 * 3];

/* ---- the layout of a screen (640x480 or 320x240) ---- */
typedef struct {
    int w, h;
    int cx, cy, r;                       /* the net */
    int px;                              /* the panel's left edge */
    int tall, lh, small;                 /* text rows twice the font (16 px) or once (9 px), Mode X */
    int top, bottom;                     /* the content between the menu bar and the status line */
} layout;
layout lay_of(const gfx *g);

/* ---- the views ---- */
void render_plot(gfx *g, int live);      /* the net and its panel: what a PCX holds */
void render_base(gfx *g, int live);      /* that, or the table, plus the menu bar and the status line */
void draw_cursor(gfx *g);                /* the arrow-key cursor, over a copy of the base */
void cursor_xor(int on);                 /* 12h: the cursor XORed onto the screen itself (1), or off it (0) */
int  cursor_xored(void);
void table_draw(gfx *g, const layout *L);
int  table_key(gfx *g, int c);           /* 0: not a table key; 1: redraw; 2: only rows changed (table_quick); 3: scrolled a row (table_scroll); 4: scrolled more (table_area) */
int  table_quick(gfx *g, int *y0, int *y1);   /* those rows, redrawn into g; their bands */
void table_area(gfx *g, int *x0, int *y0, int *x1, int *y1);   /* 4: the rows region, redrawn */
int  table_scroll(gfx *g, int *ry0, int *ry1, int *rx1, int *dy, int *y0, int *y1);   /* 3: moved a row */
void table_reset(void);
int  table_editing(void);
void cursor_cone(int deg);              /* the rows within deg of the cursor: added to the selection */               /* a cell is being edited (its keys are its own: no undo then) */

/* the cursor */
extern int cur_on, cur_mode;             /* shown; 0 projected, 1 attitude */
void cursor_key(int c, int fast);
void cursor_add(void);
void cursor_status(char *s);

#endif
