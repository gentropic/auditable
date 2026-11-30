/*
 * VIDEO.C -- StarStereo 1.9's screens, every card an 8086-era PC might have:
 *
 *   CGA       640x200, 2 colours, interlaced at B800 (the floor)
 *   Hercules  720x348, 2 colours, 4-way interlaced at B000 (no BIOS mode: the
 *             CRT controller is set by hand)
 *   EGA       640x350, 16 colours, planar at A000
 *   MCGA      640x480, 2 colours, linear at A000 (PS/2 models 25 and 30)
 *   VGA       640x480, 16 colours, planar at A000
 *   text      an IBM text screen, the net in half blocks (an MDA, or by choice)
 *
 * and beyond the IBM PC:
 *
 *   PC-98     NEC's own: 640x400 in 8 colours, a plane each for blue, red and
 *             green at A800, B000, B800, switched on through its INT 18h
 *   plain DOS any other MS-DOS machine (a Rainbow, a Tandy 2000, an Apricot):
 *             nothing touched but DOS -- the net in ASCII, printed like a
 *             teletype, the command line read a line at a time
 *
 * Which machine it is, is read from memory, never from a port: an IBM BIOS has
 * its date at F000:FFF5 ("MM/DD/YY"); a PC-98 doesn't, and keeps its keyboard
 * buffer's pointers at 0000:0524 (on an IBM PC those bytes are part of the
 * diskette parameter table, and read odd). Neither: plain DOS.
 *
 * Pixels go straight into video memory: no framebuffer (640x480 bytes would be
 * half of an 8086's memory). On the two-colour cards the paper is white,
 * everything drawn is black, and the graticule is dotted so it stays lighter
 * than the data.
 */
#include <i86.h>
#include <conio.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "video.h"

extern const unsigned char font8x8[95][8];

screen scr;
static int band_y;
static unsigned char *band_buf;
void video_band(int y0, unsigned char *buf) { band_y = y0; band_buf = buf; }

/* text and plain DOS: a virtual 640x400 drawn into 80x50 half-character cells -- one bit for each 8x8 block -- and the
   text as real characters over them, 80x25, each over 8x16. Plain DOS also keeps which cells hold measurements */
/* the text modes' picture, in character cells: 5 000 bytes, made when a text mode opens and given back when a graphics
   one does (a 128 KB PCjr has none to spare) -- the half-block bits, the data's bits, text, and the density's shade
   (0..4: shown where nothing else is) */
static unsigned char *cellmem;
#define tbits  (cellmem)
#define tdata  (cellmem + 500)
#define tch    ((char (*)[80])(cellmem + 1000))
#define tshade ((unsigned char (*)[80])(cellmem + 3000))
#define CELLMEM 5000
static const unsigned char SHADE[5] = { ' ', 176, 177, 178, 219 }, ASHADE[5] = { ' ', ':', '+', '%', '#' };
void video_shade(int row, int col, int level) { if (cellmem && row >= 0 && row < 25 && col >= 0 && col < 80) tshade[row][col] = (unsigned char)level; }
static unsigned tseg;
static int tmode;
#define CELLS (scr.mode == V_TEXT || scr.mode == V_TTY)

/* the roles' colours in the EGA/VGA default palette (0 black 1 blue 2 green 3 cyan 4 red 5 magenta 6 brown 7 light
   grey 8 dark grey 9 light blue 10 light green 11 light cyan 12 light red 13 light magenta 14 yellow 15 white) */
static const unsigned char EGA16[NCOL] = { 15, 0, 7, 4, 1, 2, 5, 1, 15, 14, 3, 9, 6, 12, 8, 14,
                                           4, 1, 2, 5, 6, 3, 6, 1, 0, 1, 2, 8, 4, 6 };
/* ... in the PC-98's eight (bits G R B: 0 black 1 blue 2 red 3 magenta 4 green 5 cyan 6 yellow 7 white; no grey, so
   the graticule is a dotted cyan, and nothing is yellow on the white paper) */
