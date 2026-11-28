/*
 * GFX.H -- drawing into a framebuffer in ordinary memory, one byte a pixel.
 * The video layer (VGA.C) copies it to the screen; PCX files are written from
 * it, so a picture saved is the picture shown, on any machine. No hardware here:
 * it compiles natively too.
 */
#ifndef GFX_H
#define GFX_H

#include <stdio.h>

typedef struct {
    int w, h;
    unsigned char *px;           /* w*h bytes, row by row */
    long cx, cy, r2;             /* when r2 > 0, pixels outside this circle are not drawn */
} gfx;

int  g_open(gfx *g, int w, int h);
void g_close(gfx *g);
void g_clip(gfx *g, int cx, int cy, int r);              /* r 0: no clipping */
void g_clear(gfx *g, int c);
void g_pset(gfx *g, int x, int y, int c);
void g_line(gfx *g, int x0, int y0, int x1, int y1, int c);
void g_dline(gfx *g, int x0, int y0, int x1, int y1, int c, int on, int off);   /* dashed */
void g_circle(gfx *g, int cx, int cy, int r, int c);
void g_disc(gfx *g, int cx, int cy, int r, int c);
void g_rect(gfx *g, int x0, int y0, int x1, int y1, int c);
void g_fill(gfx *g, int x0, int y0, int x1, int y1, int c);
int  g_text(gfx *g, int x, int y, const char *s, int c, int tall);  /* tall: each font row twice */
int  g_pcx(const gfx *g, const unsigned char *pal, FILE *f);      /* pal: 256 x RGB */

#endif
