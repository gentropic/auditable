/*
 * VGA.H -- the screen and the keyboard. Two graphics modes, one framebuffer
 * (GFX.H) drawn into either:
 *   Mode X   320x240, 256 colours, square pixels, two pages flipped -- the preview
 *   mode 12h 640x480, 16 colours -- the print-quality plot
 * (Not mode 13h: its pixels are not square, and the net would be an ellipse.)
 * Built natively, there is no screen: vga_mode() says so, and STARSTER runs
 * batch only.
 */
#ifndef VGA_H
#define VGA_H

#include "gfx.h"

#define VM_TEXT  0
#define VM_X     1               /* 320 x 240 x 256 */
#define VM_12    2               /* 640 x 480 x 16 */

int  vga_mode(int m);                                   /* 0: no such screen here */
void vga_palette(const unsigned char *pal, int n);      /* n colours, RGB 0-255 */
void vga_show(const gfx *g);                            /* the framebuffer to the screen */
void vga_show_rows(const gfx *g, int y0, int y1);       /* 12h: only these rows (a status line) */
void vga_show_rect(const gfx *g, int x0, int y0, int x1, int y1);   /* 12h: only this rectangle (else all) */
void vga_scroll_rect(int x0, int y0, int x1, int y1, int dy);       /* 12h: move it dy rows on the screen itself */
int  vga_direct(void);                                  /* drawing straight into video memory works here (12h) */
void vga_xor_line(int x0, int y0, int x1, int y1, int c, int on, int off);   /* 12h: XORed onto the screen itself */
void vga_xor_end(void);                                 /* the graphics controller back as vga_show wants it */
int  vga_key(void);                                     /* waits: ASCII, or 256 + scan code */
int  vga_keyready(void);
long vga_ticks(void);                                   /* 18.2 a second (the BIOS clock) */

#define K_F1   (256 + 59)
#define K_F2   (256 + 60)
#define K_F3   (256 + 61)
#define K_F4   (256 + 62)
#define K_F5   (256 + 63)
#define K_F6   (256 + 64)
#define K_F7   (256 + 65)
#define K_F8   (256 + 66)
#define K_F9   (256 + 67)
#define K_F10  (256 + 68)
#define K_ESC  27
#define K_ENTER 13
#define K_BKSP 8
#define K_TAB  9
#define K_STAB (256 + 15)
#define K_UP   (256 + 72)
#define K_DOWN (256 + 80)
#define K_LEFT (256 + 75)
#define K_RIGHT (256 + 77)
#define K_PGUP (256 + 73)
#define K_PGDN (256 + 81)
#define K_HOME (256 + 71)
#define K_END  (256 + 79)
#define K_INS  (256 + 82)
#define K_DEL  (256 + 83)
#define K_CHOME (256 + 119)
#define K_CEND (256 + 117)
#define K_CTRL(c) ((c) - 'A' + 1)
int  vga_shift(void);                                   /* a Shift key is down (the BIOS's own flags) */
int  alt_letter(int c);                                 /* Alt + a letter: the letter (lower case), else 0 */

#endif