static const unsigned char C98[NCOL] = { 7, 0, 5, 2, 1, 4, 3, 1, 7, 6, 5, 1, 4, 2, 0, 6,
                                         2, 1, 4, 3, 0, 5, 0, 1, 0, 1, 4, 5, 2, 6 };
static const unsigned PLANE98[3] = { 0xA800, 0xB000, 0xB800 };   /* blue, red, green */
/* ... in a PCjr's or Tandy's four, as programmed here: 0 white paper, 1 black ink, 2 red (the data), 3 blue (lines,
   contours -- told apart by the two-colour patterns) */
static const unsigned char JR4[NCOL] = { 0, 1, 1, 2, 3, 3, 3, 3, 0, 2, 3, 3, 3, 3, 1, 2,
                                         2, 3, 1, 2, 3, 1, 2, 3, 1, 3, 3, 1, 2, 2 };
static unsigned jrseg = 0xB800;                   /* where the PCjr's 32 KB really are (B800 shows only 16 of it) */

/* ---- what machine, what card ---- */
int video_machine(void)
{
    static int m = -1;
    const char __far *date = (const char __far *)MK_FP(0xF000, 0xFFF5);
    const unsigned __far *kb = (const unsigned __far *)MK_FP(0, 0x524);
    if (m < 0) {
        if (date[2] == '/' && date[5] == '/') m = M_IBM;
        else if (!(kb[0] & 1) && !(kb[1] & 1) && kb[0] >= 0x502 && kb[0] <= 0x520 && kb[1] >= 0x502 && kb[1] <= 0x520) m = M_PC98;
        else m = M_DOS;
    }
    return m;
}
static int hercules(void)                /* a monochrome card whose status port shows the retrace: Hercules */
{
    unsigned i, a = inp(0x3BA) & 0x80, b;
    for (i = 0; i < 30000U; i++) { b = inp(0x3BA) & 0x80; if (b != a) return 1; }
    return 0;
}
int video_detect(void)
{
    union REGS r;
    if (video_machine() != M_IBM) return video_machine() == M_PC98 ? V_PC98 : V_TTY;   /* (no IBM BIOS to ask) */
    r.w.ax = 0x1A00; int86(0x10, &r, &r);                 /* VGA / MCGA: the display combination code */
    if (r.h.al == 0x1A) {
        if (r.h.bl == 7 || r.h.bl == 8) return V_VGA;
        if (r.h.bl == 0x0B || r.h.bl == 0x0C) return V_MCGA;
    }
    r.h.ah = 0x12; r.h.bl = 0x10; int86(0x10, &r, &r);   /* EGA: it answers with its memory (BL changes) */
    if (r.h.bl != 0x10) return V_EGA;
    /* no EGA or better: is it one of the machines whose own graphics beat CGA? (memory reads, and one BIOS call an
       IBM BIOS answers with BX untouched) */
    r.h.ah = 6; r.w.bx = 0; int86(0x15, &r, &r);          /* Amstrad PC1512: its ROS version (BX 0 elsewhere) */
    if (r.w.bx) return V_AMS;
    if (*(unsigned char __far *)MK_FP(0xF000, 0xFFFE) == 0xFD) return V_JR;      /* PCjr: its model byte */
    if (*(unsigned char __far *)MK_FP(0xFFFF, 0x000E) == 0xFF && *(unsigned char __far *)MK_FP(0xF000, 0xC000) == 0x21) return V_JR;   /* Tandy 1000 */
    {   const char __far *o = (const char __far *)MK_FP(0xF000, 0xC050);         /* Olivetti M24, AT&T 6300: "OLIVETTI 1984" */
        int k;
        for (k = 0; k < 8 && o[k] == "OLIVETTI"[k]; k++) ;
        if (k == 8) return V_OLI; }
    int86(0x11, &r, &r);                                  /* the equipment word: a monochrome display? */
    if (((r.w.ax >> 4) & 3) == 3) return hercules() ? V_HERC : V_TEXT;
    return V_CGA;
}

