/*
 * PNG.C -- pictures saved as PNG (see PNG.H). The chunks: IHDR, PLTE (a palette picture), the pixels in IDATs of up
 * to 8 KB each as the encoder makes them, IEND. A palette picture's rows go unfiltered (the PNG book's advice: its
 * bytes are indexes, not intensities); an RGB picture's each take the filter -- none, Sub or Up -- whose bytes, read
 * as signed, add up smallest (the book's heuristic, Paeth and Average left out).
 */
#include <stdlib.h>
#include <string.h>
#include "deflate.h"
#include "png.h"

#define IDATSZ 8192
typedef struct { FILE *f; int ok; unsigned n; unsigned char b[IDATSZ]; } pout;

static void be32(unsigned char *p, unsigned long v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }
static void chunk(pout *o, const char *type, const unsigned char *d, unsigned long n)
{
    unsigned char h[8], t[4];
    unsigned long crc;
    be32(h, n); memcpy(h + 4, type, 4);
    crc = crc32_update(0, h + 4, 4);
    crc = crc32_update(crc, d, n);
    be32(t, crc);
    if (fwrite(h, 1, 8, o->f) != 8 || (n && fwrite(d, 1, (size_t)n, o->f) != (size_t)n) || fwrite(t, 1, 4, o->f) != 4) o->ok = 0;
}
static void idat_sink(void *ctx, const unsigned char *p, unsigned n)
{
    pout *o = (pout *)ctx;
    while (n) {
        unsigned k = IDATSZ - o->n < n ? IDATSZ - o->n : n;
        memcpy(o->b + o->n, p, k); o->n += k; p += k; n -= k;
        if (o->n == IDATSZ) { chunk(o, "IDAT", o->b, o->n); o->n = 0; }
    }
}
/* the signature and IHDR */
static void start(pout *o, FILE *f, int w, int h, int ctype)
{
    static const unsigned char SIG[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    unsigned char ih[13];
    o->f = f; o->ok = 1; o->n = 0;
    if (fwrite(SIG, 1, 8, f) != 8) o->ok = 0;
    be32(ih, (unsigned long)w); be32(ih + 4, (unsigned long)h);
    ih[8] = 8; ih[9] = (unsigned char)ctype; ih[10] = ih[11] = ih[12] = 0;   /* 8 bits; deflate, adaptive filters, no interlace */
    chunk(o, "IHDR", ih, 13);
}
static int finish(pout *o, defl *z)
{
    defl_end(z);
    if (o->n) chunk(o, "IDAT", o->b, o->n);
    chunk(o, "IEND", 0, 0);
    return o->ok;
}

int png_write8(FILE *f, int w, int h, const unsigned char *px, long stride, const unsigned char *pal, int n)
{
    pout *o = (pout *)malloc(sizeof *o);
    defl *z;
    int y, ok;
    unsigned char zero = 0;
    if (!o) return 0;
    {   int m = 0, x;                          /* the palette only as far as the pixels use it (STAR30's has 256) */
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) if (px[(long)y * stride + x] >= m) m = px[(long)y * stride + x] + 1;
        if (m < n) n = m ? m : 1;
    }
    start(o, f, w, h, 3);
    chunk(o, "PLTE", pal, (unsigned long)n * 3);
    if (!(z = defl_new(idat_sink, o))) { free(o); return 0; }
    for (y = 0; y < h; y++) { defl_write(z, &zero, 1); defl_write(z, px + (long)y * stride, (unsigned long)w); }
    ok = finish(o, z);
    free(o);
    return ok;
}

/* ---- an RGB picture: its colours counted first (a hash of 4096 places), a palette if they're 256 or fewer ---- */
#define CH 4096
static unsigned long rgb_at(const unsigned char *p, int bgr) { return bgr ? (unsigned long)p[2] << 16 | (unsigned long)p[1] << 8 | p[0] : (unsigned long)p[0] << 16 | (unsigned long)p[1] << 8 | p[2]; }
/* the colour's index, added if new (-1: a 257th) */
static int colour(unsigned long *key, unsigned char *idx, int *n, unsigned long c)
{
    unsigned h = (unsigned)((c * 2654435761UL) >> 12) & (CH - 1);
    while (key[h]) { if (key[h] == c + 1) return idx[h]; h = (h + 1) & (CH - 1); }
    if (*n == 256) return -1;
    key[h] = c + 1; idx[h] = (unsigned char)*n;
    return (*n)++;
}
static const unsigned char *row_of(const unsigned char *px, long stride, int h, int y, int up) { return px + (long)(up ? h - 1 - y : y) * stride; }

