/*
 * NET.H -- the net, drawn through a canvas: the graticule, the data, the
 * contours, the eigenvectors. The same code draws the DOS edition's VGA
 * framebuffer and the Windows edition's window, printer page or metafile --
 * each supplies a canvas (a handful of drawing calls) and where the net sits.
 */
#ifndef NET_H
#define NET_H

#include "data.h"

#define MAXGC     46                     /* points along a great circle */

/* the colours, by role: each edition maps them to its own palette */
enum { C_BG, C_INK, C_GRID, C_POLE, C_LINE, C_GC, C_AXIS, C_BAR, C_BARTXT, C_KEY, C_C1, C_C2, C_C3, C_C4, C_DIM, C_HI,
       C_L1, C_L2, C_L3, C_L4, C_L5, C_L6, C_L7, C_L8,      /* L1..L8: the layers' colours (the Windows edition, the exports) */
       C_KFACE, C_KFRIC, C_KDAY, C_KLAT, C_KCRIT, C_KSEC };  /* the kinematic analysis (KIN.H): the slope face, the friction
                                                               cone, the daylight envelope / slip limit, the lateral limits,
                                                               the critical zone, the secondary zone -- each its own DXF layer */
#define NCOL 30

/* what the net shows (both editions' settings) */
extern int proj, show_data, show_gc, contour, show_stats;
extern int net_quick;                    /* drawn quick, without the contours (the view being turned, on a slow machine) */
extern int net_turning;                  /* the view being turned: nothing counted, only the lattice's contours drawn */
#ifndef FIELD_EDITION
extern int show_faults;                  /* with no layers: 1 the slip arrows, 2 the P and T axes (bits) */
extern int show_tend;                    /* the stress's tendency contoured beneath the data: 0 off, 1 slip, 2 dilation */
extern int show_mohr;                    /* the Mohr diagram of the stress held, in the net's place */
extern int fig_kind, fig_res;            /* what net_figure draws: 0 as the settings say; 1 the net only; 2 the chart
                                            fig_res (a result); 3 the Mohr diagram -- STAR93's tabs (NET.C) */
#endif

typedef struct canvas canvas;
struct canvas {
    void *ctx;                           /* the edition's own: a framebuffer, a device context */
    int cx, cy, r;                       /* the net's centre and radius, in the canvas's units */
    int ry;                              /* its vertical radius where pixels aren't square (CGA, EGA, Hercules); 0: r */
    int u;                               /* one "pixel" of marks and offsets (1 on a VGA screen; more on a printer) */
    int mini;                            /* the Mode X preview: the smallest marks ("small" is a macro in windows.h) */
    int tall;                            /* text twice the font's height (as the 12h screen) */
    int north_dy;                        /* the N label's top, above the rim */
    int lh, cw;                          /* the panel's line height and a character's width (net_panel, net_figure) */
    void (*line)(canvas *c, int x0, int y0, int x1, int y1, int col);
    void (*dline)(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off);   /* dashed */
    void (*circle)(canvas *c, int x, int y, int r, int col);
    void (*fill)(canvas *c, int x0, int y0, int x1, int y1, int col);
    void (*rect)(canvas *c, int x0, int y0, int x1, int y1, int col);
    void (*text)(canvas *c, int x, int y, const char *s, int col, int tall);
    int  (*twidth)(canvas *c, const char *s);   /* a text's width, for a proportional font; 0: cw a character */
    void (*clip)(canvas *c, int cx, int cy, int r);   /* draw only inside this circle (r 0: anywhere); null: the engine cuts at the rim itself */
    void (*poly)(canvas *c, const int *xy, int k, int col);   /* a CONVEX polygon filled solid (k x,y pairs, k up to 64); null: the
                                                                 engine fills another way (lines). Not in the Field Edition */
    void (*lineq)(canvas *c, long x0, long y0, long x1, long y1, int col);   /* a line between points in 16ths of a pixel
                                                                 (the curves, unrounded: a smooth canvas's); null: line */
};

