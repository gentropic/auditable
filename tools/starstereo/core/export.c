/*
 * EXPORT.C -- the net as a figure file, four ways, each a canvas over the same
 * net_figure() that draws the window: the engine draws, these only write.
 *
 *   EPS     Encapsulated PostScript 3.0 (1992) -- how a figure went to a journal
 *   PDF     PDF 1.0 (June 1993) -- one page, Helvetica, written by hand
 *   DXF     AutoCAD R12 (1992) DXF -- one CAD layer per element (GRATICULE,
 *           POLES, CONTOUR_1 ...), millimetres
 *   HP-GL   the pen plotter's language (1977) -- one pen per colour
 *
 * Every coordinate is an integer in the format's own fine unit (0.1 pt, 0.01
 * mm, the plotter's 0.025 mm): no floating point here either. Contours are cut
 * at the rim by the engine (these canvases have no clip).
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "export.h"

/* the paper palette (as the screens'), by role */
static const unsigned char RGB[NCOL][3] = {
    { 255, 255, 255 }, { 0, 0, 0 }, { 190, 190, 190 }, { 200, 0, 0 }, { 0, 70, 200 }, { 0, 130, 60 }, { 150, 0, 150 }, { 0, 0, 128 },
    { 255, 255, 255 }, { 255, 255, 0 }, { 0, 160, 160 }, { 0, 120, 200 }, { 230, 130, 0 }, { 200, 0, 0 }, { 110, 110, 110 }, { 0, 0, 160 },
    /* the layers' */ { 200, 0, 0 }, { 0, 70, 200 }, { 0, 130, 60 }, { 150, 0, 150 }, { 230, 130, 0 }, { 0, 160, 160 }, { 140, 80, 20 }, { 0, 0, 128 } };
/* DXF: a layer per role, coloured with the nearest of AutoCAD's colour index */
static const char *const LAYER[NCOL] = { "BACKGROUND", "NET", "GRATICULE", "POLES", "LINES", "GREAT_CIRCLES", "EIGENVECTORS", "BAR",
    "BAR_TEXT", "KEY", "CONTOUR_1", "CONTOUR_2", "CONTOUR_3", "CONTOUR_4", "NOTES", "HIGHLIGHT",
    "DATA_1", "DATA_2", "DATA_3", "DATA_4", "DATA_5", "DATA_6", "DATA_7", "DATA_8" };
static const int ACI[NCOL] = { 7, 7, 8, 1, 5, 3, 6, 5, 7, 2, 4, 150, 30, 1, 8, 5, 1, 5, 3, 6, 30, 4, 34, 170 };
/* HP-GL: a pen per role (1 black, 2 red, 3 green, 4 blue, 5 cyan, 6 magenta, 7 orange, 8 grey) */
static const int PEN[NCOL] = { 1, 1, 8, 2, 4, 3, 6, 4, 1, 7, 5, 4, 7, 2, 8, 4, 2, 4, 3, 6, 7, 5, 8, 1 };

typedef struct {
    FILE *f;
    int fmt;
    long H;                          /* the figure's height: the formats count y upwards */
    int col, th;                     /* the colour now set; the text's height */
    char *buf; long len, cap;        /* PDF: the page's content stream, before its length is known */
} vx;

static void put(vx *v, const char *fmt, ...)
{
    char t[300];
    va_list ap;
    long k;
    va_start(ap, fmt);
    vsprintf(t, fmt, ap);
    va_end(ap);
    if (v->fmt != EXP_PDF) { fputs(t, v->f); return; }
    k = (long)strlen(t);
    if (v->len + k + 1 > v->cap) {
        char *b = (char *)realloc(v->buf, (size_t)(v->cap = (v->cap + k + 1) * 2));
        if (!b) return;
        v->buf = b;
    }
    memcpy(v->buf + v->len, t, (size_t)k + 1); v->len += k;
}
/* "1.000" from 0..255, "12.34" from 1234 hundredths (signed): numbers as text without floating point */
static void unit3(char *s, int c) { long m = (long)c * 1000 / 255; sprintf(s, "%ld.%03ld", m / 1000, m % 1000); }
static void cent(char *s, long x) { sprintf(s, "%s%ld.%02ld", x < 0 ? "-" : "", (x < 0 ? -x : x) / 100, (x < 0 ? -x : x) % 100); }
static void colour(vx *v, int col)
{
    char r[8], g[8], b[8];
    if (v->col == col) return;
    v->col = col;
    if (v->fmt == EXP_HPGL) { put(v, "SP%d;", PEN[col]); return; }
    if (v->fmt == EXP_DXF) return;                       /* (DXF: the layer carries it) */
    unit3(r, RGB[col][0]); unit3(g, RGB[col][1]); unit3(b, RGB[col][2]);
    if (v->fmt == EXP_EPS) put(v, "%s %s %s setrgbcolor\n", r, g, b);
    else put(v, "%s %s %s RG %s %s %s rg\n", r, g, b, r, g, b);
}
/* a string for PostScript / PDF: ( ) \ escaped; else as it is */
static void str(vx *v, const char *s)
{
    char t[200], *o = t;
    for (; *s && o < t + sizeof t - 3; s++) { if (*s == '(' || *s == ')' || *s == '\\') *o++ = '\\'; *o++ = *s; }
    *o = 0;
    put(v, "(%s)", t);
}

