/*
 * PNG.H -- pictures saved as PNG (DEFLATE.H's encoder): a palette picture as it is (STAR30's framebuffer), and an
 * RGB one -- with a palette when it has 256 colours or fewer, as a net nearly always has, else as RGB.
 * 1 written, 0 not (no memory, or the file).
 */
#ifndef PNG_H
#define PNG_H

#include <stdio.h>

/* w x h pixels of one byte each, `stride` bytes from a row to the next; pal: n colours (1..256), RGB each */
int png_write8(FILE *f, int w, int h, const unsigned char *px, long stride, const unsigned char *pal, int n);
/* w x h pixels of three bytes, `stride` bytes a row; bgr: blue first (a Windows DIB); up: the bottom row first
   (a DIB again) */
int png_write_rgb(FILE *f, int w, int h, const unsigned char *px, long stride, int bgr, int up);

#endif