/* ---- pixels ---- */
static unsigned char __far *at(unsigned seg, unsigned off) { return (unsigned char __far *)MK_FP(seg, off); }
#define SETBIT(a, k) (a[(k) >> 3] |= (unsigned char)(1 << ((k) & 7)))

static void pset(int x, int y, int col)
{
    unsigned off;
    unsigned char m, __far *p;
    int on, k;
    if (x < 0 || y < 0 || x >= scr.w || y >= scr.h) return;
    m = (unsigned char)(0x80 >> (x & 7));
    if (scr.colour == 16) {                               /* planar: the colour through set/reset, the pixel by the mask */
        p = at(0xA000, (unsigned)y * 80 + (x >> 3));
        outpw(0x3CE, (EGA16[col] << 8) | 0x00);
        outpw(0x3CE, (m << 8) | 0x08);
        on = *(volatile unsigned char __far *)p;          /* (the read loads the latches) */
        *p = 0xFF;
        (void)on;
        return;
    }
    if (scr.mode == V_PC98) {                             /* a plane a colour bit: set or clear the pixel in each */
        if (col == C_GRID && ((x + y) & 1)) return;
        off = (unsigned)y * 80 + (x >> 3);
        for (k = 0; k < 3; k++) { p = at(PLANE98[k], off); if ((C98[col] >> k) & 1) *p |= m; else *p &= (unsigned char)~m; }
        return;
    }
    if (scr.mode == V_AMS) {                              /* Amstrad: four planes, one read back at a time (3DEh), written by mask (3DDh) */
        off = ((unsigned)(y & 1) << 13) + (unsigned)(y >> 1) * 80 + (x >> 3);
        p = at(0xB800, off);
        for (k = 0; k < 4; k++) {
            unsigned char b;
            outp(0x3DE, k); b = *(volatile unsigned char __far *)p;
            if ((EGA16[col] >> k) & 1) b |= m; else b &= (unsigned char)~m;
            outp(0x3DD, 1 << k); *p = b;
        }
        outp(0x3DD, 0x0F);
        return;
    }
    if (CELLS) {                                          /* no graticule: at 80x50 it would fill the net */
        k = (y >> 3) * 80 + (x >> 3);
        if (col == C_GRID || (col >= C_C1 && col <= C_C4)) return;   /* (and the contours: shaded instead) */
        if (col == C_BG || col == C_BARTXT) { tbits[k >> 3] &= (unsigned char)~(1 << (k & 7)); tdata[k >> 3] &= (unsigned char)~(1 << (k & 7)); return; }
        SETBIT(tbits, k);
        if (col == C_POLE || col == C_LINE || col >= C_L1) SETBIT(tdata, k);   /* a measurement (plain DOS: an o) */
        return;
    }
    /* two colours: what colour told apart, a pattern does -- tied to the position, not the line, so the contours'
       short segments keep it. The graticule lightest (a dot in three), the contour levels from dotted to thick */
    switch (col) {
    case C_GRID: if ((x + y) % 3) return; break;
    case C_C1: if ((x + y) & 1) return; break;
    case C_C2: if (((x + y) & 7) >= 5) return; break;
    case C_C4: if (y + 1 < scr.h) pset(x, y + 1, C_C3); break;   /* (thick: the next level's colour below) */
    }
    on = col == C_BG || col == C_BARTXT;                  /* white paper; ink black */
    if (scr.mode == V_JR) {                               /* PCjr / Tandy: 2 bits a pixel, an even byte and an odd byte */
        unsigned char c = JR4[col];
        off = ((unsigned)(y & 3) << 13) + (unsigned)(y >> 2) * 160 + (x >> 3) * 2;
        p = at(jrseg, off);
        if (c & 1) p[0] |= m; else p[0] &= (unsigned char)~m;
        if (c & 2) p[1] |= m; else p[1] &= (unsigned char)~m;
        return;
    }
    if (scr.mode == V_PRN) {                              /* the printer: a dot in this band, or nothing */
        if (!on && (unsigned)(y - band_y) < 8) band_buf[x] |= (unsigned char)(0x80 >> (y - band_y));
        return;
    }
    switch (scr.mode) {
    case V_CGA: off = ((unsigned)(y & 1) << 13) + (unsigned)(y >> 1) * 80 + (x >> 3); p = at(0xB800, off); break;
    case V_HERC: off = ((unsigned)(y & 3) << 13) + (unsigned)(y >> 2) * 90 + (x >> 3); p = at(0xB000, off); break;
    case V_OLI: off = ((unsigned)(y & 3) << 13) + (unsigned)(y >> 2) * 80 + (x >> 3); p = at(0xB800, off); break;
    default: off = (unsigned)y * 80 + (x >> 3); p = at(0xA000, off); break;          /* MCGA */
    }
    if (on) *p |= m; else *p &= (unsigned char)~m;
}

