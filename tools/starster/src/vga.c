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
    unsigned p, i, x, y, b, k;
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
                if (now[0] != was[0] || now[1] != was[1]) changed++;
            }
        outpw(GC, 0x0001); outpw(GC, 0x0003); outpw(GC, 0x0005); outpw(GC, 0xFF08);
        for (y = 0; y < 480; y++) {
            src = g->px + y * 640;
            for (x = 0; x < 80; x++) {
                if (!full && shown && changed <= 1500) {
                    now = (const u32 *)(src + x * 8); was = (const u32 *)(shown + y * 640 + x * 8);
                    if (now[0] == was[0] && now[1] == was[1]) continue;
                }
                pb[0] = pb[1] = pb[2] = pb[3] = 0;
                for (k = 0; k < 8; k++) {
                    b = src[x * 8 + k];
                    if (b & 1) pb[0] |= 0x80 >> k;
                    if (b & 2) pb[1] |= 0x80 >> k;
                    if (b & 4) pb[2] |= 0x80 >> k;
                    if (b & 8) pb[3] |= 0x80 >> k;
                }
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
