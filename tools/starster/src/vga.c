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
        /* planar: bit p of each colour goes to plane p. Two ways, by how much changed since the last show:
           a little (a moved cursor, a menu): only the 8-pixel groups that differ, each written to its four
           planes; a lot: everything packed into four plane images first, then sent with one plane switch each
           (switching planes is a port write, and port writes are what is slow) */
        static unsigned char *planes = 0;                 /* 4 x 38 400 */
        unsigned char pb[4];
        const u32 *now, *was;
        long changed = 0;
        if (!shown) { shown = (unsigned char *)malloc(640L * 480); full = 1; }
        if (!planes) planes = (unsigned char *)malloc(4L * 38400);
        if (!full && shown)
            for (i = 0; i < 38400U; i++) {
                now = (const u32 *)(g->px + i * 8); was = (const u32 *)(shown + i * 8);
                if ((now[0] != was[0] || now[1] != was[1]) && ++changed > 1500) break;   /* enough: it's a full repaint */
            }
        xor_c = -1;
        outpw(GC, 0x0001); outpw(GC, 0x0003); outpw(GC, 0x0005); outpw(GC, 0xFF08);
        for (y = 0; y < 480; y++) {
            src = g->px + y * 640;
            for (x = 0; x < 80; x++) {
                if (!full && shown && changed <= 1500) {
                    now = (const u32 *)(src + x * 8); was = (const u32 *)(shown + y * 640 + x * 8);
                    if (now[0] == was[0] && now[1] == was[1]) continue;
                }
                {   u32 a = pack8(src + x * 8);
                    pb[0] = (unsigned char)a; pb[1] = (unsigned char)(a >> 8); pb[2] = (unsigned char)(a >> 16); pb[3] = (unsigned char)(a >> 24); }
                if (planes && (full || changed > 1500)) {
                    i = y * 80 + x;
                    planes[i] = pb[0]; planes[38400U + i] = pb[1]; planes[76800U + i] = pb[2]; planes[115200U + i] = pb[3];
                } else {
                    dst = VRAM + y * 80 + x;
                    for (p = 0; p < 4; p++) { outpw(SEQ, 0x02 | ((1 << p) << 8)); *dst = pb[p]; }
                    if (shown) memcpy(shown + y * 640 + x * 8, src + x * 8, 8);    /* what the screen holds now */
                }
            }
        }
        if (planes && (full || changed > 1500))
            for (p = 0; p < 4; p++) { outpw(SEQ, 0x02 | ((1 << p) << 8)); memcpy(VRAM, planes + p * 38400U, 38400U); }
        if (shown && (full || changed > 1500)) memcpy(shown, g->px, 640L * 480);
        full = 0;
    }
}

/* only these rows, plane by plane (four port writes): the status line under a moving cursor */
void vga_show_rows(const gfx *g, int y0, int y1)
{
    static unsigned char *rp = 0;                        /* the rows' plane bytes: 4 x up to 480 x 80 */
    unsigned p, y, x, n;
    u32 a;
    if (mode != VM_12) { vga_show(g); return; }
    if (y0 < 0) y0 = 0;
    if (y1 > 479) y1 = 479;
    if (!rp && !(rp = (unsigned char *)malloc(4L * 38400))) return;
    n = (unsigned)(y1 - y0 + 1) * 80;
    for (y = (unsigned)y0; y <= (unsigned)y1; y++)
        for (x = 0; x < 80; x++) {
            unsigned i = (y - y0) * 80 + x;
            a = pack8(g->px + y * 640 + x * 8);
            rp[i] = (unsigned char)a; rp[n + i] = (unsigned char)(a >> 8); rp[2 * n + i] = (unsigned char)(a >> 16); rp[3 * n + i] = (unsigned char)(a >> 24);
        }
    xor_c = -1;
    outpw(GC, 0x0001); outpw(GC, 0x0003); outpw(GC, 0x0005); outpw(GC, 0xFF08);
    for (p = 0; p < 4; p++) { outpw(SEQ, 0x02 | ((1 << p) << 8)); memcpy(VRAM + y0 * 80, rp + p * n, n); }
    if (shown) memcpy(shown + y0 * 640L, g->px + y0 * 640L, (size_t)(y1 - y0 + 1) * 640);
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
