/*
 * APP.H -- StarStereo 93's shared state: the data, what is shown, the screen's
 * layout, the commands the menus and keys send. (STARSTER.EXE is its 8.3 name.)
 */
#ifndef APP_H
#define APP_H

#include <stdio.h>
#include "stereo.h"
#include "gfx.h"
#include "vga.h"

#define PRODUCT   "StarStereo 93"
#define ENGINE    "Professional DOS Engine 3.0"
#define G         40                     /* the counting grid, as wuffle's */
#define MAXGC     46
#define LBL       16                     /* a label's length */
#define NOVAL     (-0x7FFFFFFFL)         /* an attitude not filled in yet */

/* ---- the data: one row a measurement ---- */
typedef struct {
    char kind;                           /* 0 plane, 1 line */
    s32  a1, a2;                         /* dip direction / dip, or trend / plunge (Q16.16), NOVAL if empty */
    dvec d;                              /* its pole, or the line (when a1, a2 are set) */
    char label[LBL];
} row;

extern row  *rows;
extern long  nrows;
extern int   akind;                      /* what the statistics are of: 0 planes' poles, 1 lines */
extern dvec *dv;                         /* the analysed set, contiguous */
extern long  n;                          /* its size */
extern long  nplanes, nlines, skipped;
extern char  fname[80];
extern int   changed;                    /* edited since it was read or saved */

int  data_load(const char *path, int want, char *msg);
int  data_save(const char *path, char *msg);
void data_new(void);
long data_insert(long at, int kind);     /* an empty row after `at` (-1: at the top); its index */
void data_delete(long r);
void data_set(long r, s32 a1, s32 a2);   /* fill in a row's attitude */
int  data_valid(const row *w);
void data_refresh(void);                 /* after any change: the analysed set, the counts */

/* ---- the analysis ---- */
extern st_eigen E;
extern s32  K, rbar;
extern int  Kinf;
extern dvec mean;
extern long counts[G * G];
extern int  dirty, cdirty;               /* the statistics / the counts are stale */
void analyse(void);

/* ---- what is shown ---- */
extern int vmode, proj, show_data, show_gc, contour, show_stats, view_table;
extern char msg[120];
extern FILE *klog;                       /* STARLOG=<file>: BIOS ticks around each key, for timing */

/* ---- colours: the same indices, two palettes -- paper for 12h, a dark preview for Mode X ---- */
enum { C_BG, C_INK, C_GRID, C_POLE, C_LINE, C_GC, C_AXIS, C_BAR, C_BARTXT, C_KEY, C_C1, C_C2, C_C3, C_C4, C_DIM, C_HI };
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

/* ---- numbers without floating point ---- */
void fdeg(char *s, s32 q16, int width);              /* "047" */
void fdec(char *s, s32 v, int shift, int dec);       /* "0.5883" */
void fval(char *s, s32 q16);                         /* "147.7", "64.85" -- as few decimals as it needs */
void fatt(char *s, const dvec *v, int plane);        /* "047/53" */
int  lower_eq(const char *a, const char *b);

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

/* the cursor */
extern int cur_on, cur_mode;             /* shown; 0 projected, 1 attitude */
void cursor_key(int c, int fast);
void cursor_add(void);
void cursor_status(char *s);

#endif