/* ---- modes ---- */
static void herc_graphics(int on)
{
    static const unsigned char CRTC[12] = { 0x35, 0x2D, 0x2E, 0x07, 0x5B, 0x02, 0x57, 0x57, 0x02, 0x03, 0x00, 0x00 };
    int k;
    outp(0x3BF, on ? 1 : 0);                              /* graphics allowed */
    outp(0x3B8, on ? 0x02 : 0x20);                        /* screen off while the CRTC is set */
    if (on) for (k = 0; k < 12; k++) { outp(0x3B4, k); outp(0x3B5, CRTC[k]); }
    if (on) outp(0x3B8, 0x0A);                            /* graphics, page 0, on */
}
static void bios_mode(int m) { union REGS r; r.w.ax = (unsigned)m; int86(0x10, &r, &r); }
static void pc98_call(int ah, int ch) { union REGS r; r.h.ah = (unsigned char)ah; r.h.ch = (unsigned char)ch; int86(0x18, &r, &r); }

int video_open(int mode)
{
    if (mode == V_PC98 ? video_machine() != M_PC98 : mode != V_TTY && video_machine() != M_IBM) return 0;   /* not this machine's */
    if (mode == V_TEXT || mode == V_TTY) { if (!cellmem && !(cellmem = (unsigned char *)malloc(CELLMEM))) return 0; }
    else if (cellmem) { free(cellmem); cellmem = 0; }
    scr.mode = mode; scr.colour = 2; scr.asp_num = scr.asp_den = 1;
    switch (mode) {
    case V_CGA: bios_mode(6); scr.w = 640; scr.h = 200; scr.asp_num = 12; scr.asp_den = 5; scr.name = "CGA"; break;
    case V_HERC: herc_graphics(1); scr.w = 720; scr.h = 348; scr.asp_num = 155; scr.asp_den = 100; scr.name = "Hercules"; break;
    case V_EGA: bios_mode(0x10); scr.w = 640; scr.h = 350; scr.asp_num = 48; scr.asp_den = 35; scr.colour = 16; scr.name = "EGA"; break;
    case V_MCGA: bios_mode(0x11); scr.w = 640; scr.h = 480; scr.name = "MCGA"; break;
    case V_VGA: bios_mode(0x12); scr.w = 640; scr.h = 480; scr.colour = 16; scr.name = "VGA"; break;
    case V_TEXT: {                                        /* the text mode the PC is in: 7 (monochrome) or else 80x25 colour */
        union REGS r;
        r.h.ah = 0x0F; int86(0x10, &r, &r);
        tmode = r.h.al == 7 ? 7 : 3;
        tseg = tmode == 7 ? 0xB000 : 0xB800;
        bios_mode(tmode);
        r.h.ah = 1; r.w.cx = 0x2000; int86(0x10, &r, &r);   /* no cursor: the prompt draws its own */
        scr.w = 640; scr.h = 400; scr.asp_num = 6; scr.asp_den = 5; scr.name = "text"; break;
    }
    /* 640x400 colour, graphics on, the text layer off. A pixel's shape on its monitor is unconfirmed: 1.2 as tall as
       wide if 640x400 fills a 4:3 tube */
    case V_PC98: pc98_call(0x42, 0xC0); pc98_call(0x40, 0); pc98_call(0x0D, 0); scr.w = 640; scr.h = 400; scr.asp_num = 6; scr.asp_den = 5; scr.name = "PC-98"; break;
    /* plain DOS: 80x24 characters, each 8x16 of the virtual picture; on a 4:3 screen a pixel is 1.25 as tall as wide */
    case V_TTY: scr.w = 640; scr.h = 384; scr.asp_num = 5; scr.asp_den = 4; scr.name = "plain DOS"; break;
    /* the IBM family's own: Olivetti M24 / AT&T 6300 (BIOS mode 40h, 3DEh bit 0), Amstrad PC1512 (mode 6, then all four
       planes shown), PCjr / Tandy 1000 (mode 0Ah -- a Tandy without it stays in mode 6: CGA it is then) */
    case V_OLI: bios_mode(0x40); scr.w = 640; scr.h = 400; scr.asp_num = 6; scr.asp_den = 5; scr.name = "Olivetti"; break;
    case V_AMS: bios_mode(6); outp(0x3D9, 0x0F); scr.w = 640; scr.h = 200; scr.asp_num = 12; scr.asp_den = 5; scr.name = "Amstrad"; break;
    case V_JR: {
        union REGS r;
        static const unsigned char PAL4[4] = { 15, 0, 4, 1 };   /* white, black, red, blue */
        int k;
        bios_mode(0x0A);
        if (*(unsigned char __far *)MK_FP(0x40, 0x49) != 0x0A) return video_open(V_CGA);
        for (k = 0; k < 4; k++) { r.w.ax = 0x1000; r.h.bl = (unsigned char)k; r.h.bh = PAL4[k]; int86(0x10, &r, &r); }
        jrseg = *(unsigned char __far *)MK_FP(0xF000, 0xFFFE) == 0xFD ? (unsigned)(((*(unsigned char __far *)MK_FP(0x40, 0x8A) >> 3) & 6) * 0x400) : 0xB800;
        scr.w = 640; scr.h = 200; scr.asp_num = 12; scr.asp_den = 5; scr.name = jrseg == 0xB800 ? "Tandy" : "PCjr"; break;
    }
    default: return 0;
    }
    if (scr.colour == 16) { outpw(0x3CE, 0x0F01); outpw(0x3CE, 0x0003); outpw(0x3CE, 0x0005); }   /* set/reset on, replace, mode 0 */
    video_clear();
    return 1;
}
void video_close(void)
{
    if (scr.mode == V_TTY) return;
    if (scr.mode == V_PC98) { pc98_call(0x41, 0); pc98_call(0x0C, 0); return; }   /* graphics off, the text back */
    if (scr.colour == 16) { outpw(0x3CE, 0x0001); outpw(0x3CE, 0xFF08); }
    if (scr.mode == V_OLI) outp(0x3DE, 0);                /* 640x400 off, or the next graphics mode keeps it */
    if (scr.mode == V_AMS) { outp(0x3DD, 0x0F); outp(0x3DE, 0); outp(0x3D9, 7); }
    if (scr.mode == V_HERC) { herc_graphics(0); bios_mode(7); }
    else if (scr.mode == V_TEXT) bios_mode(tmode);        /* (a mode set brings the cursor back) */
    else bios_mode(3);
}

