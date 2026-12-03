/*
 * EXPORT.C -- the net as a figure file, four ways, each a canvas over the same
 * net_figure() that draws the window: the engine draws, these only write.
 *
 *   EPS     Encapsulated PostScript 3.0 (1992) -- how a figure went to a journal
 *   PDF     PDF 1.0 (June 1993) -- one page, Helvetica, written by hand
 *   DXF     AutoCAD R12 (1992) DXF -- one CAD layer per element (GRATICULE,
 *           POLES, CONTOUR_1 ...), millimetres
 *   HP-GL   the pen plotter's language (1977) -- one pen per colour
 *   WMF     a Windows metafile (3.0, 1990), placeable -- what a word processor
 *           takes as a picture (in an RTF report: \wmetafile8), what the
 *           clipboard carries. Written as bytes, without GDI: so DOS writes it too
 *
 * Every coordinate is an integer in the format's own fine unit (0.1 pt, 0.01
 * mm, the plotter's 0.025 mm): no floating point here either. Contours are cut
 * at the rim by the engine (these canvases have no clip).
 *
 * One source, two builds. Linked into STAR30 and STAR93 (net_export, below,
 * writing through stdio); and compiled with EXPORT_MODULE as one of
 * StarStereo 1.9's modules (field/modapi.h), where there is no C library: so
 * the numbers are formatted here (fmt, not sprintf) and the file is reached
 * through two hooks (out, tell) -- the same bytes either way. And the PDF is
 * written straight through, its content stream's length an object of its own
 * after it (PDF 1.0 allows that), so nothing is held in memory.
 */
#include <stdarg.h>
#ifdef EXPORT_MODULE
#include "net.h"
#include "export.h"
#include "modapi.h"
#else
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "data.h"
#include "export.h"
#include "fileio.h"
#include "deflate.h"
#endif

/* which program made the file (an EPS's Creator, an archival PDF's metadata) */
#ifdef STAR_WIDE
#define PRODUCT "StarStereo 93"
#elif defined(EXPORT_MODULE)
#define PRODUCT "StarStereo 1.9"
#else
#define PRODUCT "StarStereo 3.0"
#endif

/* the paper palette (as the screens'), by role */
static const unsigned char RGB[NCOL][3] = {
    { 255, 255, 255 }, { 0, 0, 0 }, { 190, 190, 190 }, { 200, 0, 0 }, { 0, 70, 200 }, { 0, 130, 60 }, { 150, 0, 150 }, { 0, 0, 128 },
    { 255, 255, 255 }, { 255, 255, 0 }, { 0, 160, 160 }, { 0, 120, 200 }, { 230, 130, 0 }, { 200, 0, 0 }, { 110, 110, 110 }, { 0, 0, 160 },
    /* the layers' */ { 200, 0, 0 }, { 0, 70, 200 }, { 0, 130, 60 }, { 150, 0, 150 }, { 230, 130, 0 }, { 0, 160, 160 }, { 140, 80, 20 }, { 0, 0, 128 },
    /* the kinematic analysis' */ { 0, 0, 0 }, { 0, 70, 200 }, { 0, 130, 60 }, { 110, 110, 110 }, { 200, 0, 0 }, { 230, 130, 0 } };
/* DXF: a layer per role, coloured with the nearest of AutoCAD's colour index */
static const char *const LAYER[NCOL] = { "BACKGROUND", "NET", "GRATICULE", "POLES", "LINES", "GREAT_CIRCLES", "EIGENVECTORS", "BAR",
    "BAR_TEXT", "KEY", "CONTOUR_1", "CONTOUR_2", "CONTOUR_3", "CONTOUR_4", "NOTES", "HIGHLIGHT",
    "DATA_1", "DATA_2", "DATA_3", "DATA_4", "DATA_5", "DATA_6", "DATA_7", "DATA_8",
    "SLOPE_FACE", "FRICTION", "DAYLIGHT", "LATERAL_LIMITS", "CRITICAL", "CRITICAL_SECONDARY" };
static const int ACI[NCOL] = { 7, 7, 8, 1, 5, 3, 6, 5, 7, 2, 4, 150, 30, 1, 8, 5, 1, 5, 3, 6, 30, 4, 34, 170, 7, 5, 3, 8, 1, 30 };
/* HP-GL: a pen per role (1 black, 2 red, 3 green, 4 blue, 5 cyan, 6 magenta, 7 orange, 8 grey) */
static const int PEN[NCOL] = { 1, 1, 8, 2, 4, 3, 6, 4, 1, 7, 5, 4, 7, 2, 8, 4, 2, 4, 3, 6, 7, 5, 8, 1, 1, 4, 3, 8, 2, 7 };

typedef struct vx vx;
#define FLUSH_FILL(v) if ((v)->pend || (v)->spend) fill_flush(v); else (void)0
struct vx {
    int fmt;
    int pend;                        /* PDF, EPS: a fill's path open, its pieces gathered (fill_flush) */
    int spend, sn;                   /* ... a line's path open, its points so far; */
    long sx, sy;                     /* ... and where it ends: a line from there, the same colour, goes on with it */
    long H;                          /* the figure's height: the formats count y upwards */
    int col, th;                     /* the colour now set; the text's height */
    long len;                        /* PDF: the content stream's length, as it goes */
    int instream;
#ifdef EXPORT_MODULE
    long off[7];                     /* PDF: where each object starts */
#else
    long off[12 + 5 * EXP_NFONT + 2 + 32], W;   /* PDF: where each object starts (an embedded font: five; the invisible one:
                                                  two, and a glyph procedure for each of its widths); the page's width */
#endif
#ifndef EXPORT_MODULE
    unsigned char used[16];          /* WMF: the object table's slots taken (Windows gives a new object the lowest free) */
    int nobj, pen, pw;               /* ... the most slots ever taken; the pen's slot; its width */
    long words, maxrec;              /* ... the metafile's size so far, its largest record (in 16-bit words) */
    void *real;                      /* PDF: the file, while the page's stream goes to a scratch one (0: straight through) */
    int fstate[EXP_NFONT];           /* the fonts for what Helvetica hasn't (exp_font): 0 not tried, 1 open, -1 none */
    ttf font[EXP_NFONT];
    int fused[EXP_NFONT];            /* ... embedded in this figure (PDF) */
    int ninv;                        /* PDF: letters drawn as outlines, their text kept invisible on top: the Type 3 font's */
    unsigned long inv_cp[256];       /* ... codes (1 up), each code's character */
    short inv_w[256];                /* ... and width (in the font's thousandths: the outline's advance) */
    int pdfa;                        /* an archival PDF (PDF/A-3B): every letter from an embedded font, the data inside */
    unsigned char *attach, *icc;     /* ... the data (CSV) it was drawn from, and the sRGB profile */
    unsigned long nattach;
    long nicc;
    char title[200];
    defl *z;                         /* PDF: the page's stream going through deflate (FlateDecode), while it is written */
    void (*zout)(vx *v, const char *s, unsigned n);   /* ... the file's own out, meanwhile */
    int zip;                         /* ... and it was: the stream's /Filter, PDF 1.2 */
#endif
    void (*out)(vx *v, const char *s, unsigned n);   /* the file: written to ... */
    long (*tell)(vx *v);                              /* ... and where it is */
    void *f;
};

#ifdef EXPORT_MODULE
#define ZON(v) 0                         /* (1.9's module: no deflate -- its PDF as it always was) */
#else
#define ZON(v) ((v)->z != 0)             /* the stream compressed: its length counted as it comes out (z_sink), not here */
/* the page's stream through deflate (core/deflate.c): z_new before the PDF's head is written (no memory: the stream
   plain, as before), z_on where the stream starts, z_end where it ends */
static void z_sink(void *ctx, const unsigned char *p, unsigned n) { vx *v = (vx *)ctx; v->zout(v, (const char *)p, n); v->len += (long)n; }
static void z_out(vx *v, const char *s, unsigned n) { defl_write(v->z, (const unsigned char *)s, n); }
static void z_new(vx *v) { v->z = defl_new(z_sink, v); v->zip = v->z != 0; }
static void z_on(vx *v) { if (v->z) { v->zout = v->out; v->out = z_out; } }
static void z_end(vx *v) { if (v->z) { defl_end(v->z); v->z = 0; v->out = v->zout; } }
#endif

/* ---- numbers as text, without the C library: %d %ld %u %s %c %%, a width, 0 to pad with zeros ---- */
static char *num(char *o, long x, int width, int zero)
{
    char d[12];
    int k = 0, neg = x < 0;
    unsigned long u = neg ? 0UL - (unsigned long)x : (unsigned long)x;
    do { d[k++] = (char)('0' + (int)(u % 10)); u /= 10; } while (u);
    if (neg) width--;
    if (neg && zero) *o++ = '-';
    for (; width > k; width--) *o++ = zero ? '0' : ' ';
    if (neg && !zero) *o++ = '-';
    while (k) *o++ = d[--k];
    return o;
}
static unsigned fmt(char *out, const char *f, va_list ap)
{
    char *o = out;
    const char *s;
    int width, zero, lng;
    for (; *f; f++) {
        if (*f != '%') { *o++ = *f; continue; }
        f++;
        zero = *f == '0'; width = 0; lng = 0;
        while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        if (*f == 'l') { lng = 1; f++; }
        switch (*f) {
        case 'd': o = num(o, lng ? va_arg(ap, long) : (long)va_arg(ap, int), width, zero); break;
        case 'u': o = num(o, lng ? (long)va_arg(ap, unsigned long) : (long)va_arg(ap, unsigned), width, zero); break;
        case 's': for (s = va_arg(ap, const char *); *s; s++) *o++ = *s; break;
        case 'c': *o++ = (char)va_arg(ap, int); break;
        case '%': *o++ = '%'; break;
        default: *o++ = *f; break;
        }
    }
    *o = 0;
    return (unsigned)(o - out);
}
static void put(vx *v, const char *f, ...)
{
    static char t[300];                  /* (static, not on the stack: it is the core's, and shallow on an 8086) */
    unsigned n;
    va_list ap;
    va_start(ap, f);
    n = fmt(t, f, ap);
    va_end(ap);
    v->out(v, t, n);
    if (v->instream && !ZON(v)) v->len += n;
}
/* "1.000" from 0..255, "12.34" from 1234 hundredths (signed): numbers as text without floating point */
static void sput(char *s, const char *f, ...) { va_list ap; va_start(ap, f); fmt(s, f, ap); va_end(ap); }
static void unit3(char *s, int c) { long m = (long)c * 1000 / 255; sput(s, "%ld.%03ld", m / 1000, m % 1000); }
static void cent(char *s, long x) { sput(s, "%s%ld.%02ld", x < 0 ? "-" : "", (x < 0 ? -x : x) / 100, (x < 0 ? -x : x) % 100); }
#ifndef EXPORT_MODULE
/* ---- WMF: little-endian 16-bit words; a record is its size (a 32-bit count of words, itself included), its
   function, its parameters ---- */
