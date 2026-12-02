/*
 * TTF.C -- a TrueType font read, and cut down to the glyphs a figure uses (TTF.H says what for). The tables, as the
 * TrueType and OpenType specifications lay them out: big-endian, 16- and 32-bit, glyphs found through loca and
 * drawn from glyf, characters mapped by cmap (format 4, the BMP; format 12, past it: an emoji).
 */
#include <stdlib.h>
#include <string.h>
#include "ttf.h"
#ifndef FIELD_EDITION
#include "fileio.h"
#endif

typedef unsigned long u32_;
static unsigned be16(const unsigned char *p) { return (unsigned)p[0] << 8 | p[1]; }
static int sbe16(const unsigned char *p) { unsigned v = be16(p); return v >= 0x8000U ? (int)((long)v - 0x10000L) : (int)v; }
static u32_ be32(const unsigned char *p) { return (u32_)p[0] << 24 | (u32_)p[1] << 16 | (u32_)p[2] << 8 | p[3]; }
static void put16(unsigned char *p, unsigned v) { p[0] = (unsigned char)(v >> 8); p[1] = (unsigned char)v; }
static void put32(unsigned char *p, u32_ v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }

#define T_HEAD TTAG('h', 'e', 'a', 'd')
#define T_HHEA TTAG('h', 'h', 'e', 'a')
#define T_HMTX TTAG('h', 'm', 't', 'x')
#define T_MAXP TTAG('m', 'a', 'x', 'p')
#define T_LOCA TTAG('l', 'o', 'c', 'a')
#define T_GLYF TTAG('g', 'l', 'y', 'f')
#define T_CMAP TTAG('c', 'm', 'a', 'p')
#define T_OS2  TTAG('O', 'S', '/', '2')
#define T_CVT  TTAG('c', 'v', 't', ' ')
#define T_FPGM TTAG('f', 'p', 'g', 'm')
#define T_PREP TTAG('p', 'r', 'e', 'p')

static long tlen(const ttf *f, ttag t) { return f->src.read(f->src.ctx, t, 0, 0, 0); }
static int rd(const ttf *f, ttag t, u32_ off, void *buf, u32_ len) { return f->src.read(f->src.ctx, t, off, buf, len) == (long)len; }

int ttf_open(ttf *f, const ttf_src *src)
{
    unsigned char h[54], b[36], m[6], os[96];
    unsigned char *cm;
    long n, osn;
    unsigned k, nt;
    u32_ best = 0, off;
    int bfmt = 0, bscore = 0;
    memset(f, 0, sizeof *f);
    f->src = *src;
    if (tlen(f, T_GLYF) <= 0 || tlen(f, T_LOCA) <= 0) return 0;          /* (CFF outlines, or bitmaps: not ours) */
    if (!rd(f, T_HEAD, 0, h, 54) || !rd(f, T_HHEA, 0, b, 36) || !rd(f, T_MAXP, 0, m, 6)) return 0;
    f->em = be16(h + 18);
    f->xmin = sbe16(h + 36); f->ymin = sbe16(h + 38); f->xmax = sbe16(h + 40); f->ymax = sbe16(h + 42);
    f->loca_long = sbe16(h + 50) != 0;
    f->ascent = sbe16(b + 4); f->descent = sbe16(b + 6); f->nhm = be16(b + 34);
    f->nglyphs = be16(m + 4);
    f->glyf_len = (u32_)tlen(f, T_GLYF);
    f->cap = f->ascent * 7 / 10;
    f->fstype = 0;
    osn = tlen(f, T_OS2);
    if (osn >= 10 && rd(f, T_OS2, 0, os, (u32_)(osn < 96 ? osn : 96))) {
        f->fstype = be16(os + 8);
        if (osn >= 90 && be16(os) >= 2) f->cap = sbe16(os + 88);
    }
    if (!f->em || !f->nglyphs || !f->nhm) return 0;
    /* the character map: Windows' Unicode (3,10: format 12, the whole of it; 3,1: format 4, the BMP), else Unicode's own */
    n = tlen(f, T_CMAP);
    if (n < 4 || !(cm = (unsigned char *)malloc((size_t)n))) return 0;
    if (!rd(f, T_CMAP, 0, cm, (u32_)n)) { free(cm); return 0; }
    nt = be16(cm + 2);
    for (k = 0; k < nt && 4 + 8 * (long)k + 8 <= n; k++) {
        unsigned pid = be16(cm + 4 + 8 * k), eid = be16(cm + 6 + 8 * k);
        int score;
        off = be32(cm + 8 + 8 * k);
        if (off + 4 > (u32_)n) continue;
        score = pid == 3 && eid == 10 ? 4 : pid == 0 && eid >= 4 ? 3 : pid == 3 && eid == 1 ? 2 : pid == 0 ? 1 : 0;
        if ((be16(cm + off) == 12 || be16(cm + off) == 4) && score > bscore) { bscore = score; best = off; bfmt = (int)be16(cm + off); }
    }
    if (!bscore) { free(cm); return 0; }
    f->cmap_len = bfmt == 12 ? be32(cm + best + 4) : be16(cm + best + 2);
    if (best + f->cmap_len > (u32_)n) f->cmap_len = (u32_)n - best;
    if (!(f->cmap = (unsigned char *)malloc((size_t)f->cmap_len))) { free(cm); return 0; }
    memcpy(f->cmap, cm + best, (size_t)f->cmap_len);
    f->cmap_fmt = bfmt;
    free(cm);
    return 1;
}
void ttf_close(ttf *f)
{
    free(f->cmap); free(f->sub_old); free(f->sub_cp);
    f->cmap = 0; f->sub_old = 0; f->sub_cp = 0; f->nsub = 0;
}