static void x_line(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    vx *v = (vx *)c->ctx;
    long Y0 = v->H - y0, Y1 = v->H - y1;
    char a[16], b[16], d[16], e[16];
    colour(v, col);
    switch (v->fmt) {
    case EXP_EPS: put(v, "%d %ld %d %ld L\n", x1, Y1, x0, Y0); break;
    case EXP_PDF: put(v, "%d %ld m %d %ld l S\n", x0, Y0, x1, Y1); break;
    case EXP_HPGL: put(v, "PU%d,%ld;PD%d,%ld;\n", x0, Y0, x1, Y1); break;
    case EXP_DXF:
        cent(a, x0); cent(b, Y0); cent(d, x1); cent(e, Y1);
        put(v, "0\nLINE\n8\n%s\n10\n%s\n20\n%s\n30\n0.0\n11\n%s\n21\n%s\n31\n0.0\n", LAYER[col], a, b, d, e);
        break;
    }
}
static void x_dline(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off)
{
    long dx = x1 - x0, dy = y1 - y0, len = (long)isqrt32((u32)(dx * dx + dy * dy)), t, t1;
    if (len == 0 || on + off <= 0) { x_line(c, x0, y0, x1, y1, col); return; }
    for (t = 0; t < len; t += on + off) {
        t1 = t + on; if (t1 > len) t1 = len;
        x_line(c, (int)(x0 + dx * t / len), (int)(y0 + dy * t / len), (int)(x0 + dx * t1 / len), (int)(y0 + dy * t1 / len), col);
    }
}
static void x_circle(canvas *c, int x, int y, int r, int col)
{
    vx *v = (vx *)c->ctx;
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
    case EXP_DXF:
        cent(a, x); cent(b, Y); cent(d, r);
        put(v, "0\nCIRCLE\n8\n%s\n10\n%s\n20\n%s\n30\n0.0\n40\n%s\n", LAYER[col], a, b, d);
        break;
    }
}
static void x_fill(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    vx *v = (vx *)c->ctx;
    long Y0 = v->H - y1 - 1, Y1 = v->H - y0, w = x1 - x0 + 1, h = Y1 - Y0;
    char a[16], b[16], d[16], e[16];
    colour(v, col);
    switch (v->fmt) {
    case EXP_EPS: put(v, "%d %ld %ld %ld rectfill\n", x0, Y0, w, h); break;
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
static void x_rect(canvas *c, int x0, int y0, int x1, int y1, int col)
{
    x_line(c, x0, y0, x1, y0, col); x_line(c, x1, y0, x1, y1, col);
    x_line(c, x1, y1, x0, y1, col); x_line(c, x0, y1, x0, y0, col);
}
static void x_text(canvas *c, int x, int y, const char *s, int col, int tall)
{
    vx *v = (vx *)c->ctx;
    long base = v->H - (y + v->th * 8 / 10);            /* the canvas gives the top; these want the baseline */
    char a[16], b[16], d[16];
    (void)tall;
    colour(v, col);
    switch (v->fmt) {
    case EXP_EPS: put(v, "%d %ld moveto ", x, base); str(v, s); put(v, " show\n"); break;
    case EXP_PDF: put(v, "BT /F1 %d Tf %d %ld Td ", v->th, x, base); str(v, s); put(v, " Tj ET\n"); break;
    case EXP_HPGL: put(v, "PU%d,%ld;LB%s\003\n", x, base, s); break;
    case EXP_DXF:
        cent(a, x); cent(b, base); cent(d, v->th);
        put(v, "0\nTEXT\n8\n%s\n10\n%s\n20\n%s\n30\n0.0\n40\n%s\n1\n%s\n", col == C_INK ? "LABELS" : LAYER[col], a, b, d, s);
        break;
    }
}

int net_export(const char *path, int fmt, const char *name, char *msg)
{
    vx v;
    canvas c;
    long W, H, off[6], xref;
    int u, k;
    char t1[16], t2[16];
    memset(&v, 0, sizeof v);
    v.fmt = fmt; v.col = -1;
    /* the figure's size in the format's unit, and one screen pixel's worth (u) */
    switch (fmt) {
    case EXP_EPS: case EXP_PDF: W = 5600; H = 3920; u = 6; break;          /* 560 x 392 pt, in 0.1 pt */
    case EXP_DXF: W = 20000; H = 14000; u = 20; break;                       /* 200 x 140 mm, in 0.01 mm */
    case EXP_HPGL: W = 8000; H = 5600; u = 8; break;                         /* 200 x 140 mm, in 0.025 mm */
    default: strcpy(msg, "no such format"); return 0;
    }
    v.H = H; v.th = 14 * u;
    v.f = fopen(path, "wb");
    if (!v.f) { sprintf(msg, "can't write %s", path); return 0; }
    c.ctx = &v; c.u = u; c.mini = 0; c.tall = 0; c.lh = v.th + 4 * u; c.cw = 8 * u;
    c.line = x_line; c.dline = x_dline; c.circle = x_circle; c.fill = x_fill; c.rect = x_rect; c.text = x_text; c.clip = 0; c.twidth = 0;
    switch (fmt) {
    case EXP_EPS:
        put(&v, "%%!PS-Adobe-3.0 EPSF-3.0\n%%%%BoundingBox: 0 0 %ld %ld\n%%%%Title: %s\n%%%%Creator: StarStereo 93\n%%%%EndComments\n",
            W / 10, H / 10, name);
        put(&v, "gsave 0.1 0.1 scale 1 setlinecap 1 setlinejoin %d setlinewidth\n", u * 6 / 10 > 0 ? u * 6 / 10 : 1);
        put(&v, "/L { moveto lineto stroke } bind def\n/Helvetica findfont %d scalefont setfont\n", v.th);
        break;
    case EXP_PDF:
        put(&v, "0.1 0 0 0.1 0 0 cm 1 J 1 j %d w\n", u * 6 / 10 > 0 ? u * 6 / 10 : 1);
        break;
    case EXP_DXF:
        put(&v, "0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1009\n0\nENDSEC\n0\nSECTION\n2\nTABLES\n");
        put(&v, "0\nTABLE\n2\nLTYPE\n70\n1\n0\nLTYPE\n2\nCONTINUOUS\n70\n0\n3\nSolid line\n72\n65\n73\n0\n40\n0.0\n0\nENDTAB\n");
        put(&v, "0\nTABLE\n2\nLAYER\n70\n%d\n", NCOL + 1);
        for (k = 0; k < NCOL; k++) put(&v, "0\nLAYER\n2\n%s\n70\n0\n62\n%d\n6\nCONTINUOUS\n", LAYER[k], ACI[k]);
        put(&v, "0\nLAYER\n2\nLABELS\n70\n0\n62\n7\n6\nCONTINUOUS\n0\nENDTAB\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n");
        break;
    case EXP_HPGL:
        cent(t1, (long)v.th * 25 / 100 * 6 / 10); cent(t2, (long)v.th * 25 / 100);
        put(&v, "IN;SP1;SI%s,%s;\n", t1, t2);           /* (SI: the characters' width, height in cm) */
        break;
    }
    net_figure(&c, 0, 0, (int)W, (int)H, name, 0);
    switch (fmt) {
    case EXP_EPS: put(&v, "grestore\nshowpage\n%%%%EOF\n"); break;
    case EXP_DXF: put(&v, "0\nENDSEC\n0\nEOF\n"); break;
    case EXP_HPGL: put(&v, "PU;SP0;\n"); break;
    case EXP_PDF:                                       /* the page, then the objects around it, and their offsets */
        fputs("%PDF-1.0\n", v.f);
        off[1] = ftell(v.f); fputs("1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n", v.f);
        off[2] = ftell(v.f); fputs("2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n", v.f);
        off[3] = ftell(v.f);
        fprintf(v.f, "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %ld %ld] /Contents 4 0 R\n"
                     "   /Resources << /Font << /F1 5 0 R >> /ProcSet [/PDF /Text] >> >>\nendobj\n", W / 10, H / 10);
        off[4] = ftell(v.f);
        fprintf(v.f, "4 0 obj\n<< /Length %ld >>\nstream\n", v.len);
        fwrite(v.buf, 1, (size_t)v.len, v.f);
        fputs("\nendstream\nendobj\n", v.f);
        off[5] = ftell(v.f);
        fputs("5 0 obj\n<< /Type /Font /Subtype /Type1 /Name /F1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>\nendobj\n", v.f);
        xref = ftell(v.f);
        fputs("xref\n0 6\n0000000000 65535 f \n", v.f);
        for (k = 1; k <= 5; k++) fprintf(v.f, "%010ld 00000 n \n", off[k]);
        fprintf(v.f, "trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n", xref);
        free(v.buf);
        break;
    }
    k = !ferror(v.f);
    fclose(v.f);
    if (!k) { sprintf(msg, "couldn't write %s", path); return 0; }
    sprintf(msg, "the net is in %s", path);
    return 1;
}