static void wb16(vx *v, long x) { char b[2]; b[0] = (char)(x & 255); b[1] = (char)((x >> 8) & 255); v->out(v, b, 2); v->words++; }
static void wrec(vx *v, unsigned fn, long n)            /* a record's head: n words of parameters to follow */
{
    long size = n + 3;
    wb16(v, size & 0xFFFFL); wb16(v, size >> 16); wb16(v, (long)fn);
    if (size > v->maxrec) v->maxrec = size;
}
static int wobj(vx *v) { int k; for (k = 0; k < 15 && v->used[k]; k++) ; v->used[k] = 1; if (k + 1 > v->nobj) v->nobj = k + 1; return k; }
static void wsel(vx *v, int k) { wrec(v, 0x012D, 1); wb16(v, k); }                      /* SELECTOBJECT */
static void wdel(vx *v, int k) { wrec(v, 0x01F0, 1); wb16(v, k); v->used[k] = 0; }      /* DELETEOBJECT */
static void wrgb(vx *v, int col) { wb16(v, RGB[col][0] | (long)RGB[col][1] << 8); wb16(v, RGB[col][2]); }   /* a COLORREF */
static int wbrush(vx *v, int col)                       /* CREATEBRUSHINDIRECT: solid, in col (its slot) */
{
    int k = wobj(v);
    wrec(v, 0x02FC, 4); wb16(v, 0); wrgb(v, col); wb16(v, 0);
    return k;
}
static void wxy(vx *v, long x, long y) { wb16(v, y); wb16(v, x); }   /* (the records with a point take it y first) */
#endif
/* PDF, EPS: polygons of one colour one after another (a filled contour band, in squares or triangles) go out as one
   path, filled once, so that a reader smoothing its edges smooths the band's, not every piece's -- no hairline seams
   between them. Anything else drawn closes it first */