unsigned ttf_glyph(const ttf *f, unsigned long cp)
{
    const unsigned char *c = f->cmap;
    unsigned g = 0;
    if (!c) return 0;
    if (f->cmap_fmt == 12) {
        u32_ lo = 0, hi = be32(c + 12);
        if (16 + hi * 12 > f->cmap_len) hi = (f->cmap_len - 16) / 12;
        while (lo < hi) {                                /* (groups in order: halved) */
            u32_ mid = (lo + hi) / 2;
            const unsigned char *p = c + 16 + mid * 12;
            if (cp < be32(p)) hi = mid; else if (cp > be32(p + 4)) lo = mid + 1;
            else { g = (unsigned)(be32(p + 8) + (cp - be32(p))); break; }
        }
    } else if (cp < 0x10000UL) {
        unsigned seg2 = be16(c + 6), k, n = seg2 / 2;
        const unsigned char *end = c + 14, *start = c + 16 + seg2, *delta = c + 16 + 2 * seg2, *ro = c + 16 + 3 * seg2;
        if ((u32_)16 + 4 * (u32_)seg2 > f->cmap_len) return 0;
        for (k = 0; k < n; k++) if (cp <= be16(end + 2 * k)) break;
        if (k == n || cp < be16(start + 2 * k)) return 0;
        if (!be16(ro + 2 * k)) g = (unsigned)((cp + be16(delta + 2 * k)) & 0xFFFFU);
        else {
            u32_ at = (u32_)(ro + 2 * k - c) + be16(ro + 2 * k) + 2 * (cp - be16(start + 2 * k));
            if (at + 2 > f->cmap_len) return 0;
            g = be16(c + at);
            if (g) g = (g + be16(delta + 2 * k)) & 0xFFFFU;
        }
    }
    return g < f->nglyphs ? g : 0;
}

unsigned ttf_advance(const ttf *f, unsigned g)
{
    unsigned char b[2];
    return rd(f, T_HMTX, 4UL * (g < f->nhm ? g : f->nhm - 1), b, 2) ? be16(b) : f->em / 2;
}
static int lsb(const ttf *f, unsigned g)
{
    unsigned char b[2];
    if (g < f->nhm) return rd(f, T_HMTX, 4UL * g + 2, b, 2) ? sbe16(b) : 0;
    return rd(f, T_HMTX, 4UL * f->nhm + 2UL * (g - f->nhm), b, 2) ? sbe16(b) : 0;
}

int ttf_embed(const ttf *f)
{
    if ((f->fstype & 0x000F) == 0x0002 || (f->fstype & 0x0200)) return TTF_NO;   /* restricted; bitmaps only */
    return (f->fstype & 0x0100) ? TTF_WHOLE : TTF_SUBSET;
}

