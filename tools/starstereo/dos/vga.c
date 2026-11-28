/*
 * VGA.C -- Mode X and mode 12h, by the registers. The VGA's memory is at
 * linear 0xA0000, which a zero-based flat extender (DOS/32A, DOS/4GW) lets us
 * address with an ordinary pointer.
 */
#include <string.h>
#include <stdlib.h>
#include "vga.h"
#include "fixmath.h"

#ifdef __WATCOMC__
#include <conio.h>
#include <i86.h>

#define VRAM     ((unsigned char *)0xA0000L)
#define SEQ      0x3C4
#define CRTC     0x3D4
#define GC       0x3CE
#define STATUS   0x3DA
#define PAGE_X   19200U                  /* 320 x 240 / 4 planes */

static int mode = VM_TEXT;
static unsigned char *shown = 0;          /* 12h: what is on the screen now (only what changes is sent) */
static int full = 1;                      /* the next show sends everything */
static int xor_c = -1;                    /* the graphics controller is set up to XOR this colour (-1: as vga_show leaves it) */

/* eight pixels into four plane bytes at once: each colour's lookup word has its plane bits one to a byte, so
   shifting the word left and ORing the next pixel's in builds all four bytes together (byte p: plane p) */
static u32 spread[16];
static void spread_init(void)
{
    int c, p;
    for (c = 0; c < 16; c++) { spread[c] = 0; for (p = 0; p < 4; p++) if (c & (1 << p)) spread[c] |= 1UL << (8 * p); }
}
/* ...and two at a time: a 16-bit read is two pixels, p0 | p1 << 8 -- under 4096, both being under 16 -- and a
   16 KB table turns it into both pixels' bits in all four planes: eight pixels in four lookups */
static u32 *pair = 0;
static void pair_init(void)
{
    int a, b;
    if (!pair) pair = (u32 *)malloc(4096 * sizeof *pair);
    if (!pair) return;
    for (a = 0; a < 16; a++) for (b = 0; b < 16; b++) pair[a | (b << 8)] = (spread[a] << 1) | spread[b];
}
static u32 pack8(const unsigned char *s)
{
    const unsigned short *w = (const unsigned short *)s;
    u32 a;
    if (!pair) {                                         /* (no memory for the table: a pixel at a time) */
        a = spread[s[0] & 15];
        a = (a << 1) | spread[s[1] & 15]; a = (a << 1) | spread[s[2] & 15]; a = (a << 1) | spread[s[3] & 15];
        a = (a << 1) | spread[s[4] & 15]; a = (a << 1) | spread[s[5] & 15]; a = (a << 1) | spread[s[6] & 15];
        return (a << 1) | spread[s[7] & 15];
    }
    a = pair[w[0] & 0x0F0F];
    a = (a << 2) | pair[w[1] & 0x0F0F];
    a = (a << 2) | pair[w[2] & 0x0F0F];
    return (a << 2) | pair[w[3] & 0x0F0F];
}

static unsigned page = 0;                /* Mode X: the page being drawn (not shown) */

static void bios_mode(int m) { union REGS r; r.w.ax = (unsigned short)m; int386(0x10, &r, &r); }

int vga_mode(int m)
{
    static const unsigned short crtc_x[] = {      /* 320 x 240, 60 Hz (Abrash) */
        0x0D06, 0x3E07, 0x4109, 0xEA10, 0xAC11, 0xDF12, 0x0014, 0xE715, 0x0616, 0xE317
    };
    union REGS r;
    unsigned i;
    full = 1;                                      /* a new mode: the screen holds nothing of ours */
    if (!spread[1]) { spread_init(); pair_init(); }
    if (m == VM_TEXT) { bios_mode(0x03); mode = m; return 1; }
    if (m == VM_12) {
        bios_mode(0x12);
        for (i = 0; i < 16; i++) {                 /* attribute palette = identity: colour i is DAC i */
            r.w.ax = 0x1000; r.h.bl = (unsigned char)i; r.h.bh = (unsigned char)i; int386(0x10, &r, &r);
        }
        mode = m; return 1;
    }
    bios_mode(0x13);                               /* Mode X: 13h, unchained, 240 lines */
    outpw(SEQ, 0x0604);                            /* chain-4 off */
    outpw(SEQ, 0x0100);                            /* synchronous reset */
    outp(0x3C2, 0xE3);                             /* 25 MHz clock, 60 Hz */
    outpw(SEQ, 0x0300);                            /* restart */
    outp(CRTC, 0x11); outp(CRTC + 1, inp(CRTC + 1) & 0x7F);    /* unprotect CR0-7 */
    for (i = 0; i < sizeof crtc_x / sizeof crtc_x[0]; i++) outpw(CRTC, crtc_x[i]);
    outpw(SEQ, 0x0F02);                            /* all planes */
    for (i = 0; i < 65536U; i++) VRAM[i] = 0;
    page = PAGE_X;
    mode = m;
    return 1;
}