static void fill_flush(vx *v)
{
    if (v->spend) { v->spend = 0; put(v, v->fmt == EXP_EPS ? "stroke\n" : "S\n"); }
    if (!v->pend) return;
    v->pend = 0;
    put(v, v->fmt == EXP_EPS ? "fill\n" : "f\n");
}
static void colour(vx *v, int col)
{
    char r[8], g[8], b[8];
    if (v->pend || v->spend) fill_flush(v);             /* (a gathered fill, or a line, closed before anything else) */
    if (v->col == col) return;
    v->col = col;
#ifndef EXPORT_MODULE
    if (v->fmt == EXP_WMF) {                             /* a new pen, chosen; the old one deleted; the text's colour */
        int k = wobj(v);
        wrec(v, 0x02FA, 5); wb16(v, 0); wb16(v, v->pw); wb16(v, 0); wrgb(v, col);
        wsel(v, k);
        if (v->pen >= 0) wdel(v, v->pen);
        v->pen = k;
        wrec(v, 0x0209, 2); wrgb(v, col);                /* SETTEXTCOLOR */
        return;
    }
#endif
    if (v->fmt == EXP_HPGL) { put(v, "SP%d;", PEN[col]); return; }
    if (v->fmt == EXP_DXF) return;                       /* (DXF: the layer carries it) */
    unit3(r, RGB[col][0]); unit3(g, RGB[col][1]); unit3(b, RGB[col][2]);
    if (v->fmt == EXP_EPS) put(v, "%s %s %s setrgbcolor\n", r, g, b);
    else put(v, "%s %s %s RG %s %s %s rg\n", r, g, b, r, g, b);
}
/* a string for PostScript / PDF: ( ) \ escaped; else as it is */
#ifdef EXPORT_MODULE                                    /* (STAR19's: a label's bytes in a string; the others: w_str) */
static void str(vx *v, const char *s)
{
    static char t[200];
    char *o = t;
    for (; *s && o < t + sizeof t - 3; s++) { if (*s == '(' || *s == ')' || *s == '\\') *o++ = '\\'; *o++ = *s; }
    *o = 0;
    put(v, "(%s)", t);
}
#endif
static u32 isq(u32 x) { u32 r = 0, b = 1UL << 30; while (b > x) b >>= 2; while (b) { if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }

/* ---- the drawing, in the format's own words ---- */
static void w_line(vx *v, int x0, int y0, int x1, int y1, int col)
{
    long Y0 = v->H - y0, Y1 = v->H - y1;
    char a[16], b[16], d[16], e[16];
    if (v->fmt == EXP_EPS || v->fmt == EXP_PDF) {        /* a line from where the last ended, the same colour: the same path
                                                            (a contour, a great circle: one stroke, its joins round) */
        if (v->spend && v->col == col && v->sx == x0 && v->sy == Y0 && v->sn < 400) {
            put(v, v->fmt == EXP_EPS ? "%d %ld lineto\n" : "%d %ld l\n", x1, Y1);
            v->sn++;
        } else {                                         /* (400 points a path at most: PostScript level 1's limit is 1500) */
            colour(v, col);
            if (v->spend) fill_flush(v);
            put(v, v->fmt == EXP_EPS ? "newpath %d %ld moveto %d %ld lineto\n" : "%d %ld m %d %ld l\n", x0, Y0, x1, Y1);
            v->spend = 1; v->sn = 1;
        }
        v->sx = x1; v->sy = Y1;
        return;
    }
    colour(v, col);
    switch (v->fmt) {
    case EXP_HPGL: put(v, "PU%d,%ld;PD%d,%ld;\n", x0, Y0, x1, Y1); break;
#ifndef EXPORT_MODULE
    case EXP_WMF: wrec(v, 0x0214, 2); wxy(v, x0, y0); wrec(v, 0x0213, 2); wxy(v, x1, y1); break;   /* MOVETO, LINETO */
#endif
    case EXP_DXF:
        cent(a, x0); cent(b, Y0); cent(d, x1); cent(e, Y1);
        put(v, "0\nLINE\n8\n%s\n10\n%s\n20\n%s\n30\n0.0\n11\n%s\n21\n%s\n31\n0.0\n", LAYER[col], a, b, d, e);
        break;
    }
}
static void w_dline(vx *v, int x0, int y0, int x1, int y1, int col, int on, int off)
{
    long dx = x1 - x0, dy = y1 - y0, len = (long)isq((u32)(dx * dx + dy * dy)), t, t1;
    if (len == 0 || on + off <= 0) { w_line(v, x0, y0, x1, y1, col); return; }
    for (t = 0; t < len; t += on + off) {
        t1 = t + on; if (t1 > len) t1 = len;
        w_line(v, (int)(x0 + dx * t / len), (int)(y0 + dy * t / len), (int)(x0 + dx * t1 / len), (int)(y0 + dy * t1 / len), col);
    }
}
static void w_circle(vx *v, int x, int y, int r, int col)
{
    long Y = v->H - y, k = (long)r * 5523 / 10000;         /* PDF: four Bezier quarters, kappa 0.5523 */
    char a[16], b[16], d[16];
    colour(v, col);
    switch (v->fmt) {
    case EXP_EPS: put(v, "newpath %d %ld %d 0 360 arc stroke\n", x, Y, r); break;
    case EXP_PDF:
        put(v, "%ld %ld m %ld %ld %ld %ld %ld %ld c ", (long)x + r, Y, (long)x + r, Y + k, x + k, Y + r, (long)x, Y + r);
        put(v, "%ld %ld %ld %ld %ld %ld c ", x - k, Y + r, (long)x - r, Y + k, (long)x - r, Y);
        put(v, "%ld %ld %ld %ld %ld %ld c ", (long)x - r, Y - k, x - k, Y - r, (long)x, Y - r);
        put(v, "%ld %ld %ld %ld %ld %ld c S\n", x + k, Y - r, (long)x + r, Y - k, (long)x + r, Y);
        break;
    case EXP_HPGL: put(v, "PU%d,%ld;CI%d;\n", x, Y, r); break;
#ifndef EXPORT_MODULE
    case EXP_WMF: wrec(v, 0x0418, 4); wb16(v, (long)y + r); wb16(v, (long)x + r); wb16(v, (long)y - r); wb16(v, (long)x - r); break;   /* ELLIPSE (the null brush in: hollow) */
#endif
    case EXP_DXF:
        cent(a, x); cent(b, Y); cent(d, r);
        put(v, "0\nCIRCLE\n8\n%s\n10\n%s\n20\n%s\n30\n0.0\n40\n%s\n", LAYER[col], a, b, d);
        break;
    }
}
static void w_fill(vx *v, int x0, int y0, int x1, int y1, int col)
{
    long Y0 = v->H - y1 - 1, Y1 = v->H - y0, w = x1 - x0 + 1, h = Y1 - Y0;
    char a[16], b[16], d[16], e[16];
    colour(v, col);
    switch (v->fmt) {
    case EXP_EPS: put(v, "%d %ld %ld %ld rectfill\n", x0, Y0, w, h); break;
#ifndef EXPORT_MODULE
    case EXP_WMF: {                                     /* RECTANGLE with a brush of the colour (its right and bottom edges left out: +1) */
        int k = wbrush(v, col);
        wsel(v, k);
        wrec(v, 0x041B, 4); wb16(v, (long)y1 + 1); wb16(v, (long)x1 + 1); wb16(v, y0); wb16(v, x0);
        wsel(v, 0); wdel(v, k);
        break;
    }
#endif
    case EXP_PDF: put(v, "%d %ld %ld %ld re f\n", x0, Y0, w, h); break;
    case EXP_HPGL: {                                    /* plain HP-GL has no fill: strokes across, a pen apart */
        long y;
        for (y = Y0; y <= Y1; y += 8) put(v, "PU%d,%ld;PD%ld,%ld;", x0, y, (long)x1 + 1, y);
        put(v, "\n");
        break;
    }
    case EXP_DXF:                                       /* SOLID: corners 1 2 4 3 (AutoCAD's order) */
        cent(a, x0); cent(b, Y0); cent(d, (long)x1 + 1); cent(e, Y1);
        put(v, "0\nSOLID\n8\n%s\n10\n%s\n20\n%s\n30\n0.0\n11\n%s\n21\n%s\n31\n0.0\n12\n%s\n22\n%s\n32\n0.0\n13\n%s\n23\n%s\n33\n0.0\n",
            LAYER[col], a, b, d, b, a, e, d, e);
        break;
    }
}
static void w_rect(vx *v, int x0, int y0, int x1, int y1, int col)
{
    w_line(v, x0, y0, x1, y0, col); w_line(v, x1, y0, x1, y1, col);
    w_line(v, x1, y1, x0, y1, col); w_line(v, x0, y1, x0, y0, col);
}
#ifndef EXPORT_MODULE
/* Helvetica's widths, space to tilde, in thousandths of the em (its AFM, WinAnsi: ' is quotesingle, ` is grave) */
static const short HELV[95] = {
    278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278,   /*   ! " # $ % & ' ( ) * + , - . / */
    556, 556, 556, 556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556,   /* 0 .. 9 : ; < = > ? */
    1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778,  /* @ A .. O */
    667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556,   /* P .. Z [ \ ] ^ _ */
    333, 556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556,   /* ` a .. o */
    556, 556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334, 260, 334, 584        /* p .. z { | } ~ */
};
/* ... and the rest of WinAnsi (Windows' code page 1252), 0x80 to 0xFF: its AFM's widths -- an accented letter is
   its letter's (0: no character there) */
static const short HELV2[128] = {
    556, 0, 222, 556, 333, 1000, 556, 556, 333, 1000, 667, 333, 1000, 0, 611, 0,           /* € ‚ ƒ „ … † ‡ ˆ ‰ Š ‹ Œ Ž */
    0, 222, 222, 333, 333, 350, 556, 1000, 333, 1000, 500, 333, 944, 0, 500, 667,          /* ‘ ’ “ ” • – — ˜ ™ š › œ ž Ÿ */
    278, 333, 556, 556, 556, 556, 260, 556, 333, 737, 370, 556, 584, 333, 737, 333,        /* nbsp ¡ ¢ £ ¤ ¥ ¦ § ¨ © ª « ¬ shy ® ¯ */
    400, 584, 333, 333, 333, 556, 537, 278, 333, 333, 365, 556, 834, 834, 834, 611,        /* ° ± ² ³ ´ µ ¶ · ¸ ¹ º » ¼ ½ ¾ ¿ */
    667, 667, 667, 667, 667, 667, 1000, 722, 667, 667, 667, 667, 278, 278, 278, 278,      /* À .. Å Æ Ç È .. Ë Ì .. Ï */
    722, 722, 778, 778, 778, 778, 778, 584, 778, 722, 722, 722, 722, 667, 667, 611,        /* Ð Ñ Ò .. Ö × Ø Ù .. Ü Ý Þ ß */
    556, 556, 556, 556, 556, 556, 889, 500, 556, 556, 556, 556, 278, 278, 278, 278,        /* à .. å æ ç è .. ë ì .. ï */
    556, 556, 556, 556, 556, 556, 556, 584, 611, 556, 556, 556, 556, 500, 556, 500         /* ð ñ ò .. ö ÷ ø ù .. ü ý þ ÿ */
};
static long helv_w(unsigned c) { return c >= 32 && c < 127 ? HELV[c - 32] : c >= 128 && HELV2[c - 128] ? HELV2[c - 128] : 556; }
/* each character's advance in Arial (= Helvetica) of em th, the rounding carried along; their sum (s: WinAnsi) */
long helv_advances(const char *s, int th, int *dx)
{
    long at = 0, was = 0;
    for (; *s; s++) {
        at += helv_w((unsigned char)*s) * th;
        if (dx) *dx++ = (int)((at + 500) / 1000 - was);
        was = (at + 500) / 1000;
    }
    return was;
}

/* ---- a label as each format's text. A label is UTF-8 when all of it is (a file's, or typed on NT); else its bytes
   are as they were typed -- in STAR93, Windows' code page 1252; in the DOS editions, the DOS one, passed on as ever.
   Each format then gets what it can carry: PDF WinAnsi, EPS ISO Latin-1, a WMF code page 1252, DXF ASCII with
   AutoCAD's \U+XXXX for the rest, HP-GL ASCII (an accent dropped: the plotter's own letters). What a format can't
   carry is a ? ---- */
static const unsigned short CP1252[32] = {      /* 0x80 .. 0x9F of code page 1252, as Unicode (0: none) */
    0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
    0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178 };
static int u8_len(const unsigned char *s, unsigned long *cp)    /* one UTF-8 character: its length (0: not UTF-8 there) */
{
    int n, k;
    unsigned long c;
    if (s[0] < 0x80) { *cp = s[0]; return 1; }
    n = s[0] >= 0xF0 && s[0] <= 0xF4 ? 4 : s[0] >= 0xE0 && s[0] < 0xF0 ? 3 : s[0] >= 0xC2 && s[0] < 0xE0 ? 2 : 0;
    if (!n) return 0;
    c = s[0] & (n == 2 ? 0x1F : n == 3 ? 0x0F : 0x07);
    for (k = 1; k < n; k++) { if ((s[k] & 0xC0) != 0x80) return 0; c = (c << 6) | (s[k] & 0x3F); }
    if ((n == 3 && c < 0x800) || (n == 4 && c < 0x10000UL)) return 0;
    *cp = c;
    return n;
}
static int all_u8(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    unsigned long c;
    int k;
    while (*p) { if (!(k = u8_len(p, &c))) return 0; p += k; }
    return 1;
}
/* the next character of s, as Unicode (UTF-8 if u8; else a byte: STAR93's code page 1252; the DOS editions' bytes as
   they are, 0x80 up, which their own code page gives meaning) */
static unsigned long next_char(const unsigned char **p, int u8)
{
    unsigned long c;
    int k;
    if (u8 && (k = u8_len(*p, &c)) > 0) { *p += k; return c; }
    c = *(*p)++;
#ifdef STAR_WIDE
    if (c >= 0x80 && c < 0xA0) c = CP1252[c - 0x80] ? CP1252[c - 0x80] : '?';
#endif
    return c;
}
static int to_1252(unsigned long c)             /* Unicode -> code page 1252 (WinAnsi), -1: not there */
{
    int k;
    if (c < 0x80 || (c >= 0xA0 && c <= 0xFF)) return (int)c;
    for (k = 0; k < 32; k++) if (CP1252[k] && CP1252[k] == c) return 0x80 + k;
    return -1;
}
/* À..ÿ with the accent dropped, for the plotter (0: no plain letter) */
static const char FOLD[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
static void w_str(vx *v, const char *s)          /* the text of a label as the format wants it (EPS, PDF: a string) */
{
    static char t[300];
    const unsigned char *p = (const unsigned char *)s;
    char *o = t;
    int u8 = all_u8(s);
    if (v->fmt == EXP_EPS || v->fmt == EXP_PDF) *o++ = '(';
    while (*p && o < t + sizeof t - 12) {
        unsigned long c = next_char(&p, u8);
        int b;
#ifndef STAR_WIDE
        if (!u8 && c >= 0x80) b = (int)c; else                 /* (the DOS editions: their own bytes, as before) */
#endif
        b = v->fmt == EXP_EPS ? (c < 0x80 || (c >= 0xA0 && c <= 0xFF) ? (int)c : -1) : to_1252(c);
        switch (v->fmt) {
        case EXP_EPS: case EXP_PDF:
            if (b < 0) b = '?';
            if (b == '(' || b == ')' || b == '\\') { *o++ = '\\'; *o++ = (char)b; }
            else if (b >= 0x80) { *o++ = '\\'; *o++ = (char)('0' + (b >> 6)); *o++ = (char)('0' + ((b >> 3) & 7)); *o++ = (char)('0' + (b & 7)); }
            else *o++ = (char)b;
            break;
        case EXP_DXF:
            if (c < 0x80) *o++ = (char)c;
            else if (c < 0x10000UL) { static const char H[] = "0123456789ABCDEF"; *o++ = '\\'; *o++ = 'U'; *o++ = '+';
                *o++ = H[(c >> 12) & 15]; *o++ = H[(c >> 8) & 15]; *o++ = H[(c >> 4) & 15]; *o++ = H[c & 15]; }
            else *o++ = '?';
            break;
        case EXP_HPGL:
            *o++ = (char)(c >= 0x20 && c < 0x7F ? c : c >= 0xC0 && c <= 0xFF && FOLD[c - 0xC0] != 'x' ? FOLD[c - 0xC0] : '?');
            break;
        default:                                         /* (the WMF: code page 1252) */
            *o++ = (char)(b < 0 ? '?' : b);
        }
    }
    if (v->fmt == EXP_EPS || v->fmt == EXP_PDF) *o++ = ')';
    *o = 0;
    v->out(v, t, (unsigned)(o - t));
    if (v->instream && !ZON(v)) v->len += (long)(o - t);
}

/* ---- the letters Helvetica hasn't: from fonts (exp_font) -- in a PDF embedded, cut to the glyphs used (TTF.C), as
   real text; drawn as their outlines where a font may not be embedded (its maker says so) or the format can't carry
   one (EPS here) ---- */
int (*exp_font)(int k, ttf_src *src) = 0;
long (*exp_icc)(unsigned char **icc) = srgb_profile;   /* (SRGB.C: the ICC's sRGB2014.icc, carried whole) */
static int font_for(vx *v, unsigned long c)       /* the font that has c, opened when first wanted; -1: none has it */
{
    int k;
    for (k = 0; k < EXP_NFONT; k++) {
        if (!v->fstate[k]) {
            ttf_src src;
            if (!exp_font || !exp_font(k, &src)) { for (; k < EXP_NFONT; k++) if (!v->fstate[k]) v->fstate[k] = -1; return -1; }
            v->fstate[k] = ttf_open(&v->font[k], &src) ? 1 : -1;
        }
        if (v->fstate[k] == 1 && ttf_glyph(&v->font[k], c)) return k;
    }
    return -1;
}
static long fscale(long g, int th, unsigned em) { long p = g * th; return (p >= 0 ? p + (long)(em / 2) : p - (long)(em / 2)) / (long)em; }
/* a glyph's outline, through PDF's path operators or PostScript's: the font's units scaled to the figure's, TrueType's
   quadratic curves made cubic (exactly: the control points a third and two thirds of the way) */
typedef struct { vx *v; long ox, oy; int th; unsigned em; long cx, cy; } gpen;
static void gp_move(void *c, long x, long y)
{
    gpen *p = (gpen *)c;
    p->cx = x; p->cy = y;
    put(p->v, p->v->fmt == EXP_PDF ? "%ld %ld m\n" : "%ld %ld moveto\n", p->ox + fscale(x, p->th, p->em), p->oy + fscale(y, p->th, p->em));
}
static void gp_line(void *c, long x, long y)
{
    gpen *p = (gpen *)c;
    p->cx = x; p->cy = y;
    put(p->v, p->v->fmt == EXP_PDF ? "%ld %ld l\n" : "%ld %ld lineto\n", p->ox + fscale(x, p->th, p->em), p->oy + fscale(y, p->th, p->em));
}
static void gp_quad(void *c, long qx, long qy, long x, long y)
{
    gpen *p = (gpen *)c;
    long x1 = p->cx + 2 * (qx - p->cx) / 3, y1 = p->cy + 2 * (qy - p->cy) / 3, x2 = x + 2 * (qx - x) / 3, y2 = y + 2 * (qy - y) / 3;
    char a[16], b[16];
    sput(a, "%ld %ld", p->ox + fscale(x1, p->th, p->em), p->oy + fscale(y1, p->th, p->em));
    sput(b, "%ld %ld", p->ox + fscale(x2, p->th, p->em), p->oy + fscale(y2, p->th, p->em));
    put(p->v, p->v->fmt == EXP_PDF ? "%s %s %ld %ld c\n" : "%s %s %ld %ld curveto\n", a, b, p->ox + fscale(x, p->th, p->em), p->oy + fscale(y, p->th, p->em));
    p->cx = x; p->cy = y;
}
static void gp_close(void *c) { gpen *p = (gpen *)c; put(p->v, p->v->fmt == EXP_PDF ? "h\n" : "closepath\n"); }

/* how a character goes: 0 Helvetica (*b its byte: WinAnsi in a PDF, Latin-1 in an EPS; '?' when none has it), 1 an
   embedded font's glyph (PDF; *k the font), 2 an outline from font *k */
static int how(vx *v, unsigned long c, int u8, int *b, int *k)
{
    int e;
    *k = -1;
#ifndef STAR_WIDE
    if (!u8 && c >= 0x80) { *b = (int)c; return 0; }    /* (the DOS editions: their own bytes, as before) */
#else
    (void)u8;
#endif
    *b = v->fmt == EXP_EPS ? (c < 0x80 || (c >= 0xA0 && c <= 0xFF) ? (int)c : -1) : to_1252(c);
    if (v->pdfa) *b = -1;                                /* (archival: every letter embedded -- Arial's, for Helvetica's) */
    if (*b >= 0) return 0;
    if ((*k = font_for(v, c)) < 0) {
        if (!v->pdfa) { *b = '?'; return 0; }
        *k = font_for(v, 'A');                           /* (archival: still an embedded font's -- its box for a letter it
                                                            hasn't, the letter itself laid over invisibly) */
        return 2;
    }
    e = ttf_embed(&v->font[*k]);
    if (e == TTF_SUBSET && getenv("STAR93_OUTLINES")) e = TTF_NO;   /* (a test switch: every font as one its maker keeps from
                                                            embedding -- the outlines and their /ActualText, which Windows' own never ask for) */
    return v->fmt == EXP_PDF && e == TTF_SUBSET ? 1 : 2;
}
/* a label in a PDF or an EPS, at x and its baseline: runs of Helvetica, of an embedded font (PDF: the glyphs' numbers,
   Identity-H), of outlines (a PDF keeps their text: /ActualText) */
static void w_runs(vx *v, long x, long base, const char *s)
{
    static char t[300];
    const unsigned char *p = (const unsigned char *)s, *q;
    int u8 = all_u8(s), b, k, cls, k0;
    unsigned long c;
    while (*p) {
        char *o = t;
        long w = 0;
        int one = 0;                                     /* (a subset full: this one glyph as its outline) */
        q = p; c = next_char(&q, u8); cls = how(v, c, u8, &b, &k0);
        if (cls == 0) {                                  /* Helvetica: a string */
            *o++ = '(';
            while (*p && o < t + sizeof t - 8) {
                q = p; c = next_char(&q, u8);
                if (how(v, c, u8, &b, &k) != 0) break;
                if (b == '(' || b == ')' || b == '\\') { *o++ = '\\'; *o++ = (char)b; }
                else if (b >= 0x80) { *o++ = '\\'; *o++ = (char)('0' + (b >> 6)); *o++ = (char)('0' + ((b >> 3) & 7)); *o++ = (char)('0' + (b & 7)); }
                else *o++ = (char)b;
                w += helv_w((unsigned)b);
                p = q;
            }
            *o++ = ')'; *o = 0;
            if (v->fmt == EXP_PDF) { put(v, "BT /F1 %d Tf %ld %ld Td ", v->th, x, base); put(v, "%s", t); put(v, " Tj ET\n"); }
            else { put(v, "%ld %ld moveto ", x, base); put(v, "%s", t); put(v, " show\n"); }
            x += (w * v->th + 500) / 1000;
        } else if (cls == 1) {                           /* an embedded font: its glyphs' new numbers, in hex */
            ttf *f = &v->font[k0];
            *o++ = '<';
            while (*p && o < t + sizeof t - 8) {
                unsigned g;
                q = p; c = next_char(&q, u8);
                if (how(v, c, u8, &b, &k) != 1 || k != k0 || !(g = ttf_use(f, c))) break;
                { static const char H[] = "0123456789ABCDEF"; o[0] = H[g >> 12 & 15]; o[1] = H[g >> 8 & 15]; o[2] = H[g >> 4 & 15]; o[3] = H[g & 15]; }
                o += 4;
                w += ttf_advance(f, ttf_glyph(f, c));
                p = q;
            }
            if (o == t + 1) { cls = 2; one = 1; }         /* (the subset full: its outline instead) */
            else {
                *o++ = '>'; *o = 0;
                v->fused[k0] = 1;
                put(v, "BT /F%d %d Tf %ld %ld Td ", k0 + 2, v->th, x, base); put(v, "%s", t); put(v, " Tj ET\n");
                x += fscale(w, v->th, f->em);
            }
        }
        if (cls == 2) {                                  /* outlines: the glyphs drawn, filled (nonzero, as TrueType's) */
            ttf *f = &v->font[k0];
            gpen gp;
            ttf_pen pen;
            const unsigned char *r = p;
            if (v->fmt == EXP_PDF) {                     /* (their text kept: the same letters on top, invisible -- 3 Tr --
                                                            in a Type 3 font that draws nothing and whose ToUnicode says
                                                            what each is: found and copied by any reader, as a scan's OCR) */
                static const char H[] = "0123456789ABCDEF";
                char *o2 = t;
                *o2++ = '<';
                while (*r && o2 < t + sizeof t - 4) {
                    unsigned long u;
                    unsigned g;
                    int code, j;
                    q = r; u = next_char(&q, u8);
                    if (k = -1, (how(v, u, u8, &b, &k) != 2 && !one) || k != k0) break;
                    g = ttf_glyph(f, u);
                    for (j = 1; j <= v->ninv && v->inv_cp[j] != u; j++) ;
                    if (j > v->ninv && v->ninv < 255) { v->ninv++; v->inv_cp[j] = u; v->inv_w[j] = (short)((long)ttf_advance(f, g) * 1000L / (long)f->em); }
                    code = j <= v->ninv ? j : 0;
                    if (code) { *o2++ = H[code >> 4]; *o2++ = H[code & 15]; }
                    r = q;
                    if (one) break;
                }
                *o2++ = '>'; *o2 = 0;
                if (o2 > t + 2) { put(v, "BT 3 Tr /FI %d Tf %ld %ld Td ", v->th, x, base); put(v, "%s", t); put(v, " Tj 0 Tr ET\n"); }   /* (Tr outlives ET: put back) */
            }
            gp.v = v; gp.th = v->th; gp.em = f->em; gp.oy = base;
            pen.ctx = &gp; pen.move = gp_move; pen.line = gp_line; pen.quad = gp_quad; pen.close = gp_close;
            while (*p) {
                unsigned g;
                q = p; c = next_char(&q, u8);
                if (k = -1, (how(v, c, u8, &b, &k) != 2 && !one) || k != k0) break;
                g = ttf_glyph(f, c);
                gp.ox = x;
                ttf_outline(f, g, &pen);
                put(v, v->fmt == EXP_PDF ? "f\n" : "fill\n");
                x += fscale((long)ttf_advance(f, g), v->th, f->em);
                p = q;
                if (one) break;
            }
        }
    }
}

/* ---- a PDF that embeds fonts: its page's stream went to a scratch file; now the objects, the stream, the fonts.
   With none embedded the file is what it always was, byte for byte (PDF 1.0); with fonts PDF 1.2 (Type0, CIDFontType2,
   ToUnicode: 1996) -- the outlines' invisible text too ---- */
static unsigned scat(char *o, const char *s) { unsigned n = (unsigned)strlen(s); memcpy(o, s, n); return n; }
static void pdf_bytes(vx *v, const char *b, unsigned long n) { while (n) { unsigned m = n > 30000UL ? 30000U : (unsigned)n; v->out(v, b, m); b += m; n -= m; } }
/* a stream from memory, compressed (FlateDecode) when that comes out smaller: "N 0 obj << `more`/Length ... >>", the
   bytes, its end. `more`: the dictionary's other entries, each followed by a space */
typedef struct { unsigned char *p; unsigned long n, cap; } zbuf;
static void zbuf_sink(void *ctx, const unsigned char *p, unsigned n)
{
    zbuf *b = (zbuf *)ctx;
    if (!b->p) return;
    if (b->n + n > b->cap) {
        unsigned char *q = (unsigned char *)realloc(b->p, (size_t)(b->cap = (b->n + n) * 2));
        if (!q) { free(b->p); b->p = 0; return; }
        b->p = q;
    }
    memcpy(b->p + b->n, p, n); b->n += n;
}
static void pdf_mstream(vx *v, int obj, const char *more, const char *p, unsigned long n)
{
    zbuf b;
    defl *z;
    b.n = 0; b.cap = n / 2 + 64; b.p = n ? (unsigned char *)malloc((size_t)b.cap) : 0;
    if (b.p && (z = defl_new(zbuf_sink, &b)) != 0) { defl_write(z, (const unsigned char *)p, n); defl_end(z); }
    else { free(b.p); b.p = 0; }
    if (b.p && b.n < n) { put(v, "%d 0 obj\n<< %s/Length %ld /Filter /FlateDecode >>\nstream\n", obj, more, (long)b.n); pdf_bytes(v, (const char *)b.p, b.n); }
    else { put(v, "%d 0 obj\n<< %s/Length %ld >>\nstream\n", obj, more, (long)n); if (n) pdf_bytes(v, p, n); }
    put(v, "\nendstream\nendobj\n");
    free(b.p);
}
static void pdf_font(vx *v, int k, int obj)
{
    ttf *f = &v->font[k];
    char tag[96], *cm;
    unsigned char *sub;
    unsigned long len, cl = 0;
    unsigned i, n;
    sput(tag, "STARS%c+%s", 'A' + k, f->src.name[0] ? f->src.name : "Font");
    sub = ttf_subset(f, &len);
    v->off[obj] = v->tell(v);
    put(v, "%d 0 obj\n<< /Type /Font /Subtype /Type0 /BaseFont /%s /Encoding /Identity-H /DescendantFonts [%d 0 R] /ToUnicode %d 0 R >>\nendobj\n", obj, tag, obj + 1, obj + 4);
    v->off[obj + 1] = v->tell(v);
    put(v, "%d 0 obj\n<< /Type /Font /Subtype /CIDFontType2 /BaseFont /%s\n", obj + 1, tag);
    put(v, "   /CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) /Supplement 0 >> /FontDescriptor %d 0 R /CIDToGIDMap /Identity\n   /W [0 [", obj + 2);
    for (i = 0; i < f->nsub; i++) put(v, i % 16 == 15 ? "%ld\n" : "%ld ", (long)ttf_advance(f, f->sub_old[i]) * 1000L / (long)f->em);
    put(v, "]] >>\nendobj\n");
    v->off[obj + 2] = v->tell(v);
    put(v, "%d 0 obj\n<< /Type /FontDescriptor /FontName /%s /Flags 4 /FontBBox [%ld %ld %ld %ld]\n", obj + 2, tag,
        (long)f->xmin * 1000L / (long)f->em, (long)f->ymin * 1000L / (long)f->em, (long)f->xmax * 1000L / (long)f->em, (long)f->ymax * 1000L / (long)f->em);
    put(v, "   /ItalicAngle 0 /Ascent %ld /Descent %ld /CapHeight %ld /StemV 80", (long)f->ascent * 1000L / (long)f->em, (long)f->descent * 1000L / (long)f->em, (long)f->cap * 1000L / (long)f->em);
    if (sub) put(v, " /FontFile2 %d 0 R", obj + 3);
    put(v, " >>\nendobj\n");
    v->off[obj + 3] = v->tell(v);                         /* the subset (written even if empty: the numbers stay in step) */
    {   char m[40];
        sput(m, "/Length1 %ld ", (long)(sub ? len : 0));     /* (Length1: the font's own length, as it comes out) */
        pdf_mstream(v, obj + 3, m, (const char *)sub, sub ? len : 0); }
    free(sub);
    /* ToUnicode: each glyph's character, so the text is found and copied as itself */
    for (i = 0, n = 0; i < f->nsub; i++) if (f->sub_cp[i]) n++;
    cm = (char *)malloc(400 + (size_t)n * 40);
    if (cm) {
        char *o = cm;
        static const char H[] = "0123456789ABCDEF";
        o += scat(o, "/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n"
                      "/CMapName /Adobe-Identity-UCS def\n/CMapType 2 def\n1 begincodespacerange\n<0000> <FFFF>\nendcodespacerange\n");
        for (i = 0; i < f->nsub; ) {                     /* (a hundred to a block, as the format wants) */
            unsigned j, m = 0;
            for (j = i; j < f->nsub && m < 100; j++) if (f->sub_cp[j]) m++;
            if (m) {
                sput(o, "%u beginbfchar\n", m); o += strlen(o);
                for (; i < j; i++) {
                    unsigned long u = f->sub_cp[i];
                    if (!u) continue;
                    *o++ = '<'; *o++ = H[i >> 12 & 15]; *o++ = H[i >> 8 & 15]; *o++ = H[i >> 4 & 15]; *o++ = H[i & 15]; *o++ = '>'; *o++ = ' '; *o++ = '<';
                    if (u >= 0x10000UL) { unsigned long hi = 0xD800 + ((u - 0x10000UL) >> 10), lo = 0xDC00 + ((u - 0x10000UL) & 0x3FF);
                        *o++ = H[hi >> 12 & 15]; *o++ = H[hi >> 8 & 15]; *o++ = H[hi >> 4 & 15]; *o++ = H[hi & 15]; u = lo; }
                    *o++ = H[u >> 12 & 15]; *o++ = H[u >> 8 & 15]; *o++ = H[u >> 4 & 15]; *o++ = H[u & 15]; *o++ = '>'; *o++ = '\n';
                }
                o += scat(o, "endbfchar\n");
            } else i = j;
        }
        o += scat(o, "endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend\n");
        cl = (unsigned long)(o - cm);
    }
    v->off[obj + 4] = v->tell(v);
    pdf_mstream(v, obj + 4, "", cm, cm ? cl : 0);
    free(cm);
}
/* the outlines' invisible text: a Type 3 font (PDF 1.0) whose glyphs draw nothing, each code its character's width (the
   outline's advance: a search marks the right place), and its ToUnicode -- so every reader finds and copies it, as it
   does a scan's OCR. A glyph procedure for each width (d0: the width, nothing drawn). Its objects from obj; the next
   free number back */
static int pdf_invisible(vx *v, int obj)
{
    static const char H[] = "0123456789ABCDEF";
    int ws[32], nw = 0, j, w;
    char *cm, *o;
    long cl = 0;
    for (j = 1; j <= v->ninv; j++) {                     /* the widths there are (past 32: the last one's procedure) */
        for (w = 0; w < nw && ws[w] != v->inv_w[j]; w++) ;
        if (w == nw && nw < 32) ws[nw++] = v->inv_w[j];
    }
    v->off[obj] = v->tell(v);
    put(v, "%d 0 obj\n<< /Type /Font /Subtype /Type3 /FontBBox [0 -200 1000 800] /FontMatrix [0.001 0 0 0.001 0 0]\n   /CharProcs <<", obj);
    for (w = 0; w < nw; w++) put(v, " /w%d %d 0 R", w, obj + 2 + w);
    put(v, " >>\n   /Encoding << /Type /Encoding /Differences [1");
    for (j = 1; j <= v->ninv; j++) {
        for (w = 0; w < nw && ws[w] != v->inv_w[j]; w++) ;
        put(v, " /w%d", w < nw ? w : nw - 1);
    }
    put(v, "] >> /FirstChar 1 /LastChar %d\n   /Widths [", v->ninv);
    for (j = 1; j <= v->ninv; j++) put(v, j % 16 == 0 ? "%d\n" : "%d ", (int)v->inv_w[j]);
    put(v, "] /Resources << >> /ToUnicode %d 0 R >>\nendobj\n", obj + 1);
    if ((cm = (char *)malloc(400 + (size_t)v->ninv * 24)) != 0) {
        o = cm;
        o += scat(o, "/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n"
                     "/CMapName /Adobe-Identity-UCS def\n/CMapType 2 def\n1 begincodespacerange\n<00> <FF>\nendcodespacerange\n");
        for (j = 1; j <= v->ninv; ) {                    /* (a hundred to a block) */
            int e = j + 99 <= v->ninv ? j + 99 : v->ninv;
            sput(o, "%d beginbfchar\n", e - j + 1); o += strlen(o);
            for (; j <= e; j++) {
                unsigned long u = v->inv_cp[j];
                *o++ = '<'; *o++ = H[j >> 4]; *o++ = H[j & 15]; *o++ = '>'; *o++ = ' '; *o++ = '<';
                if (u >= 0x10000UL) { unsigned long hi = 0xD800 + ((u - 0x10000UL) >> 10), lo = 0xDC00 + ((u - 0x10000UL) & 0x3FF);
                    *o++ = H[hi >> 12 & 15]; *o++ = H[hi >> 8 & 15]; *o++ = H[hi >> 4 & 15]; *o++ = H[hi & 15]; u = lo; }
                *o++ = H[u >> 12 & 15]; *o++ = H[u >> 8 & 15]; *o++ = H[u >> 4 & 15]; *o++ = H[u & 15]; *o++ = '>'; *o++ = '\n';
            }
            o += scat(o, "endbfchar\n");
        }
        o += scat(o, "endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend\n");
        cl = (long)(o - cm);
    }
    v->off[obj + 1] = v->tell(v);
    pdf_mstream(v, obj + 1, "", cm, cm ? (unsigned long)cl : 0);
    free(cm);
    for (w = 0; w < nw; w++) {                           /* each width's procedure: d0, nothing drawn */
        char p[24];
        sput(p, "%d 0 d0", ws[w]);
        v->off[obj + 2 + w] = v->tell(v);
        put(v, "%d 0 obj\n<< /Length %d >>\nstream\n%s\nendstream\nendobj\n", obj + 2 + w, (int)strlen(p), p);
    }
    return obj + 2 + nw;
}
/* ---- an archival PDF (PDF/A-3B, ISO 19005-3): what it asks beyond the PDF above -- every font embedded (the letters
   Helvetica would have drawn come from Arial's subset instead), the colours declared sRGB (an output intent with the
   profile: Windows' own), XMP metadata saying what it is, an ID, and -- what PDF/A-3 is for -- the data the figure was
   drawn from, inside it as its source: whoever has the figure has the measurements. Its objects are 7 to 11, the fonts
   from 12 ---- */
static int pdfa_ready(vx *v, const char *name, char *msg)
{
    FILE *t;
    long n;
    const char *b;
    if (!exp_font || font_for(v, 'A') < 0) {           /* (every letter embedded: no font, no archival PDF) */
        strcpy(msg, "an archival PDF embeds its letters' font, and none was found: put ARIAL.TTF beside the program, or in FONTS there");
        return 0;
    }
    if (!exp_icc || (v->nicc = exp_icc(&v->icc)) <= 0) { strcpy(msg, "no room for the colour profile an archival PDF carries"); return 0; }
    if (!(t = tmpfile())) { strcpy(msg, "no room for the data to put inside"); free(v->icc); return 0; }
    data_write(t);                                       /* the data as it is now (edits and all), in StarStereo's CSV */
    n = ftell(t);
    if (n < 0 || !(v->attach = (unsigned char *)malloc((size_t)n + 1))) { fclose(t); free(v->icc); strcpy(msg, "no room for the data"); return 0; }
    rewind(t);
    v->nattach = (unsigned long)fread(v->attach, 1, (size_t)n, t);
    fclose(t);
    v->pdfa = 1;
    for (b = name + strlen(name); b > name && b[-1] != '\\' && b[-1] != '/'; b--) ;   /* (its name: the data file's, as a .csv) */
    strncpy(v->title, b, sizeof v->title - 8); v->title[sizeof v->title - 8] = 0;
    return 1;
}
static const char *pdfa_csv_name(vx *v)                   /* the attachment's name: the title, ending .csv */
{
    static char t[210];
    size_t k = strlen(v->title);
    strcpy(t, v->title);
    if (k < 4 || (strcmp(t + k - 4, ".csv") && strcmp(t + k - 4, ".CSV"))) strcat(t, ".csv");
    return t;
}
static const char *pdfa_hex_name(vx *v)                   /* ... as a PDF text string: UTF-16 with its mark, in hex */
{
    static char h[4 + 210 * 8];
    static const char H[] = "0123456789ABCDEF";
    const unsigned char *p = (const unsigned char *)pdfa_csv_name(v);
    char *o = h;
    int u8 = all_u8((const char *)p);
    strcpy(o, "FEFF"); o += 4;
    while (*p) {
        unsigned long c = next_char(&p, u8), w[2];
        int k, m = 1;
        w[0] = c;
        if (c >= 0x10000UL) { w[0] = 0xD800 + ((c - 0x10000UL) >> 10); w[1] = 0xDC00 + ((c - 0x10000UL) & 0x3FF); m = 2; }
        for (k = 0; k < m; k++) { *o++ = H[w[k] >> 12 & 15]; *o++ = H[w[k] >> 8 & 15]; *o++ = H[w[k] >> 4 & 15]; *o++ = H[w[k] & 15]; }
    }
    *o = 0;
    return h;
}
static void pdfa_date(char *xmp, char *pdf)              /* now: as XMP writes it, and as PDF does */
{
    time_t now = time(0);
    struct tm *g = gmtime(&now);
    if (!g) { strcpy(xmp, "2026-01-01T00:00:00Z"); strcpy(pdf, "D:20260101000000Z"); return; }
    sprintf(xmp, "%04d-%02d-%02dT%02d:%02d:%02dZ", g->tm_year + 1900, g->tm_mon + 1, g->tm_mday, g->tm_hour, g->tm_min, g->tm_sec);
    sprintf(pdf, "D:%04d%02d%02d%02d%02d%02dZ", g->tm_year + 1900, g->tm_mon + 1, g->tm_mday, g->tm_hour, g->tm_min, g->tm_sec);
}
static void pdfa_objects(vx *v)
{
    char xd[32], pd[32], *x, *o;
    const char *p;
    long n;
    pdfa_date(xd, pd);
    /* 7: the metadata (XMP, as it is: PDF/A wants it readable). The title escaped for XML; UTF-8 as it is */
    if ((x = (char *)malloc(2400 + 6 * strlen(v->title))) != 0) {
        o = x;
        o += scat(o, "<?xpacket begin=\"\357\273\277\" id=\"W5M0MpCehiHzreSzNTczkc9d\"?>\n<x:xmpmeta xmlns:x=\"adobe:ns:meta/\">\n"
                     "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n"
                     "<rdf:Description rdf:about=\"\" xmlns:pdfaid=\"http://www.aiim.org/pdfa/ns/id/\">"
                     "<pdfaid:part>3</pdfaid:part><pdfaid:conformance>B</pdfaid:conformance></rdf:Description>\n"
                     "<rdf:Description rdf:about=\"\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
                     "<dc:format>application/pdf</dc:format><dc:title><rdf:Alt><rdf:li xml:lang=\"x-default\">");
        for (p = v->title; *p; p++) o += *p == '&' ? scat(o, "&amp;") : *p == '<' ? scat(o, "&lt;") : *p == '>' ? scat(o, "&gt;") : (*o = *p, 1);
        o += scat(o, "</rdf:li></rdf:Alt></dc:title></rdf:Description>\n"
                     "<rdf:Description rdf:about=\"\" xmlns:xmp=\"http://ns.adobe.com/xap/1.0/\"><xmp:CreatorTool>" PRODUCT "</xmp:CreatorTool>"
                     "<xmp:CreateDate>");
        o += scat(o, xd); o += scat(o, "</xmp:CreateDate><xmp:ModifyDate>"); o += scat(o, xd);
        o += scat(o, "</xmp:ModifyDate></rdf:Description>\n"
                     "<rdf:Description rdf:about=\"\" xmlns:pdf=\"http://ns.adobe.com/pdf/1.3/\"><pdf:Producer>" PRODUCT "</pdf:Producer></rdf:Description>\n"
                     "</rdf:RDF>\n</x:xmpmeta>\n<?xpacket end=\"w\"?>");
        n = (long)(o - x);
    } else n = 0;
    v->off[7] = v->tell(v);
    put(v, "7 0 obj\n<< /Type /Metadata /Subtype /XML /Length %ld >>\nstream\n", n);
    if (x) pdf_bytes(v, x, (unsigned long)n);
    put(v, "\nendstream\nendobj\n");
    free(x);
    /* 8, 9: the output intent, and its profile */
    v->off[8] = v->tell(v);
    put(v, "8 0 obj\n<< /Type /OutputIntent /S /GTS_PDFA1 /OutputConditionIdentifier (sRGB IEC61966-2.1) /Info (sRGB IEC61966-2.1)\n"
           "   /RegistryName (http://www.color.org) /DestOutputProfile 9 0 R >>\nendobj\n");
    v->off[9] = v->tell(v);
    pdf_mstream(v, 9, "/N 3 ", (const char *)v->icc, (unsigned long)v->nicc);
    /* 10, 11: the data, as the figure's source (its name in ASCII too: what isn't ASCII a _) */
    {   char a[210];
        const char *q = pdfa_csv_name(v);
        int k;
        for (k = 0; q[k] && k < (int)sizeof a - 1; k++) a[k] = (unsigned char)q[k] >= 0x80 || q[k] == '(' || q[k] == ')' || q[k] == '\\' ? '_' : q[k];
        a[k] = 0;
        v->off[10] = v->tell(v);
        {   const char *hx = pdfa_hex_name(v);
            put(v, "10 0 obj\n<< /Type /Filespec /F (%s) /UF <", a); pdf_bytes(v, hx, strlen(hx)); put(v, "> /AFRelationship /Source\n"); }
        put(v, "   /Desc (The data this figure was drawn from, as " PRODUCT " had it) /EF << /F 11 0 R /UF 11 0 R >> >>\nendobj\n");
    }
    v->off[11] = v->tell(v);
    {   char m[160];
        sput(m, "/Type /EmbeddedFile /Subtype /text#2Fcsv /Params << /Size %ld /ModDate (%s) >> ", (long)v->nattach, pd);
        pdf_mstream(v, 11, m, (const char *)v->attach, v->nattach); }
}
static void pdfa_id(vx *v, char *id)                    /* a fingerprint of the file's data, the time and its name (FNV-1a, 2 x 64 bits) */
{
    static const char H[] = "0123456789ABCDEF";
    unsigned long h[4] = { 0x811C9DC5UL, 0x01000193UL, 0x050C5D1FUL, 0x9E3779B9UL };
    unsigned long k, t = (unsigned long)time(0);
    int j;
    for (k = 0; k < v->nattach; k++) { h[k & 3] ^= v->attach[k]; h[k & 3] *= 0x01000193UL; }
    for (j = 0; v->title[j]; j++) { h[j & 3] ^= (unsigned char)v->title[j]; h[j & 3] *= 0x01000193UL; }
    for (j = 0; j < 4; j++) { h[j] ^= t >> (8 * j); h[j] *= 0x01000193UL; h[j] &= 0xFFFFFFFFUL; }
    for (j = 0; j < 32; j++) id[j] = H[(h[j / 8] >> (28 - 4 * (j % 8))) & 15];
    id[32] = 0;
}
static void pdf_finish(vx *v)
{
    FILE *tmp = (FILE *)v->f;
    long xref;
    int k, nf = 0, obj, last;
    static char b[4096];
    size_t n;
    for (k = 0; k < EXP_NFONT; k++) if (v->fused[k]) nf++;
    v->f = v->real; v->real = 0; v->instream = 0;
    if (v->pdfa) put(v, "%%PDF-1.7\n%%\342\343\317\323\n");   /* (PDF/A-3: ISO 32000-1; the line of high bytes it asks for) */
    else put(v, nf || v->ninv || v->zip ? "%%PDF-1.2\n" : "%%PDF-1.0\n");
    v->off[1] = v->tell(v);
    if (v->pdfa) { const char *hx = pdfa_hex_name(v);   /* (the name written as it is: put's line is short) */
        put(v, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R /Metadata 7 0 R /OutputIntents [8 0 R] /AF [10 0 R]\n   /Names << /EmbeddedFiles << /Names [<");
        pdf_bytes(v, hx, strlen(hx)); put(v, "> 10 0 R] >> >> >>\nendobj\n"); }
    else put(v, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    v->off[2] = v->tell(v); put(v, "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");
    v->off[3] = v->tell(v);
    put(v, "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %ld %ld] /Contents 4 0 R\n   /Resources << /Font <<%s", v->W / 10, v->H / 10, v->pdfa ? "" : " /F1 5 0 R");   /* (archival: no Helvetica) */
    for (k = 0, obj = v->pdfa ? 12 : 7; k < EXP_NFONT; k++) if (v->fused[k]) { put(v, " /F%d %d 0 R", k + 2, obj); obj += 5; }
    if (v->ninv) put(v, " /FI %d 0 R", obj);
    put(v, " >> /ProcSet [/PDF /Text] >> >>\nendobj\n");
    v->off[4] = v->tell(v); put(v, v->zip ? "4 0 obj\n<< /Length 6 0 R /Filter /FlateDecode >>\nstream\n" : "4 0 obj\n<< /Length 6 0 R >>\nstream\n");
    rewind(tmp);
    while ((n = fread(b, 1, sizeof b, tmp)) > 0) v->out(v, b, (unsigned)n);
    fclose(tmp);
    put(v, "\nendstream\nendobj\n");
    v->off[5] = v->tell(v); put(v, "5 0 obj\n<< /Type /Font /Subtype /Type1 /Name /F1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>\nendobj\n");
    v->off[6] = v->tell(v); put(v, "6 0 obj\n%ld\nendobj\n", v->len);
    if (v->pdfa) pdfa_objects(v);
    for (k = 0, obj = v->pdfa ? 12 : 7; k < EXP_NFONT; k++) if (v->fused[k]) { pdf_font(v, k, obj); obj += 5; }
    if (v->ninv) obj = pdf_invisible(v, obj);
    last = obj - 1;
    xref = v->tell(v);
    put(v, "xref\n0 %d\n0000000000 65535 f \n", last + 1);
    for (k = 1; k <= last; k++) put(v, "%010ld 00000 n \n", v->off[k]);
    if (v->pdfa) {                                        /* (its ID: two copies of one fingerprint, as PDF/A asks) */
        char id[40];
        pdfa_id(v, id);
        put(v, "trailer\n<< /Size %d /Root 1 0 R /ID [<%s> <%s>] >>\nstartxref\n%ld\n%%%%EOF\n", last + 1, id, id, xref);
    } else put(v, "trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n", last + 1, xref);
}
#endif
#ifndef EXPORT_MODULE
/* ---- a label in a WMF or HP-GL: neither carries a font, so the letters they have are their text (a WMF's code page
   1252, the plotter's ASCII, an accent dropped) and the rest are outlines -- a WMF's a filled POLYPOLYGON a glyph
   (winding, as TrueType fills), the plotter's its pen round each contour. Curves as short lines: neither has them ---- */
#define FLAT 6                                           /* (a curve's segments) */
typedef struct { vx *v; long ox, oy; int th; unsigned em, ydown; long cx, cy, sx, sy; short *pt; int npt, cap, nc; short cnt[64]; } fpen;
static void fp_pt(fpen *p, long gx, long gy, int start)
{
    long X = p->ox + fscale(gx, p->th, p->em), Y = p->ydown ? p->oy - fscale(gy, p->th, p->em) : p->oy + fscale(gy, p->th, p->em);
    if (p->v->fmt == EXP_HPGL) { put(p->v, start ? "PU%ld,%ld;" : "PD%ld,%ld;", X, Y); return; }
    if (start) { if (p->nc >= 64) return; p->cnt[p->nc++] = 0; }
    if (!p->nc || p->npt >= p->cap) return;
    p->pt[2 * p->npt] = (short)X; p->pt[2 * p->npt + 1] = (short)Y; p->npt++; p->cnt[p->nc - 1]++;
}
static void fp_move(void *c, long x, long y) { fpen *p = (fpen *)c; p->cx = p->sx = x; p->cy = p->sy = y; fp_pt(p, x, y, 1); }
static void fp_line(void *c, long x, long y) { fpen *p = (fpen *)c; p->cx = x; p->cy = y; fp_pt(p, x, y, 0); }
static void fp_quad(void *c, long qx, long qy, long x, long y)
{
    fpen *p = (fpen *)c;
    long i, N2 = (long)FLAT * FLAT;
    for (i = 1; i <= FLAT; i++) {                         /* (1-t)^2 p0 + 2t(1-t) q + t^2 p2, t = i / FLAT, in integers */
        long a = (FLAT - i) * (FLAT - i), b = 2 * i * (FLAT - i), d = i * i;
        fp_pt(p, (a * p->cx + b * qx + d * x) / N2, (a * p->cy + b * qy + d * y) / N2, 0);
    }
    p->cx = x; p->cy = y;
}
static void fp_close(void *c) { fpen *p = (fpen *)c; if (p->v->fmt == EXP_HPGL) fp_pt(p, p->sx, p->sy, 0); }
/* a run of the format's own letters: a WMF's EXTTEXTOUT (each advance with it: Word then sets it as drawn) at its top
   left; the plotter's LB at the baseline. Its width back */
static long own_text(vx *v, long x, long y, long base, const char *t)
{
    long n = (long)strlen(t), k, at = 0, was = 0;
    if (!n) return 0;
    if (v->fmt == EXP_HPGL) { put(v, "PU%ld,%ld;LB%s\003\n", x, base, t); return n * v->th * 9 / 10; }   /* (SI's cell: 1.5 a letter's width) */
    wrec(v, 0x0A32, 4 + (n + 1) / 2 + n); wxy(v, x, y); wb16(v, n); wb16(v, 0);
    for (k = 0; k < n; k += 2) wb16(v, (unsigned char)t[k] | (long)(k + 1 < n ? (unsigned char)t[k + 1] : 0) << 8);
    for (k = 0; k < n; k++) { at += helv_w((unsigned char)t[k]) * v->th; wb16(v, (at + 500) / 1000 - was); was = (at + 500) / 1000; }
    return was;
}
/* how a character goes in a WMF or HP-GL: its own byte (>= 0), or the font that has its outline (-2 - k), or ? */
static int how2(vx *v, unsigned long c, int u8)
{
    int b, k;
#ifndef STAR_WIDE
    if (!u8 && c >= 0x80) return (int)c;                 /* (the DOS editions: their own bytes, as before) */
#else
    (void)u8;
#endif
    if (v->fmt == EXP_HPGL) b = c >= 0x20 && c < 0x7F ? (int)c : c >= 0xC0 && c <= 0xFF && FOLD[c - 0xC0] != 'x' ? FOLD[c - 0xC0] : -1;
    else b = to_1252(c);
    if (b >= 0) return b;
    k = font_for(v, c);
    return k >= 0 ? -2 - k : '?';
}
static void w_runs2(vx *v, long x, long y, long base, const char *s, int col)
{
    static char t[300];
    const unsigned char *p = (const unsigned char *)s, *q;
    int u8 = all_u8(s), h;
    unsigned long c;
    while (*p) {
        char *o = t;
        q = p; c = next_char(&q, u8);
        if ((h = how2(v, c, u8)) >= 0) {                 /* the format's own letters */
            while (*p && o < t + sizeof t - 2) {
                q = p; c = next_char(&q, u8);
                if ((h = how2(v, c, u8)) < 0) break;
                *o++ = (char)h; p = q;
            }
            *o = 0;
            x += own_text(v, x, y, base, t);
        } else {                                         /* an outline */
            ttf *f = &v->font[-2 - h];
            fpen fp;
            ttf_pen pen;
            unsigned g = ttf_glyph(f, c);
            memset(&fp, 0, sizeof fp);
            fp.v = v; fp.ox = x; fp.th = v->th; fp.em = f->em;
            if (v->fmt == EXP_HPGL) { fp.oy = base; fp.ydown = 0; }
            else { fp.oy = y + v->th * 8 / 10; fp.ydown = 1; fp.cap = 2048; fp.pt = (short *)malloc(2 * 2048 * sizeof(short)); }
            pen.ctx = &fp; pen.move = fp_move; pen.line = fp_line; pen.quad = fp_quad; pen.close = fp_close;
            if (v->fmt == EXP_HPGL || fp.pt) ttf_outline(f, g, &pen);
            if (v->fmt == EXP_HPGL) put(v, "PU;\n");
            else if (fp.npt) {                           /* SETPOLYFILLMODE winding; the colour's brush; POLYPOLYGON */
                int b = wbrush(v, col), i;
                wrec(v, 0x0106, 1); wb16(v, 2);
                wsel(v, b);
                wrec(v, 0x0538, 1 + (long)fp.nc + 2L * fp.npt); wb16(v, fp.nc);
                for (i = 0; i < fp.nc; i++) wb16(v, fp.cnt[i]);
                for (i = 0; i < 2 * fp.npt; i++) wb16(v, fp.pt[i]);
                wsel(v, 0); wdel(v, b);
            }
            free(fp.pt);
            x += fscale((long)ttf_advance(f, g), v->th, f->em);
            p = q;
        }
    }
}
#endif
static void w_text(vx *v, int x, int y, const char *s, int col)
{
    long base = v->H - (y + v->th * 8 / 10);            /* the canvas gives the top; these want the baseline */
    char a[16], b[16], d[16];
    colour(v, col);
    switch (v->fmt) {
#ifdef EXPORT_MODULE                                    /* (StarStereo 1.9's module: its bytes, as they come) */
    case EXP_EPS: put(v, "%d %ld moveto ", x, base); str(v, s); put(v, " show\n"); break;
    case EXP_PDF: put(v, "BT /F1 %d Tf %d %ld Td ", v->th, x, base); str(v, s); put(v, " Tj ET\n"); break;
    case EXP_HPGL: put(v, "PU%d,%ld;LB%s\003\n", x, base, s); break;
    case EXP_DXF:
        cent(a, x); cent(b, base); cent(d, v->th);
        put(v, "0\nTEXT\n8\n%s\n10\n%s\n20\n%s\n30\n0.0\n40\n%s\n1\n%s\n", col == C_INK ? "LABELS" : LAYER[col], a, b, d, s);
        break;
#else
    case EXP_EPS: case EXP_PDF: w_runs(v, x, base, s); break;   /* (Helvetica, an embedded font, outlines: in runs) */
    case EXP_HPGL: case EXP_WMF: w_runs2(v, x, y, base, s, col); break;   /* (their own letters, and outlines of the rest) */
    case EXP_DXF:
        cent(a, x); cent(b, base); cent(d, v->th);
        put(v, "0\nTEXT\n8\n%s\n10\n%s\n20\n%s\n30\n0.0\n40\n%s\n1\n", col == C_INK ? "LABELS" : LAYER[col], a, b, d);
        w_str(v, s); put(v, "\n");
        break;
#endif
    }
}

/* ---- a figure: the format's head, the drawing (draw), its tail. 0: no such format ---- */
static int size_of(int fmt, long *W, long *H, int *u)
{
    switch (fmt) {
    case EXP_EPS: case EXP_PDF: *W = 5600; *H = 3920; *u = 6; return 1;   /* 560 x 392 pt, in 0.1 pt */
#ifndef EXPORT_MODULE
    case EXP_WMF: *W = 5600; *H = 3920; *u = 6; return 1;                /* the same, 720 to the inch */
#endif
    case EXP_DXF: *W = 20000; *H = 14000; *u = 20; return 1;              /* 200 x 140 mm, in 0.01 mm */
    case EXP_HPGL: *W = 8000; *H = 5600; *u = 8; return 1;                /* 200 x 140 mm, in 0.025 mm */
    }
    return 0;
}
static void head(vx *v, long W, long H, int u, const char *name)
{
    char t1[16], t2[16];
    int k;
    switch (v->fmt) {
    case EXP_EPS:
        put(v, "%%!PS-Adobe-3.0 EPSF-3.0\n%%%%BoundingBox: 0 0 %ld %ld\n%%%%Title: %s\n%%%%Creator: " PRODUCT "\n%%%%EndComments\n",
            W / 10, H / 10, name);
        put(v, "gsave 0.1 0.1 scale 1 setlinecap 1 setlinejoin %d setlinewidth\n", u * 6 / 10 > 0 ? u * 6 / 10 : 1);
#ifdef EXPORT_MODULE
        put(v, "/L { moveto lineto stroke } bind def\n/Helvetica findfont %d scalefont setfont\n", v->th);
#else                                                    /* (Helvetica made ISO Latin-1, so an é is an é: StandardEncoding has none) */
        put(v, "/L { moveto lineto stroke } bind def\n/Helvetica findfont dup length dict begin\n"
               "{ 1 index /FID ne { def } { pop pop } ifelse } forall /Encoding ISOLatin1Encoding def currentdict end\n"
               "/Helvetica-ISOLatin1 exch definefont %d scalefont setfont\n", v->th);
#endif
        break;
    case EXP_PDF:                                        /* catalogue, pages, the page; then the stream, as drawn */
#ifndef EXPORT_MODULE
        if (exp_font && (v->real = tmpfile()) != 0) {    /* (fonts to be had: the stream first, to a scratch file -- the
                                                            objects, the version, the fonts written when it is done) */
            void *t = v->real;
            v->real = v->f; v->f = t; v->W = W;
            v->instream = 1; v->len = 0;
            z_new(v); z_on(v);                           /* (compressed into the scratch file as it is drawn) */
            put(v, "0.1 0 0 0.1 0 0 cm 1 J 1 j %d w\n", u * 6 / 10 > 0 ? u * 6 / 10 : 1);
            break;
        }
#endif
#ifndef EXPORT_MODULE
        z_new(v);                                        /* (FlateDecode: PDF 1.2's) */
        put(v, v->zip ? "%%PDF-1.2\n" : "%%PDF-1.0\n");
#else
        put(v, "%%PDF-1.0\n");
#endif
        v->off[1] = v->tell(v); put(v, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
        v->off[2] = v->tell(v); put(v, "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");
        v->off[3] = v->tell(v);
        put(v, "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %ld %ld] /Contents 4 0 R\n"
               "   /Resources << /Font << /F1 5 0 R >> /ProcSet [/PDF /Text] >> >>\nendobj\n", W / 10, H / 10);
#ifndef EXPORT_MODULE
        v->off[4] = v->tell(v); put(v, v->zip ? "4 0 obj\n<< /Length 6 0 R /Filter /FlateDecode >>\nstream\n" : "4 0 obj\n<< /Length 6 0 R >>\nstream\n");
        v->instream = 1; v->len = 0;
        z_on(v);
#else
        v->off[4] = v->tell(v); put(v, "4 0 obj\n<< /Length 6 0 R >>\nstream\n");
        v->instream = 1; v->len = 0;
#endif
        put(v, "0.1 0 0 0.1 0 0 cm 1 J 1 j %d w\n", u * 6 / 10 > 0 ? u * 6 / 10 : 1);
        break;
    case EXP_DXF:
        put(v, "0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1009\n0\nENDSEC\n0\nSECTION\n2\nTABLES\n");
        put(v, "0\nTABLE\n2\nLTYPE\n70\n1\n0\nLTYPE\n2\nCONTINUOUS\n70\n0\n3\nSolid line\n72\n65\n73\n0\n40\n0.0\n0\nENDTAB\n");
        put(v, "0\nTABLE\n2\nLAYER\n70\n%d\n", NCOL + 1);
        for (k = 0; k < NCOL; k++) put(v, "0\nLAYER\n2\n%s\n70\n0\n62\n%d\n6\nCONTINUOUS\n", LAYER[k], ACI[k]);
        put(v, "0\nLAYER\n2\nLABELS\n70\n0\n62\n7\n6\nCONTINUOUS\n0\nENDTAB\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n");
        break;
#ifndef EXPORT_MODULE
    case EXP_WMF: {
        /* the placeable header (the box, 720 units to the inch; its checksum, the XOR of its words), then the
           metafile's own -- its size, objects and largest record written again at the end (net_export) */
        long ph[10];
        unsigned sum = 0;
        ph[0] = 0xCDD7; ph[1] = 0x9AC6; ph[2] = 0; ph[3] = 0; ph[4] = 0; ph[5] = W; ph[6] = H; ph[7] = 720; ph[8] = 0; ph[9] = 0;
        for (k = 0; k < 10; k++) { wb16(v, ph[k]); sum ^= (unsigned)(ph[k] & 0xFFFF); }
        wb16(v, (long)sum);
        v->words = 0;
        wb16(v, 1); wb16(v, 9); wb16(v, 0x0300); wb16(v, 0); wb16(v, 0); wb16(v, 0); wb16(v, 0); wb16(v, 0); wb16(v, 0);
        wrec(v, 0x020B, 2); wxy(v, 0, 0);                /* SETWINDOWORG */
        wrec(v, 0x020C, 2); wxy(v, W, H);                /* SETWINDOWEXT */
        wrec(v, 0x0102, 1); wb16(v, 1);                  /* SETBKMODE: transparent */
        wrec(v, 0x012E, 1); wb16(v, 0);                  /* SETTEXTALIGN: the top left */
        k = wobj(v); wrec(v, 0x02FC, 4); wb16(v, 1); wb16(v, 0); wb16(v, 0); wb16(v, 0); wsel(v, k);   /* the null brush: slot 0 */
        k = wobj(v);                                     /* CREATEFONTINDIRECT: Arial, the text's height */
        wrec(v, 0x02FB, 9 + 16);
        wb16(v, -(long)v->th); wb16(v, 0); wb16(v, 0); wb16(v, 0); wb16(v, 400);
        wb16(v, 0); wb16(v, 0);                          /* (italic, underline; strikeout, the ANSI character set) */
        wb16(v, 0); wb16(v, 0x2200L);                    /* (precisions; quality, swiss and variable pitch) */
        {   static const char face[32] = "Arial";
            int j;
            for (j = 0; j < 32; j += 2) wb16(v, (unsigned char)face[j] | (long)(unsigned char)face[j + 1] << 8); }
        wsel(v, k);
        v->pen = -1;
        break;
    }
#endif
    case EXP_HPGL:
        cent(t1, (long)v->th * 25 / 100 * 6 / 10); cent(t2, (long)v->th * 25 / 100);
        put(v, "IN;SP1;SI%s,%s;\n", t1, t2);             /* (SI: the characters' width, height in cm) */
        break;
    }
}
static void tail(vx *v)
{
    long xref;
    int k;
    FLUSH_FILL(v);
    switch (v->fmt) {
    case EXP_EPS: put(v, "grestore\nshowpage\n%%%%EOF\n"); break;
    case EXP_DXF: put(v, "0\nENDSEC\n0\nEOF\n"); break;
    case EXP_HPGL: put(v, "PU;SP0;\n"); break;
#ifndef EXPORT_MODULE
    case EXP_WMF: wrec(v, 0, 0); break;                 /* the end-of-file record */
#endif
    case EXP_PDF:                                        /* the stream closed; its length, the font, the offsets */
#ifndef EXPORT_MODULE
        z_end(v);                                        /* (the compressed stream's last bytes, and its length) */
        if (v->real) { pdf_finish(v); break; }
#endif
        v->instream = 0;
        put(v, "\nendstream\nendobj\n");
        v->off[5] = v->tell(v); put(v, "5 0 obj\n<< /Type /Font /Subtype /Type1 /Name /F1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>\nendobj\n");
        v->off[6] = v->tell(v); put(v, "6 0 obj\n%ld\nendobj\n", v->len);
        xref = v->tell(v);
        put(v, "xref\n0 7\n0000000000 65535 f \n");
        for (k = 1; k <= 6; k++) put(v, "%010ld 00000 n \n", v->off[k]);
        put(v, "trailer\n<< /Size 7 /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n", xref);
        break;
    }
}

#ifndef FIELD_EDITION
/* a convex polygon filled: EPS and PDF their own fill; DXF a fan of SOLID triangles; HP-GL strokes across, a pen apart
   (plain HP-GL has no fill, as w_fill) */
static void w_span(void *ctx, int y, int xa, int xb) { vx *v = (vx *)ctx; put(v, "PU%d,%ld;PD%d,%ld;", xa, v->H - y, xb, v->H - y); }
static void w_poly(vx *v, const int *xy, int k, int col)
{
    int i;
    char a[16], b[16], d[16], e[16], f[16], g[16];
    if (k < 3) return;
    if (!(v->pend && v->col == col)) colour(v, col);     /* (the same colour: one more piece of the gathered path) */
    switch (v->fmt) {
    case EXP_EPS:
        put(v, v->pend ? "%d %ld moveto\n" : "newpath %d %ld moveto\n", xy[0], v->H - xy[1]);
        for (i = 1; i < k; i++) put(v, "%d %ld lineto\n", xy[2 * i], v->H - xy[2 * i + 1]);
        put(v, "closepath\n");
        v->pend = 1;
        break;
    case EXP_PDF:
        put(v, "%d %ld m\n", xy[0], v->H - xy[1]);
        for (i = 1; i < k; i++) put(v, "%d %ld l\n", xy[2 * i], v->H - xy[2 * i + 1]);
        put(v, "h\n");
        v->pend = 1;
        break;
    case EXP_HPGL: net_spans(xy, k, 8, w_span, v); put(v, "\n"); break;
#ifndef EXPORT_MODULE
    case EXP_WMF: {                                     /* POLYGON with a brush of the colour */
        int b = wbrush(v, col);
        wsel(v, b);
        wrec(v, 0x0324, 1 + 2L * k); wb16(v, k);
        for (i = 0; i < k; i++) { wb16(v, xy[2 * i]); wb16(v, xy[2 * i + 1]); }
        wsel(v, 0); wdel(v, b);
        break;
    }
#endif
    case EXP_DXF:
        for (i = 1; i + 1 < k; i++) {                    /* SOLID: three corners, the third twice (1 2 4 3) */
            cent(a, xy[0]); cent(b, v->H - xy[1]); cent(d, xy[2 * i]); cent(e, v->H - xy[2 * i + 1]); cent(f, xy[2 * i + 2]); cent(g, v->H - xy[2 * i + 3]);
            put(v, "0\nSOLID\n8\n%s\n10\n%s\n20\n%s\n30\n0.0\n11\n%s\n21\n%s\n31\n0.0\n", LAYER[col], a, b, d, e);
            put(v, "12\n%s\n22\n%s\n32\n0.0\n13\n%s\n23\n%s\n33\n0.0\n", f, g, f, g);
        }
        break;
    }
}
#endif

#ifndef EXPORT_MODULE
/* ---- STAR30 and STAR93: a canvas over the writer, and the file through stdio ---- */
static void x_line(canvas *c, int x0, int y0, int x1, int y1, int col) { w_line((vx *)c->ctx, x0, y0, x1, y1, col); }
static void x_dline(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off) { w_dline((vx *)c->ctx, x0, y0, x1, y1, col, on, off); }
static void x_circle(canvas *c, int x, int y, int r, int col) { w_circle((vx *)c->ctx, x, y, r, col); }
static void x_fill(canvas *c, int x0, int y0, int x1, int y1, int col) { w_fill((vx *)c->ctx, x0, y0, x1, y1, col); }
static void x_rect(canvas *c, int x0, int y0, int x1, int y1, int col) { w_rect((vx *)c->ctx, x0, y0, x1, y1, col); }
static void x_text(canvas *c, int x, int y, const char *s, int col, int tall) { (void)tall; w_text((vx *)c->ctx, x, y, s, col); }
#ifndef FIELD_EDITION
static void x_poly(canvas *c, const int *xy, int k, int col) { w_poly((vx *)c->ctx, xy, k, col); }
#endif
static void f_out(vx *v, const char *s, unsigned n) { fwrite(s, 1, n, (FILE *)v->f); }
static long f_tell(vx *v) { return ftell((FILE *)v->f); }

int net_export(const char *path, int fmt, const char *name, char *msg)
{
    vx v;
    canvas c;
    long W, H;
    int u, k;
    memset(&v, 0, sizeof v);
    if (fmt == EXP_PDFA && !pdfa_ready(&v, name, msg)) return 0;   /* (an archival PDF: its fonts, profile and data first) */
    if (fmt == EXP_PDFA) fmt = EXP_PDF;
    v.fmt = fmt; v.col = -1; v.out = f_out; v.tell = f_tell;
    if (!size_of(fmt, &W, &H, &u)) { strcpy(msg, "no such format"); return 0; }
    v.H = H; v.th = 14 * u; v.pw = u * 6 / 10 > 0 ? u * 6 / 10 : 1;
    if (!(v.f = file_open(path, "wb"))) { sprintf(msg, "can't write %s", path); return 0; }
    memset(&c, 0, sizeof c);
    c.ctx = &v; c.u = u; c.lh = v.th + 4 * u; c.cw = 8 * u;
    c.line = x_line; c.dline = x_dline; c.circle = x_circle; c.fill = x_fill; c.rect = x_rect; c.text = x_text;
#ifndef FIELD_EDITION
    c.poly = x_poly;
#endif
    head(&v, W, H, u, name);
    net_figure(&c, 0, 0, (int)W, (int)H, name, 0);
    tail(&v);
    if (fmt == EXP_WMF) {                                /* the metafile header's size, objects, largest record: known now */
        unsigned char h[10];
        long w = v.words;
        h[0] = (unsigned char)(w & 255); h[1] = (unsigned char)(w >> 8 & 255); h[2] = (unsigned char)(w >> 16 & 255); h[3] = (unsigned char)(w >> 24 & 255);
        h[4] = (unsigned char)v.nobj; h[5] = 0;
        w = v.maxrec;
        h[6] = (unsigned char)(w & 255); h[7] = (unsigned char)(w >> 8 & 255); h[8] = (unsigned char)(w >> 16 & 255); h[9] = (unsigned char)(w >> 24 & 255);
        fseek((FILE *)v.f, 22L + 6, SEEK_SET);
        fwrite(h, 1, 10, (FILE *)v.f);
    }
    for (k = 0; k < EXP_NFONT; k++)                      /* (each font let go: its source too -- exp_font(-1 - k)) */
        if (v.fstate[k] == 1) { ttf_src src = v.font[k].src; ttf_close(&v.font[k]); if (exp_font) exp_font(-1 - k, &src); }
    free(v.attach); free(v.icc);
    k = !ferror((FILE *)v.f);
    fclose((FILE *)v.f);
    if (!k) { sprintf(msg, "couldn't write %s", path); return 0; }
    sprintf(msg, v.pdfa ? "the net is in %s (archival: PDF/A-3, its data inside)" : "the net is in %s", path);
    return 1;
}

#else
/* ---- StarStereo 1.9's module: the core draws (the figure service), through a bridge canvas that calls these far
   functions (the sink); the file through the core's services ---- */
static vx X;
static const mod_svc __far *S;
static void m_out(vx *v, const char *s, unsigned n) { (void)v; S_WRITE(S, s, n); }
static long m_tell(vx *v) { (void)v; return S_TELL(S); }
void __far __loadds k_line(int x0, int y0, int x1, int y1, int col) { w_line(&X, x0, y0, x1, y1, col); }
void __far __loadds k_dline(int x0, int y0, int x1, int y1, int col, int on, int off) { w_dline(&X, x0, y0, x1, y1, col, on, off); }
void __far __loadds k_circle(int x, int y, int r, int col) { w_circle(&X, x, y, r, col); }
void __far __loadds k_fill(int x0, int y0, int x1, int y1, int col) { w_fill(&X, x0, y0, x1, y1, col); }
void __far __loadds k_rect(int x0, int y0, int x1, int y1, int col) { w_rect(&X, x0, y0, x1, y1, col); }
void __far __loadds k_text(int x, int y, const char __far *s, int col)
{
    static char t[200];
    int k = 0;
    while (*s && k < (int)sizeof t - 1) t[k++] = *s++;
    t[k] = 0;
    w_text(&X, x, y, t, col);
}

/* op: the format; arg: a mod_export. 0 written; 1 can't open, 2 a write failed, 3 no such format */
int __far __loadds mod_main(const mod_svc __far *svc, int op, void __far *arg)
{
    mod_export __far *e = (mod_export __far *)arg;
    mod_sink sink;
    long W, H;
    int u, k;
    char name[64];
    S = svc;
    if (svc->version != MOD_VERSION) return -1;
    if (!size_of(op, &W, &H, &u)) return 3;
    for (k = 0; e->name[k] && k < (int)sizeof name - 1; k++) name[k] = e->name[k];
    name[k] = 0;
    X.fmt = op; X.col = -1; X.out = m_out; X.tell = m_tell; X.H = H; X.th = 14 * u; X.len = 0; X.instream = 0;
    if (!S_OPEN(svc, e->path)) return 1;
    sink.line = k_line; sink.dline = k_dline; sink.circle = k_circle; sink.fill = k_fill; sink.rect = k_rect; sink.text = k_text;
    head(&X, W, H, u, name);
    S_FIGURE(svc, &sink, W, H, u, X.th, e->name);
    tail(&X);
    return S_CLOSE(svc) ? 0 : 2;
}
#endif