/* ---- a glyph's data (malloc'd; 0 and *len 0: an empty glyph, a space) ---- */
static unsigned char *glyph(const ttf *f, unsigned g, u32_ *len)
{
    unsigned char b[8], *d;
    u32_ a, z;
    *len = 0;
    if (g >= f->nglyphs) return 0;
    if (f->loca_long) { if (!rd(f, T_LOCA, 4UL * g, b, 8)) return 0; a = be32(b); z = be32(b + 4); }
    else { if (!rd(f, T_LOCA, 2UL * g, b, 4)) return 0; a = 2UL * be16(b); z = 2UL * be16(b + 2); }
    if (z <= a || z > f->glyf_len || z - a > 65536UL) return 0;
    if (!(d = (unsigned char *)malloc((size_t)(z - a)))) return 0;
    if (!rd(f, T_GLYF, a, d, z - a)) { free(d); return 0; }
    *len = z - a;
    return d;
}
/* a composite glyph's parts: each component's place in d (where its glyph number is), in turn; -1 when done */
static long part(const unsigned char *d, u32_ len, long at)
{
    unsigned fl;
    if (at < 0) { if (len < 10 || sbe16(d) >= 0) return -1; return 12; }   /* (the first: past the header, its flags) */
    if ((u32_)at + 2 > len) return -1;
    fl = be16(d + at - 2);
    if (!(fl & 0x0020)) return -1;                       /* MORE_COMPONENTS */
    at += 2 + ((fl & 0x0001) ? 4 : 2) + ((fl & 0x0008) ? 2 : (fl & 0x0040) ? 4 : (fl & 0x0080) ? 8 : 0);
    return (u32_)at + 2 <= len ? at + 2 : -1;
}

static int sub_add(ttf *f, unsigned g, unsigned long cp)
{
    unsigned k;
    if (!f->sub_old) {
        f->sub_old = (unsigned short *)malloc(TTF_MAXSUB * sizeof *f->sub_old);
        f->sub_cp = (unsigned long *)malloc(TTF_MAXSUB * sizeof *f->sub_cp);
        if (!f->sub_old || !f->sub_cp) { free(f->sub_old); free(f->sub_cp); f->sub_old = 0; f->sub_cp = 0; return -1; }
        f->sub_old[0] = 0; f->sub_cp[0] = 0; f->nsub = 1;   /* .notdef first */
    }
    for (k = 0; k < f->nsub; k++) if (f->sub_old[k] == g) { if (cp && !f->sub_cp[k]) f->sub_cp[k] = cp; return (int)k; }
    if (f->nsub >= TTF_MAXSUB) return -1;
    f->sub_old[f->nsub] = (unsigned short)g; f->sub_cp[f->nsub] = cp;
    return (int)f->nsub++;
}
unsigned ttf_use(ttf *f, unsigned long cp)
{
    unsigned g = ttf_glyph(f, cp);
    int k;
    if (!g) return 0;
    k = sub_add(f, g, cp);
    return k > 0 ? (unsigned)k : 0;
}