/* a cell of the picture: text over it, else the half blocks (IBM characters), else the density's shade */
static int halves(const unsigned char *a, int r, int c)
{
    unsigned k = (unsigned)(2 * r) * 80 + c;
    return ((a[k >> 3] >> (k & 7)) & 1) | (((a[(k + 80) >> 3] >> ((k + 80) & 7)) & 1) << 1);
}
/* text mode: the cells onto the screen */
void video_flush(void)
{
    static const unsigned char HALF[4] = { ' ', 223, 220, 219 };   /* none, top, bottom, both */
    unsigned __far *v;
    int r, c;
    if (scr.mode != V_TEXT) return;
    v = (unsigned __far *)MK_FP(tseg, 0);
    for (r = 0; r < 25; r++) for (c = 0; c < 80; c++) {
        unsigned char ch = (unsigned char)tch[r][c];
        if (!ch) { ch = HALF[halves(tbits, r, c)]; if (ch == ' ') ch = SHADE[tshade[r][c]]; }
        v[r * 80 + c] = 0x0700 | ch;
    }
}
/* plain DOS: the first rows printed, in ASCII -- o a measurement, . the rim and other lines, : + % # the density */
void video_tty_show(int rows)
{
    char line[80];
    int r, c, n;
    for (r = 0; r < rows && r < 25; r++) {
        for (c = n = 0; c < 79; c++) {
            char ch = tch[r][c];
            if (!ch) ch = halves(tdata, r, c) ? 'o' : halves(tbits, r, c) ? '.' : (char)ASHADE[tshade[r][c]];
            line[c] = ch;
            if (ch != ' ') n = c + 1;
        }
        line[n] = 0;
        printf("%s\n", line);
    }
}

