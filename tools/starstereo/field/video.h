/*
 * VIDEO.H -- StarStereo 1.9's screens: whatever card the PC has, from an
 * 8086's CGA up. Drawn straight into video memory (an 8086 has no room for a
 * framebuffer), one pixel routine per mode, under the engine's canvas.
 */
#ifndef VIDEO_H
#define VIDEO_H

#include "net.h"

enum { V_TEXT, V_CGA, V_HERC, V_EGA, V_MCGA, V_VGA, V_PRN, V_PC98, V_TTY, V_OLI, V_AMS, V_JR };   /* OLI: Olivetti M24 / AT&T 6300 640x400; AMS: Amstrad PC1512 640x200x16; JR: PCjr / Tandy 1000 640x200x4 */

/* the machine: an IBM PC or a clone, an NEC PC-98, or some other MS-DOS machine (plain DOS: V_TTY, the net in
   characters through DOS -- no BIOS, no ports, no video memory) */
enum { M_IBM, M_PC98, M_DOS };
int  video_machine(void);

typedef struct {
    int mode;                    /* V_... */
    int w, h;                    /* pixels */
    int asp_num, asp_den;        /* a pixel's height over its width, as num/den (CGA 12/5, VGA 1/1) */
    int colour;                  /* 16 colours (EGA, VGA) or 2 */
    const char *name;
} screen;

extern screen scr;

int  video_detect(void);         /* the best mode this PC has */
int  video_open(int mode);       /* into it; 0: this card can't */
void video_close(void);          /* back to text */
void video_clear(void);          /* paper white */
void video_fill(int x0, int y0, int x1, int y1, int col);
void video_text(int x, int y, const char *s, int col);   /* 8x8 font, top-left at x, y */
void video_canvas(canvas *c);    /* the engine's canvas over the screen (cx, cy, r, ry left to the caller) */
void video_tty_show(int rows);   /* plain DOS: the first rows of the picture, printed through DOS */

/* the printer: scr set to the page (V_PRN), and the drawing goes into one band of 8 rows at a time --
   buf[x], bit 7 the top row (an Epson 9-pin's top pin) */
void video_band(int y0, unsigned char *buf);
void video_shade(int row, int col, int level);   /* text mode: a cell's density shade, 0..4 */
void video_flush(void);          /* text mode: the cells onto the screen (the others draw directly) */

#endif