/* ---- the subset written ---- */
static u32_ sum(const unsigned char *p, u32_ n)        /* a table's checksum: its 32-bit words added (zero-padded) */
{
    u32_ s = 0, k;
    for (k = 0; k + 4 <= n; k += 4) s += be32(p + k);
    if (k < n) { unsigned char t[4]; memset(t, 0, 4); memcpy(t, p + k, (size_t)(n - k)); s += be32(t); }
    return s;
}
typedef struct { ttag tag; unsigned char *d; u32_ n; int own; } tbl;
static unsigned char *copy_table(const ttf *f, ttag t, u32_ *n)
{
    long k = tlen(f, t);
    unsigned char *d;
    *n = 0;
    if (k <= 0 || !(d = (unsigned char *)malloc((size_t)k))) return 0;
    if (!rd(f, t, 0, d, (u32_)k)) { free(d); return 0; }
    *n = (u32_)k;
    return d;
}
unsigned char *ttf_subset(ttf *f, unsigned long *len)
{
    tbl T[9];
    unsigned char *out = 0, *glyf = 0, *loca = 0, *hmtx = 0, *p;
    u32_ glen = 0, gcap = 0, at, total, k;
    unsigned i, nt = 0, sr, es;
    int ok = 1;
    *len = 0;
    if (sub_add(f, 0, 0) < 0) return 0;                  /* (.notdef, if nothing was used: an empty font still opens) */
    /* the composites' parts join the subset (the list grows as it is walked) */
    for (i = 0; i < f->nsub; i++) {
        u32_ n;
        unsigned char *d = glyph(f, f->sub_old[i], &n);
        long a;
        for (a = part(d, n, -1); d && a >= 0; a = part(d, n, a)) if (sub_add(f, be16(d + a), 0) < 0) ok = 0;
        free(d);
    }
    if (!ok) return 0;
    /* glyf, its parts renumbered; loca (long); hmtx (every glyph its own metric) */
    loca = (unsigned char *)malloc(4UL * (f->nsub + 1));
    hmtx = (unsigned char *)malloc(4UL * f->nsub);
    if (!loca || !hmtx) goto fail;
    for (i = 0; i < f->nsub; i++) {
        u32_ n;
        unsigned char *d = glyph(f, f->sub_old[i], &n);
        long a;
        put32(loca + 4 * i, glen);
        put16(hmtx + 4 * i, ttf_advance(f, f->sub_old[i])); put16(hmtx + 4 * i + 2, (unsigned)lsb(f, f->sub_old[i]) & 0xFFFFU);
        if (!d) continue;
        for (a = part(d, n, -1); a >= 0; a = part(d, n, a)) {   /* each part's number, the subset's */
            unsigned j, old = be16(d + a);
            for (j = 0; j < f->nsub && f->sub_old[j] != old; j++) ;
            put16(d + a, j < f->nsub ? j : 0);
        }
        if (glen + n + 3 > gcap) {
            unsigned char *g2;
            gcap = (glen + n + 3) * 2 + 1024;
            if (!(g2 = (unsigned char *)realloc(glyf, (size_t)gcap))) { free(d); goto fail; }
            glyf = g2;
        }
        memcpy(glyf + glen, d, (size_t)n); glen += n;
        while (glen & 3) glyf[glen++] = 0;               /* (each glyph on a 4-byte boundary) */
        free(d);
    }
    put32(loca + 4 * f->nsub, glen);
    if (!glyf && !(glyf = (unsigned char *)malloc(4))) goto fail;
    /* the tables, in their tags' order */
    T[nt].tag = T_CVT; T[nt].d = copy_table(f, T_CVT, &T[nt].n); T[nt].own = 1; if (T[nt].d) nt++;
    T[nt].tag = T_FPGM; T[nt].d = copy_table(f, T_FPGM, &T[nt].n); T[nt].own = 1; if (T[nt].d) nt++;
    T[nt].tag = T_GLYF; T[nt].d = glyf; T[nt].n = glen; T[nt].own = 0; nt++;
    T[nt].tag = T_HEAD; T[nt].d = copy_table(f, T_HEAD, &T[nt].n); T[nt].own = 1; if (!T[nt].d || T[nt].n < 54) goto fail; nt++;
    put32(T[nt - 1].d + 8, 0); put16(T[nt - 1].d + 50, 1);   /* (checkSumAdjustment: below; loca long) */
    T[nt].tag = T_HHEA; T[nt].d = copy_table(f, T_HHEA, &T[nt].n); T[nt].own = 1; if (!T[nt].d || T[nt].n < 36) goto fail; nt++;
    put16(T[nt - 1].d + 34, f->nsub);
    T[nt].tag = T_HMTX; T[nt].d = hmtx; T[nt].n = 4UL * f->nsub; T[nt].own = 0; nt++;
    T[nt].tag = T_LOCA; T[nt].d = loca; T[nt].n = 4UL * (f->nsub + 1); T[nt].own = 0; nt++;
    T[nt].tag = T_MAXP; T[nt].d = copy_table(f, T_MAXP, &T[nt].n); T[nt].own = 1; if (!T[nt].d || T[nt].n < 6) goto fail; nt++;
    put16(T[nt - 1].d + 4, f->nsub);
    T[nt].tag = T_PREP; T[nt].d = copy_table(f, T_PREP, &T[nt].n); T[nt].own = 1; if (T[nt].d) nt++;
    /* the file: the offset table, the directory, the tables each on a 4-byte boundary */
    total = 12 + 16UL * nt;
    for (i = 0; i < nt; i++) total += (T[i].n + 3) & ~3UL;
    if (!(out = (unsigned char *)malloc((size_t)total))) goto fail;
    memset(out, 0, (size_t)total);
    for (sr = 1, es = 0; sr * 2 <= nt; sr *= 2, es++) ;
    put32(out, 0x00010000UL); put16(out + 4, nt); put16(out + 6, sr * 16); put16(out + 8, es); put16(out + 10, nt * 16 - sr * 16);
    at = 12 + 16UL * nt;
    for (i = 0; i < nt; i++) {
        p = out + 12 + 16 * i;
        put32(p, T[i].tag); put32(p + 4, sum(T[i].d, T[i].n)); put32(p + 8, at); put32(p + 12, T[i].n);
        memcpy(out + at, T[i].d, (size_t)T[i].n);
        at += (T[i].n + 3) & ~3UL;
    }
    for (i = 0; i < nt; i++) if (T[i].tag == T_HEAD) {   /* the whole file's checksum, as head asks */
        k = be32(out + 12 + 16 * i + 8);
        put32(out + k + 8, 0xB1B0AFBAUL - sum(out, total));
    }
    *len = total;
    for (i = 0; i < nt; i++) if (T[i].own) free(T[i].d);
    free(glyf); free(loca); free(hmtx);
    return out;
fail:
    for (i = 0; i < nt; i++) if (T[i].own) free(T[i].d);
    free(glyf); free(loca); free(hmtx); free(out);
    return 0;
}