void video_clear(void)
{
    unsigned i, n;
    unsigned char __far *p;
    if (CELLS) { memset(cellmem, 0, CELLMEM); return; }
    if (scr.mode == V_PC98) { for (n = 0; n < 3; n++) { p = at(PLANE98[n], 0); for (i = 0; i < 32000U; i++) p[i] = 0xFF; } return; }   /* white */
    if (scr.colour == 16) {                               /* every byte of every plane: white */
        outpw(0x3CE, (15 << 8) | 0x00); outpw(0x3CE, 0xFF08);
        n = (unsigned)((long)scr.w / 8 * scr.h);
        p = at(0xA000, 0);
        for (i = 0; i < n; i++) p[i] = 0xFF;
        return;
    }
    if (scr.mode == V_JR) { p = at(jrseg, 0); for (i = 0; i < 32768U; i++) p[i] = 0; return; }   /* colour 0, the paper */
    if (scr.mode == V_AMS) outp(0x3DD, 0x0F);             /* (white into all four planes at once) */
    p = at(scr.mode == V_HERC ? 0xB000 : scr.mode == V_MCGA ? 0xA000 : 0xB800, 0);
    n = scr.mode == V_CGA || scr.mode == V_AMS ? 16384U : scr.mode == V_MCGA ? 38400U : 32768U;
    for (i = 0; i < n; i++) p[i] = 0xFF;
}
void video_fill(int x0, int y0, int x1, int y1, int col)
{
    int x, y;
    if (scr.mode == V_PRN) {                              /* only this band's rows; and paper needs no painting */
        if (col == C_BG) return;
        if (y0 < band_y) y0 = band_y;
        if (y1 > band_y + 7) y1 = band_y + 7;
    }
    if (CELLS && col >= C_C1 && col <= C_C4) {           /* a legend swatch: its shade, on its text's row */
        int r = y0 >> 4, c;
        for (c = x0 >> 3; c <= x1 >> 3 && c < 80; c++) if (r >= 0 && r < 25 && c >= 0) tch[r][c] = (char)(scr.mode == V_TTY ? ASHADE : SHADE)[col - C_C1 + 1];
        return;
    }
    if (CELLS && col == C_BG) {                          /* paper over text: the characters go too */
        int r, c;
        for (r = y0 >> 4; r <= y1 >> 4 && r < 25; r++) for (c = x0 >> 3; c <= x1 >> 3 && c < 80; c++) tch[r][c] = 0;
    }
    for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) pset(x, y, col);
}
void video_text(int x, int y, const char *s, int col)
{
    int i, r, b, ch;
    unsigned char bits;
    if (CELLS) {                                          /* real characters: the cell under the text's middle */
        int row = y >> 4, c0 = x >> 3;
        (void)col;
        if (row < 0 || row > 24) return;
        for (i = 0; s[i] && c0 + i < 80; i++) if (c0 + i >= 0) tch[row][c0 + i] = s[i];
        return;
    }
    for (i = 0; s[i]; i++) {
        ch = (unsigned char)s[i];
        if (ch < 32 || ch > 126) ch = '?';
        if (scr.mode == V_PRN && (y + 8 <= band_y || y >= band_y + 8)) return;
        for (r = 0; r < 8; r++) {
            bits = font8x8[ch - 32][r];
            for (b = 0; bits; b++, bits >>= 1) if (bits & 1) pset(x + i * 8 + b, y + r, col);
        }
    }
}

