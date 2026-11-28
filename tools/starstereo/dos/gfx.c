/*
 * GFX.C -- the framebuffer, the lines and circles, the text, the PCX file.
 */
#include <stdlib.h>
#include <string.h>
#include "gfx.h"

extern const unsigned char font8x8[95][8];

int g_open(gfx *g, int w, int h)
{
    g->w = w; g->h = h; g->r2 = 0;
    g->px = (unsigned char *)malloc((size_t)w * h);
    if (!g->px) return 0;
    memset(g->px, 0, (size_t)w * h);
    return 1;
}
void g_close(gfx *g) { free(g->px); g->px = 0; }
void g_clear(gfx *g, int c) { memset(g->px, c, (size_t)g->w * g->h); }

void g_clip(gfx *g, int cx, int cy, int r) { g->cx = cx; g->cy = cy; g->r2 = (long)r * r; }

void g_pset(gfx *g, int x, int y, int c)
{
    if (g->r2 && (x - g->cx) * (x - g->cx) + (y - g->cy) * (y - g->cy) > g->r2) return;
    if (x >= 0 && y >= 0 && x < g->w && y < g->h) g->px[(long)y * g->w + x] = (unsigned char)c;
}

/* Bresenham; every pixel, or dashes of `on` pixels lit and `off` dark */
static void line_(gfx *g, int x0, int y0, int x1, int y1, int c, int on, int off)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2, k = 0;
    for (;;) {
        if (!off || k % (on + off) < on) g_pset(g, x0, y0, c);
        k++;
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
void g_line(gfx *g, int x0, int y0, int x1, int y1, int c) { line_(g, x0, y0, x1, y1, c, 1, 0); }
void g_dline(gfx *g, int x0, int y0, int x1, int y1, int c, int on, int off) { line_(g, x0, y0, x1, y1, c, on, off); }

/* the midpoint circle: eight octants at once */
void g_circle(gfx *g, int cx, int cy, int r, int c)
{
    int x = r, y = 0, d = 1 - r;
    while (x >= y) {
        g_pset(g, cx + x, cy + y, c); g_pset(g, cx - x, cy + y, c);
        g_pset(g, cx + x, cy - y, c); g_pset(g, cx - x, cy - y, c);
        g_pset(g, cx + y, cy + x, c); g_pset(g, cx - y, cy + x, c);
        g_pset(g, cx + y, cy - x, c); g_pset(g, cx - y, cy - x, c);
        y++;
        if (d < 0) d += 2 * y + 1;
        else { x--; d += 2 * (y - x) + 1; }
    }
}
void g_disc(gfx *g, int cx, int cy, int r, int c)
{
    int x, y;
    for (y = -r; y <= r; y++) for (x = -r; x <= r; x++) if (x * x + y * y <= r * r + r) g_pset(g, cx + x, cy + y, c);
}
void g_rect(gfx *g, int x0, int y0, int x1, int y1, int c)
{
    g_line(g, x0, y0, x1, y0, c); g_line(g, x1, y0, x1, y1, c);
    g_line(g, x1, y1, x0, y1, c); g_line(g, x0, y1, x0, y0, c);
}
void g_fill(gfx *g, int x0, int y0, int x1, int y1, int c)
{
    int y;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= g->w) x1 = g->w - 1;
    if (y1 >= g->h) y1 = g->h - 1;
    if (x1 < x0) return;
    for (y = y0; y <= y1; y++) memset(g->px + (long)y * g->w + x0, c, (size_t)(x1 - x0 + 1));
}

int g_text(gfx *g, int x, int y, const char *s, int c, int tall)
{
    int i, r, b, ch, n = (int)strlen(s), rows = tall ? 16 : 8;
    unsigned char *row, bits;
    /* wholly inside, nothing clipped (nearly always): straight into the rows -- a 386 draws a screen of text so */
    if (!g->r2 && x >= 0 && y >= 0 && x + 8 * n <= g->w && y + rows <= g->h) {
        for (i = 0; i < n; i++) {
            ch = (unsigned char)s[i];
            if (ch < 32 || ch > 126) ch = '?';
            for (r = 0; r < rows; r++) {
                bits = font8x8[ch - 32][tall ? r >> 1 : r];
                if (!bits) continue;
                row = g->px + (long)(y + r) * g->w + x + i * 8;
                for (b = 0; bits; b++, bits >>= 1) if (bits & 1) row[b] = (unsigned char)c;   /* stops at the last lit pixel */
            }
        }
        return x + n * 8;
    }
    for (i = 0; s[i]; i++) {
        ch = (unsigned char)s[i];
        if (ch < 32 || ch > 126) ch = '?';
        for (r = 0; r < 8; r++)
            for (b = 0; b < 8; b++)
                if (font8x8[ch - 32][r] & (1 << b)) {
                    g_pset(g, x + i * 8 + b, y + r * (tall ? 2 : 1), c);
                    if (tall) g_pset(g, x + i * 8 + b, y + r * 2 + 1, c);
                }
    }
    return x + i * 8;
}

/* PCX, version 5: 8 bits a pixel, run-length coded rows, a 256-colour palette
   at the end. Every paint program of the day reads it. */
static void put16(FILE *f, int v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }
int g_pcx(const gfx *g, const unsigned char *pal, FILE *f)
{
    unsigned char hdr[128];
    int y, x, run, c, bpl = (g->w + 1) & ~1;
    memset(hdr, 0, sizeof hdr);
    fputc(10, f); fputc(5, f); fputc(1, f); fputc(8, f);    /* ZSoft, v5, RLE, 8 bits */
    put16(f, 0); put16(f, 0); put16(f, g->w - 1); put16(f, g->h - 1);
    put16(f, 72); put16(f, 72);
    fwrite(hdr, 1, 48, f);                                    /* the 16-colour palette: unused */
    fputc(0, f); fputc(1, f);                                 /* reserved, one plane */
    put16(f, bpl); put16(f, 1);                               /* bytes a line, colour */
    fwrite(hdr, 1, 58, f);
    for (y = 0; y < g->h; y++) {
        const unsigned char *row = g->px + (long)y * g->w;
        for (x = 0; x < bpl; x += run) {
            c = x < g->w ? row[x] : 0;
            for (run = 1; run < 63 && x + run < bpl && (x + run < g->w ? row[x + run] : 0) == c; run++) ;
            if (run > 1 || c >= 0xC0) fputc(0xC0 | run, f);
            fputc(c, f);
        }
    }
    fputc(12, f);
    fwrite(pal, 1, 768, f);
    return !ferror(f);
}