void vga_palette(const unsigned char *pal, int n)
{
    int i;
    outp(0x3C8, 0);
    for (i = 0; i < 3 * n; i++) outp(0x3C9, pal[i] >> 2);
}

static void retrace(void) { while (inp(STATUS) & 8) ; while (!(inp(STATUS) & 8)) ; }

void vga_show(const gfx *g)
{
    unsigned p, i, x, y;
    const unsigned char *src;
    unsigned char *dst;
    if (mode == VM_X) {                            /* into the hidden page, a plane at a time; then flip */
        for (p = 0; p < 4; p++) {
            outpw(SEQ, 0x02 | ((1 << p) << 8));
            dst = VRAM + page;
            src = g->px + p;
            for (i = 0; i < PAGE_X; i++) dst[i] = src[i * 4];
        }
        retrace();
        outpw(CRTC, 0x0C | (page & 0xFF00));
        outpw(CRTC, 0x0D | ((page & 0xFF) << 8));
        page = page ? 0 : PAGE_X;
    } else if (mode == VM_12) {
        /* what changed since the last show, as one rectangle (8-pixel groups compared as two longs), and only
           that sent -- a moved cursor or a closed menu is a small one */
        const u32 *now, *was;
        int bx0 = 80, bx1 = -1, by0 = 480, by1 = -1;
        if (!shown) { shown = (unsigned char *)malloc(640L * 480); full = 1; }
        if (full || !shown) { vga_show_rect(g, 0, 0, 639, 479); return; }
        for (y = 0; y < 480; y++) {
            now = (const u32 *)(g->px + y * 640); was = (const u32 *)(shown + y * 640);
            for (x = 0; x < 80; x++, now += 2, was += 2)
                if (now[0] != was[0] || now[1] != was[1]) {
                    if ((int)x < bx0) bx0 = (int)x;
                    if ((int)x > bx1) bx1 = (int)x;
                    if ((int)y < by0) by0 = (int)y;
                    by1 = (int)y;
                }
        }
        if (bx1 >= 0) vga_show_rect(g, bx0 * 8, by0, bx1 * 8 + 7, by1);
    }
}

/* a rectangle of the framebuffer to the screen: packed into four plane images, then each sent with one plane
   switch (port writes are what is slow). x rounded out to whole 8-pixel groups */
void vga_show_rect(const gfx *g, int x0, int y0, int x1, int y1)
{
    static unsigned char *rp = 0;                        /* the rectangle's plane bytes: 4 x up to 38 400 */
    unsigned p, y, x, n, nb, nr, i;
    u32 a;
    unsigned char *q0, *q1, *q2, *q3;
    if (mode != VM_12) { vga_show(g); return; }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > 639) x1 = 639;
    if (y1 > 479) y1 = 479;
    if (x1 < x0 || y1 < y0) return;
    if (!rp && !(rp = (unsigned char *)malloc(4L * 38400))) return;
    if (!shown && !(shown = (unsigned char *)malloc(640L * 480))) return;
    x0 >>= 3; x1 >>= 3;
    nb = (unsigned)(x1 - x0 + 1); nr = (unsigned)(y1 - y0 + 1); n = nb * nr;
    q0 = rp; q1 = rp + n; q2 = rp + 2 * n; q3 = rp + 3 * n;
    for (y = 0, i = 0; y < nr; y++) {
        const unsigned char *src = g->px + (y0 + y) * 640L + x0 * 8;
        for (x = 0; x < nb; x++, i++, src += 8) {
            a = pack8(src);
            q0[i] = (unsigned char)a; q1[i] = (unsigned char)(a >> 8); q2[i] = (unsigned char)(a >> 16); q3[i] = (unsigned char)(a >> 24);
        }
    }
    xor_c = -1;
    outpw(GC, 0x0001); outpw(GC, 0x0003); outpw(GC, 0x0005); outpw(GC, 0xFF08);
    for (p = 0; p < 4; p++) {
        unsigned char *from = rp + p * n;
        outpw(SEQ, 0x02 | ((1 << p) << 8));
        if (nb == 80) memcpy(VRAM + y0 * 80, from, n);
        else for (y = 0; y < nr; y++) memcpy(VRAM + (y0 + y) * 80 + x0, from + y * nb, nb);
    }
    for (y = 0; y < nr; y++) memcpy(shown + (y0 + y) * 640L + x0 * 8, g->px + (y0 + y) * 640L + x0 * 8, nb * 8);
    full = 0;
}
void vga_show_rows(const gfx *g, int y0, int y1) { vga_show_rect(g, 0, y0, 639, y1); }

/* move a rectangle of the screen up (dy < 0) or down by dy rows, video memory to video memory: in write mode 1
   a read loads all four planes' bytes into the latches and a write stores them, so one byte copied is eight
   pixels moved -- how a 1993 program scrolled a list. The record of what is shown moves with it */