/* ---- a glyph's outline: TrueType's contours, on-curve points and off-curve ones (two off in a row: an on-curve point
   implied halfway), drawn through the pen; a composite's parts at their offsets ---- */
static int outline(const ttf *f, unsigned g, long dx, long dy, const ttf_pen *pen, int depth)
{
    u32_ n;
    unsigned char *d = glyph(f, g, &n);
    int nc, ok = 1;
    if (!d) return 1;                                    /* (an empty glyph: a space) */
    nc = sbe16(d);
    if (nc < 0) {                                        /* a composite: its parts, moved */
        long a;
        for (a = part(d, n, -1); a >= 0 && depth < 8; a = part(d, n, a)) {
            unsigned fl = be16(d + a - 2);
            long ox = 0, oy = 0;
            if (fl & 0x0002) {                           /* ARGS_ARE_XY_VALUES (a scale, rare in the faces we take: left out) */
                if (fl & 0x0001) { ox = sbe16(d + a + 2); oy = sbe16(d + a + 4); }
                else { ox = (signed char)d[a + 2]; oy = (signed char)d[a + 3]; }
            }
            outline(f, be16(d + a), dx + ox, dy + oy, pen, depth + 1);
        }
    } else if (nc > 0) {
        unsigned np, k, c, i0;
        const unsigned char *fl, *q;
        unsigned char *flags = 0;
        long *xs = 0, *ys = 0, v;
        u32_ at = 10 + 2UL * (unsigned)nc;
        if (at + 2 > n) { free(d); return 0; }
        np = be16(d + 10 + 2 * (nc - 1)) + 1;
        at += 2 + be16(d + at);                          /* (past the instructions) */
        flags = (unsigned char *)malloc(np); xs = (long *)malloc(np * sizeof *xs); ys = (long *)malloc(np * sizeof *ys);
        if (!flags || !xs || !ys || at > n) { ok = 0; goto done; }
        for (k = 0, fl = d + at; k < np; ) {             /* the flags, repeats unrolled */
            unsigned char f1;
            if (fl >= d + n) { ok = 0; goto done; }
            f1 = *fl++; flags[k++] = f1;
            if (f1 & 8) { unsigned r = fl < d + n ? *fl++ : 0; while (r-- && k < np) flags[k++] = f1; }
        }
        q = fl;
        for (k = 0, v = 0; k < np; k++) {                /* x: a byte (its sign in the flag) or a word, or the same */
            if (flags[k] & 2) { if (q >= d + n) { ok = 0; goto done; } v += (flags[k] & 16) ? *q : -(long)*q; q++; }
            else if (!(flags[k] & 16)) { if (q + 1 >= d + n) { ok = 0; goto done; } v += sbe16(q); q += 2; }
            xs[k] = v;
        }
        for (k = 0, v = 0; k < np; k++) {                /* y: the same, its own bits */
            if (flags[k] & 4) { if (q >= d + n) { ok = 0; goto done; } v += (flags[k] & 32) ? *q : -(long)*q; q++; }
            else if (!(flags[k] & 32)) { if (q + 1 >= d + n) { ok = 0; goto done; } v += sbe16(q); q += 2; }
            ys[k] = v;
        }
        for (c = 0, i0 = 0; c < (unsigned)nc; c++) {      /* each contour */
            unsigned i1 = be16(d + 10 + 2 * c), from, to, j;
            long sx, sy, ox = 0, oy = 0;
            int off = 0;                                 /* (an off-curve point waiting: ox, oy) */
            if (i1 < i0 || i1 >= np) { ok = 0; break; }
            /* where it starts: an on-curve point -- the first, else the last, else halfway between them; the rest
               visited in order */
            if (flags[i0] & 1) { sx = xs[i0]; sy = ys[i0]; from = i0 + 1; to = i1; }
            else if (flags[i1] & 1) { sx = xs[i1]; sy = ys[i1]; from = i0; to = i1 - 1; }
            else { sx = (xs[i0] + xs[i1]) / 2; sy = (ys[i0] + ys[i1]) / 2; from = i0; to = i1; }
            pen->move(pen->ctx, sx + dx, sy + dy);
            for (j = from; j <= to && j >= from; j++) {
                if (flags[j] & 1) {
                    if (off) pen->quad(pen->ctx, ox + dx, oy + dy, xs[j] + dx, ys[j] + dy);
                    else pen->line(pen->ctx, xs[j] + dx, ys[j] + dy);
                    off = 0;
                } else {
                    if (off) pen->quad(pen->ctx, ox + dx, oy + dy, (ox + xs[j]) / 2 + dx, (oy + ys[j]) / 2 + dy);
                    ox = xs[j]; oy = ys[j]; off = 1;
                }
            }
            if (off) pen->quad(pen->ctx, ox + dx, oy + dy, sx + dx, sy + dy);   /* back to the start */
            else pen->line(pen->ctx, sx + dx, sy + dy);
            pen->close(pen->ctx);
            i0 = i1 + 1;
        }
done:
        free(flags); free(xs); free(ys);
    }
    free(d);
    return ok;
}
int ttf_outline(const ttf *f, unsigned g, const ttf_pen *pen) { return outline(f, g, 0, 0, pen, 0); }