void net_draw(canvas *c);
#ifndef FIELD_EDITION
/* a convex polygon's horizontal spans, every step rows: span(ctx, y, xa, xb) -- for a canvas that fills by rows (a
   framebuffer, a pen plotter) */
void net_spans(const int *xy, int k, int step, void (*span)(void *ctx, int y, int xa, int xb), void *ctx);
#endif
#ifndef FIELD_EDITION
void net_faults(canvas *c, int flags, int col);   /* a fault dataset's arrows and axes (FAULT.H) */
#endif

/* overlays: constructions drawn over the data -- a geometry tool's answer, a fold's axis and axial plane, a hole's blind
   zone (not in the 1.9 build) */
enum { OV_PLANE, OV_SMALL, OV_LINE, OV_ELLIPSE };
#define MAXOV 24
/* plane: d its pole; small: about d, half its half-angle; ellipse: about d, half along the axis d2, half2 square to
   it (an elliptical cone: Kent's, Bingham's) */
typedef struct { char kind, col, dash; dvec d; s32 half; char label[16]; dvec d2; s32 half2; } overlay;
extern overlay ovl[MAXOV];
extern int novl;
void ov_clear(void);
int  ov_add(int kind, const dvec *d, s32 half, int col, int dash, const char *label);   /* 0: full */
int  ov_ellipse(const dvec *d, const dvec *d2, s32 a, s32 b, int col, int dash);        /* drawn on both sides: axial */
/* a hole's blind zone: the planes it meets at alpha below `alpha` -- their poles within `alpha` of the great circle
   square to the hole -- drawn (that circle dashed, the band's two edges); the active dataset's poles inside, counted */
long ov_blind(s32 azi, s32 plunge, s32 alpha);                /* everything on the net, the counts computed first if stale */
/* a measurement (STAR93's Measure tool): from A to B, lower-hemisphere directions. MS_GC the arc, the great circle
   through them and its pole; MS_DIAM the small circle on AB as its diameter; MS_ABOUT the small circle about A through
   B. Drawn over the net (the screen's, not a figure's) */
enum { MS_GC, MS_DIAM, MS_ABOUT };
typedef struct { int on, mode; dvec a, b; } measurement;
extern measurement meas;
void meas_draw(canvas *c);
void meas_describe(char *s);                              /* in words, for the status line and the console */
int  meas_pole(dvec *p);                                  /* the great circle's pole (a x b, unit; 0: A, B the same or opposite) */
int  meas_circle(dvec *axis, s32 *half);                  /* MS_DIAM, MS_ABOUT: the small circle */
s32  net_threshold(int method, int k);   /* contour level k (0..3), counts in Q16 */
s32  net_level(int method, int k);       /* ... in the method's own units (sigma, %, x uniform), Q16 */
#ifndef FIELD_EDITION
extern int cnt_custom, cnt_fill;         /* the contour levels typed (cnt_lv), and filled bands */
extern s32 cnt_lv[4];
#endif
void net_data(canvas *c, int method, int gc, int gcol, int points, int pcol, int lcol, int stats);   /* the active dataset, as asked */
/* the panel beside the net: the file, the counts, the projection, the statistics, the contour key. hint: a last
   line when there is no data (null: none) */
void net_panel(canvas *c, int x, int y, const char *name, const char *hint);
/* the net and its panel laid out in a rectangle of the canvas (cx, cy, r, north_dy set from it; u, lh, cw and the
   calls the caller's). The Windows window, its printer page, its metafile and every export draw through this */
void net_figure(canvas *c, int x, int y, int w, int h, const char *name, const char *hint);
/* the net coordinates (Q2.30, the unit circle) of a direction / a point, on the canvas */
void net_at(const canvas *c, s32 x, s32 y, int *sx, int *sy);
void net_dot(const canvas *c, const dvec *d, int *sx, int *sy);
/* the direction under a canvas point, if it is on the net (1) */
int  net_dir(const canvas *c, int sx, int sy, dvec *d);

#endif