void vga_scroll_rect(int x0, int y0, int x1, int y1, int dy)
{
    int nb, y, step = dy < 0 ? 1 : -1, first = dy < 0 ? y0 : y1, last = dy < 0 ? y1 + dy : y0 + dy;
    unsigned x;
    volatile unsigned char *v;
    unsigned char t;
    if (mode != VM_12 || !dy) return;
    x0 >>= 3; x1 >>= 3; nb = x1 - x0 + 1;
    xor_c = -1;
    outpw(SEQ, 0x0F02);                                  /* all planes */
    outpw(GC, 0x0105);                                   /* write mode 1: the latches */
    for (y = first; step > 0 ? y <= last : y >= last; y += step) {          /* row y gets row y - dy */
        v = VRAM + (y - dy) * 80 + x0;
        for (x = 0; x < (unsigned)nb; x++) { t = v[x]; (void)t; VRAM[y * 80 + x0 + x] = 0; }
    }
    outpw(GC, 0x0005);                                   /* write mode 0 again */
    if (shown)
        for (y = first; step > 0 ? y <= last : y >= last; y += step)
            memmove(shown + y * 640L + x0 * 8, shown + (y - dy) * 640L + x0 * 8, (size_t)nb * 8);
}

int vga_direct(void) { return mode == VM_12; }

/* XOR, as cursors were drawn: the graphics controller combines colour c with what the screen holds, a pixel at
   a time (the bit mask picks it; reading first loads the latches). The same line again takes it away -- so the
   picture underneath is never redrawn. Bresenham, lit `on` pixels and dark `off` (0: solid). */
void vga_xor_line(int x0, int y0, int x1, int y1, int c, int on, int off)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2, k = 0;
    volatile unsigned char *v;
    unsigned char latch;
    if (mode != VM_12) return;
    if (xor_c != c) {
        outpw(SEQ, 0x0F02);                       /* all planes */
        outpw(GC, (c << 8) | 0x00);               /* set/reset: the colour */
        outpw(GC, 0x0F01);                        /* ... on all four planes */
        outpw(GC, 0x1803);                        /* the function: XOR */
        outpw(GC, 0x0005);                        /* write mode 0 */
        xor_c = c;
    }
    for (;;) {
        if (x0 >= 0 && y0 >= 0 && x0 < 640 && y0 < 480 && (!off || k % (on + off) < on)) {
            v = VRAM + y0 * 80 + (x0 >> 3);
            outpw(GC, ((0x80 >> (x0 & 7)) << 8) | 0x08);
            latch = *v; (void)latch;
            *v = 0xFF;
        }
        k++;
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
void vga_xor_end(void)
{
    if (mode != VM_12 || xor_c < 0) return;
    outpw(GC, 0x0001); outpw(GC, 0x0003); outpw(GC, 0xFF08);
    xor_c = -1;
}

int vga_key(void)
{
    int c = getch();
    if (c == 0 || c == 0xE0) return 256 + getch();
    return c;
}
int vga_keyready(void) { return kbhit(); }
int vga_shift(void) { return (*(volatile unsigned char *)0x417L & 3) != 0; }
long vga_ticks(void) { return *(volatile unsigned long *)0x46CL; }

#else  /* the native build: no screen; STARSTER runs batch */

int vga_mode(int m) { (void)m; return 0; }
void vga_palette(const unsigned char *pal, int n) { (void)pal; (void)n; }
void vga_show(const gfx *g) { (void)g; }
int vga_key(void) { return K_ESC; }
void vga_show_rows(const gfx *g, int y0, int y1) { (void)g; (void)y0; (void)y1; }
void vga_show_rect(const gfx *g, int x0, int y0, int x1, int y1) { (void)g; (void)x0; (void)y0; (void)x1; (void)y1; }
void vga_scroll_rect(int x0, int y0, int x1, int y1, int dy) { (void)x0; (void)y0; (void)x1; (void)y1; (void)dy; }
int vga_direct(void) { return 0; }
void vga_xor_line(int x0, int y0, int x1, int y1, int c, int on, int off) { (void)x0; (void)y0; (void)x1; (void)y1; (void)c; (void)on; (void)off; }
void vga_xor_end(void) { }
int vga_keyready(void) { return 0; }
int vga_shift(void) { return 0; }
long vga_ticks(void) { return 0; }

#endif

/* Alt + a letter comes as 0 and the key's scan code: the QWERTY rows */
int alt_letter(int c)
{
    static const char *rows[3] = { "qwertyuiop", "asdfghjkl", "zxcvbnm" };
    static const int first[3] = { 16, 30, 44 };
    int r;
    if (c < 256) return 0;
    c -= 256;
    for (r = 0; r < 3; r++) if (c >= first[r] && c < first[r] + (int)strlen(rows[r])) return rows[r][c - first[r]];
    return 0;
}