#ifndef FIELD_EDITION
/* ---- a .TTF (or the first face of a .TTC) on disk, as a source ---- */
typedef struct { FILE *fp; unsigned n; struct { ttag tag; u32_ off, len; } t[64]; } fsrc;
static long file_read(void *ctx, ttag tag, unsigned long off, void *buf, unsigned long len)
{
    fsrc *s = (fsrc *)ctx;
    unsigned k;
    for (k = 0; k < s->n && s->t[k].tag != tag; k++) ;
    if (k == s->n) return -1;
    if (!buf) return (long)s->t[k].len;
    if (off + len > s->t[k].len) return -1;
    if (fseek(s->fp, (long)(s->t[k].off + off), SEEK_SET)) return -1;
    return (long)fread(buf, 1, (size_t)len, s->fp);
}
int ttf_file_src(ttf_src *src, const char *path)
{
    unsigned char h[12], r[16];
    fsrc *s;
    unsigned k;
    long base = 0;
    const char *b;
    char *o;
    memset(src, 0, sizeof *src);
    if (!(s = (fsrc *)malloc(sizeof *s))) return 0;
    if (!(s->fp = file_open(path, "rb")) || fread(h, 1, 12, s->fp) != 12) { if (s->fp) fclose(s->fp); free(s); return 0; }
    if (be32(h) == TTAG('t', 't', 'c', 'f')) {            /* a collection: its first face */
        if (fread(r, 1, 4, s->fp) != 4) { fclose(s->fp); free(s); return 0; }
        base = (long)be32(r);
        if (fseek(s->fp, base, SEEK_SET) || fread(h, 1, 12, s->fp) != 12) { fclose(s->fp); free(s); return 0; }
    }
    s->n = be16(h + 4) < 64 ? be16(h + 4) : 64;
    for (k = 0; k < s->n; k++) {
        if (fread(r, 1, 16, s->fp) != 16) { fclose(s->fp); free(s); return 0; }
        s->t[k].tag = be32(r); s->t[k].off = be32(r + 8); s->t[k].len = be32(r + 12);
    }
    src->ctx = s; src->read = file_read;
    for (b = path + strlen(path); b > path && b[-1] != '\\' && b[-1] != '/' && b[-1] != ':'; b--) ;
    for (o = src->name; *b && *b != '.' && o < src->name + sizeof src->name - 1; b++)
        if ((*b >= 'A' && *b <= 'Z') || (*b >= 'a' && *b <= 'z') || (*b >= '0' && *b <= '9')) *o++ = *b;
    *o = 0;
    return 1;
}
void ttf_file_close(ttf_src *src)
{
    fsrc *s = (fsrc *)src->ctx;
    if (s) { fclose(s->fp); free(s); }
    src->ctx = 0;
}
#endif