/* ---- the engine's canvas ---- */
static void line_(int x0, int y0, int x1, int y1, int col, int on, int off)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2, k = 0;
    if (scr.mode == V_PRN && ((y0 < band_y && y1 < band_y) || (y0 >= band_y + 8 && y1 >= band_y + 8))) return;   /* not in this band */
    for (;;) {
        if (!off || k % (on + off) < on) pset(x0, y0, col);
        k++;
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void cv_line(canvas *c, int x0, int y0, int x1, int y1, int col) { (void)c; line_(x0, y0, x1, y1, col, 1, 0); }
static void cv_dline(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off) { (void)c; line_(x0, y0, x1, y1, col, on, off); }
/* a circle on the net is an ellipse in pixels where they aren't square (rx = r, ry = r * den / num). A big one (the
   rim) as 180 chords through the engine's own CORDIC -- exact, and no products past 32 bits; a small one (a line's
   marker) by testing the pixels round it */
static void cv_circle(canvas *c, int xc, int yc, int r, int col)
{
    long ry = (long)r * scr.asp_den / scr.asp_num;
    (void)c;
    if (ry < 1) ry = 1;
    if (r > 8) {
        int k, x0 = xc + r, y0 = yc, x1, y1;
        s32 co, si;
        for (k = 2; k <= 360; k += 2) {
            cordic_rot((s32)k << 16, &co, &si);
            x1 = xc + (int)mulsh(co, r, 30); y1 = yc - (int)mulsh(si, (s32)ry, 30);
            line_(x0, y0, x1, y1, col, 1, 0);
            x0 = x1; y0 = y1;
        }
    } else {
        int x, y;
        long rr = (long)r * r * 4, q;
        for (y = -(int)ry - 1; y <= (int)ry + 1; y++) for (x = -r - 1; x <= r + 1; x++) {
            /* on the ring: between (r-1/2) and (r+1/2), with y scaled back to square */
            q = 4L * x * x + 4L * y * y * scr.asp_num * scr.asp_num / ((long)scr.asp_den * scr.asp_den);
            if (q >= rr - 4L * r + 1 && q <= rr + 4L * r + 1) pset(xc + x, yc + y, col);
        }
    }
}
static void cv_fill(canvas *c, int x0, int y0, int x1, int y1, int col) { (void)c; video_fill(x0, y0, x1, y1, col); }
static void cv_rect(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    (void)c; line_(x0, y0, x1, y0, col, 1, 0); line_(x1, y0, x1, y1, col, 1, 0); line_(x1, y1, x0, y1, col, 1, 0); line_(x0, y1, x0, y0, col, 1, 0);
}
static void cv_text(canvas *c, int x, int y, const char *s, int col, int tall) { (void)c; (void)tall; video_text(x, y, s, col); }

void video_canvas(canvas *c)
{
    c->ctx = 0; c->u = 1; c->mini = 0; c->tall = 0; c->lh = CELLS ? 16 : 9; c->cw = 8; c->north_dy = CELLS ? 16 : 11; c->ry = 0;
    c->line = cv_line; c->dline = cv_dline; c->circle = cv_circle; c->fill = cv_fill; c->rect = cv_rect; c->text = cv_text; c->twidth = 0; c->lineq = 0;
    c->clip = 0;                                          /* the engine cuts the contours at the rim itself */
    c->poly = 0;
}