int png_write_rgb(FILE *f, int w, int h, const unsigned char *px, long stride, int bgr, int up)
{
    unsigned long *key = (unsigned long *)calloc(CH, sizeof *key);
    unsigned char *idx = (unsigned char *)malloc(CH), *buf;
    unsigned char pal[256 * 3];
    long rb = (long)w * 3 + 1;
    int n = 0, x, y, ok, paletted = 1;
    pout *o;
    defl *z;
    if (!key || !idx) { free(key); free(idx); return 0; }
    for (y = 0; y < h && paletted; y++) {
        const unsigned char *r = row_of(px, stride, h, y, up);
        for (x = 0; x < w; x++) if (colour(key, idx, &n, rgb_at(r + x * 3, bgr)) < 0) { paletted = 0; break; }
    }
    if (paletted) {
        for (x = 0; x < CH; x++) if (key[x]) { unsigned long c = key[x] - 1; int i = idx[x]; pal[i * 3] = (unsigned char)(c >> 16); pal[i * 3 + 1] = (unsigned char)(c >> 8); pal[i * 3 + 2] = (unsigned char)c; }
        buf = (unsigned char *)malloc((size_t)w + 1);
    } else buf = (unsigned char *)malloc((size_t)rb * 5);   /* this row, the one above, and the three filtered */
    o = (pout *)malloc(sizeof *o);
    if (!buf || !o) { free(key); free(idx); free(buf); free(o); return 0; }
    start(o, f, w, h, paletted ? 3 : 2);
    if (paletted) chunk(o, "PLTE", pal, (unsigned long)n * 3);
    if (!(z = defl_new(idat_sink, o))) { free(key); free(idx); free(buf); free(o); return 0; }
    if (paletted) {
        buf[0] = 0;
        for (y = 0; y < h; y++) {
            const unsigned char *r = row_of(px, stride, h, y, up);
            for (x = 0; x < w; x++) buf[1 + x] = (unsigned char)colour(key, idx, &n, rgb_at(r + x * 3, bgr));
            defl_write(z, buf, (unsigned long)w + 1);
        }
    } else {
        unsigned char *cur = buf, *above = buf + rb, *flt = buf + 2 * rb;
        long i, k;
        memset(above, 0, (size_t)rb);
        for (y = 0; y < h; y++) {
            const unsigned char *r = row_of(px, stride, h, y, up);
            int pick = 0;
            unsigned long sum[3] = { 0, 0, 0 };
            for (x = 0; x < w; x++) { unsigned long c = rgb_at(r + x * 3, bgr); cur[1 + x * 3] = (unsigned char)(c >> 16); cur[2 + x * 3] = (unsigned char)(c >> 8); cur[3 + x * 3] = (unsigned char)c; }
            for (k = 0; k < 3; k++) {              /* none, Sub, Up: each row filtered, its bytes' size summed */
                unsigned char *d = flt + k * rb;
                d[0] = (unsigned char)k;
                for (i = 1; i < rb; i++) {
                    int v = cur[i] - (k == 1 ? (i > 3 ? cur[i - 3] : 0) : k == 2 ? above[i] : 0);
                    d[i] = (unsigned char)v;
                    sum[k] += (unsigned long)(d[i] < 128 ? d[i] : 256 - d[i]);
                }
                if (sum[k] < sum[pick]) pick = (int)k;
            }
            defl_write(z, flt + pick * rb, (unsigned long)rb);
            { unsigned char *t = above; above = cur; cur = t; }
        }
    }
    ok = finish(o, z);
    free(key); free(idx); free(buf); free(o);
    return ok;
}
