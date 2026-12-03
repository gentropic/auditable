/*
 * INFLATE.C -- deflate undone (see INFLATE.H).
 *
 * A Huffman code is kept as RFC 1951 builds it: how many codes of each length, and the symbols in code order. A
 * symbol is decoded a bit at a time -- the first codes of each length are consecutive numbers, so the code read so far
 * is either among this length's or not yet one (Mark Adler's puff decodes so: small, and every case checked). Slower
 * than tables, and far simpler to be sure of.
 */
#include <stdlib.h>
#include <string.h>
#include "deflate.h"                                     /* (crc32_update: a gzip file's check) */
#include "inflate.h"

#define MAXBITS   15
#define MAXLCODES 286
#define MAXDCODES 30
#define FIXLCODES 288

typedef struct { short count[MAXBITS + 1]; short symbol[FIXLCODES]; } huff;
typedef struct {
    const unsigned char *in;
    unsigned long n, pos;
    unsigned long bitbuf;
    int bitcnt;
    unsigned char *out;
    unsigned long outn, cap, most;
    int err;
} st;

static unsigned bits(st *s, int need)                    /* need bits, the first in the lowest; 0 and err when they run out */
{
    unsigned long v = s->bitbuf;
    while (s->bitcnt < need) {
        if (s->pos == s->n) { if (!s->err) s->err = INF_SHORT; return 0; }
        v |= (unsigned long)s->in[s->pos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = v >> need;
    s->bitcnt -= need;
    return (unsigned)(v & ((1UL << need) - 1));
}
static int put(st *s, unsigned char c)
{
    if (s->outn == s->cap) {
        unsigned long cap = s->cap ? s->cap * 2 : 4096;
        unsigned char *p;
        if (s->most && cap > s->most) cap = s->most;
        if (cap <= s->outn) { s->err = INF_BIG; return 0; }
        if (!(p = (unsigned char *)realloc(s->out, (size_t)cap))) { s->err = INF_MEMORY; return 0; }
        s->out = p; s->cap = cap;
    }
    s->out[s->outn++] = c;
    return 1;
}

/* the code from its lengths: <0 over-subscribed (more codes than lengths allow), 0 complete, >0 incomplete */
static int construct(huff *h, const short *len, int n)
{
    short offs[MAXBITS + 1];
    int sym, b, left;
    for (b = 0; b <= MAXBITS; b++) h->count[b] = 0;
    for (sym = 0; sym < n; sym++) h->count[len[sym]]++;
    if (h->count[0] == n) return 0;                      /* (no codes: complete, and decoding any is an error) */
    left = 1;
    for (b = 1; b <= MAXBITS; b++) { left <<= 1; left -= h->count[b]; if (left < 0) return left; }
    offs[1] = 0;
    for (b = 1; b < MAXBITS; b++) offs[b + 1] = (short)(offs[b] + h->count[b]);
    for (sym = 0; sym < n; sym++) if (len[sym]) h->symbol[offs[len[sym]]++] = (short)sym;
    return left;
}
static int decode(st *s, const huff *h)                  /* a symbol, or -1 (err set) */
{
    int code = 0, first = 0, index = 0, b, count;
    for (b = 1; b <= MAXBITS; b++) {
        code |= (int)bits(s, 1);
        if (s->err) return -1;
        count = h->count[b];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count; first += count;
        first <<= 1; code <<= 1;
    }
    s->err = INF_BAD;                                    /* (no code that long: the data isn't deflate's) */
    return -1;
}

static const short LBASE[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const short LEXT[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const short DBASE[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const short DEXT[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

static void codes(st *s, const huff *lc, const huff *dc)  /* a block's symbols, to its end */
{
    for (;;) {
        int sym = decode(s, lc);
        if (sym < 0) return;
        if (sym < 256) { if (!put(s, (unsigned char)sym)) return; continue; }
        if (sym == 256) return;
        sym -= 257;
        if (sym >= 29) { s->err = INF_BAD; return; }     /* (286, 287: in the fixed code, never used) */
        {   unsigned long len = (unsigned long)LBASE[sym] + bits(s, LEXT[sym]), dist;
            int d = decode(s, dc);
            if (s->err) return;
            if (d >= 30) { s->err = INF_BAD; return; }
            dist = (unsigned long)DBASE[d] + bits(s, DEXT[d]);
            if (s->err) return;
            if (dist > s->outn) { s->err = INF_BAD; return; }   /* (back before the start) */
            while (len--) if (!put(s, s->out[s->outn - dist])) return;
        }
    }
}
static void stored(st *s)
{
    unsigned len, nlen;
    s->bitbuf = 0; s->bitcnt = 0;                        /* (to the byte) */
    if (s->n - s->pos < 4) { s->err = INF_SHORT; return; }
    len = s->in[s->pos] | (unsigned)s->in[s->pos + 1] << 8; nlen = s->in[s->pos + 2] | (unsigned)s->in[s->pos + 3] << 8;
    s->pos += 4;
    if (len != (~nlen & 0xFFFFU)) { s->err = INF_BAD; return; }
    if (s->n - s->pos < len) { s->err = INF_SHORT; return; }
    while (len--) if (!put(s, s->in[s->pos++])) return;
}
static void fixed(st *s)
{
    static huff lc, dc;
    static int made = 0;
    if (!made) {
        short len[FIXLCODES];
        int i;
        for (i = 0; i < FIXLCODES; i++) len[i] = (short)(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
        construct(&lc, len, FIXLCODES);
        for (i = 0; i < MAXDCODES; i++) len[i] = 5;
        construct(&dc, len, MAXDCODES);
        made = 1;
    }
    codes(s, &lc, &dc);
}
static void dynamic(st *s)
{
    static const short ORDER[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    short len[MAXLCODES + MAXDCODES];
    huff lc, dc;
    int nlen, ndist, ncode, i, err;
    nlen = (int)bits(s, 5) + 257; ndist = (int)bits(s, 5) + 1; ncode = (int)bits(s, 4) + 4;
    if (s->err) return;
    if (nlen > MAXLCODES || ndist > MAXDCODES) { s->err = INF_BAD; return; }
    for (i = 0; i < 19; i++) len[ORDER[i]] = (short)(i < ncode ? bits(s, 3) : 0);
    if (s->err) return;
    if (construct(&lc, len, 19) != 0) { s->err = INF_BAD; return; }   /* (the code-length code: complete) */
    for (i = 0; i < nlen + ndist; ) {
        int sym = decode(s, &lc), rep;
        short v = 0;
        if (sym < 0) return;
        if (sym < 16) { len[i++] = (short)sym; continue; }
        if (sym == 16) { if (!i) { s->err = INF_BAD; return; } v = len[i - 1]; rep = 3 + (int)bits(s, 2); }
        else if (sym == 17) rep = 3 + (int)bits(s, 3);
        else rep = 11 + (int)bits(s, 7);
        if (s->err) return;
        if (i + rep > nlen + ndist) { s->err = INF_BAD; return; }
        while (rep--) len[i++] = v;
    }
    if (!len[256]) { s->err = INF_BAD; return; }        /* (a block with no end) */
    err = construct(&lc, len, nlen);                     /* (incomplete: only a lone code, of one bit) */
    if (err < 0 || (err > 0 && nlen - lc.count[0] != 1)) { s->err = INF_BAD; return; }
    err = construct(&dc, len + nlen, ndist);
    if (err < 0 || (err > 0 && ndist - dc.count[0] != 1)) { s->err = INF_BAD; return; }
    codes(s, &lc, &dc);
}
static void blocks(st *s)
{
    int last;
    do {
        int type;
        last = (int)bits(s, 1); type = (int)bits(s, 2);
        if (s->err) return;
        if (type == 0) stored(s); else if (type == 1) fixed(s); else if (type == 2) dynamic(s); else { s->err = INF_BAD; return; }
    } while (!last && !s->err);
}
static unsigned long be32(const unsigned char *p) { return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | p[3]; }
static unsigned long le32(const unsigned char *p) { return (unsigned long)p[3] << 24 | (unsigned long)p[2] << 16 | (unsigned long)p[1] << 8 | p[0]; }

int inflate_mem(const unsigned char *src, unsigned long n, int wrap, unsigned long most, unsigned char **out, unsigned long *outn)
{
    st s;
    memset(&s, 0, sizeof s);
    s.in = src; s.n = n; s.most = most;
    *out = 0; *outn = 0;
    if (wrap == INF_ZLIB) {                              /* CMF, FLG: deflate, a window of 32 KB at most, no dictionary */
        if (n < 2) return INF_SHORT;
        if ((src[0] & 15) != 8 || (src[0] >> 4) > 7 || ((unsigned)src[0] << 8 | src[1]) % 31 || (src[1] & 0x20)) return INF_BAD;
        s.pos = 2;
    } else if (wrap == INF_GZIP) {                       /* 31 139, deflate, the flags; the extras, the name and the
                                                            comment, the header's own check: skipped */
        int flg;
        if (n < 10) return INF_SHORT;
        if (src[0] != 31 || src[1] != 139 || src[2] != 8 || (src[3] & 0xE0)) return INF_BAD;
        flg = src[3]; s.pos = 10;
        if (flg & 4) { unsigned long x; if (n - s.pos < 2) return INF_SHORT; x = src[s.pos] | (unsigned long)src[s.pos + 1] << 8; s.pos += 2; if (n - s.pos < x) return INF_SHORT; s.pos += x; }
        if (flg & 8) { while (s.pos < n && src[s.pos]) s.pos++; if (s.pos++ >= n) return INF_SHORT; }
        if (flg & 16) { while (s.pos < n && src[s.pos]) s.pos++; if (s.pos++ >= n) return INF_SHORT; }
        if (flg & 2) { if (n - s.pos < 2) return INF_SHORT; s.pos += 2; }
    }
    blocks(&s);
    if (!s.err && wrap == INF_ZLIB) {                    /* Adler-32 of what came out, after the stream's last byte */
        unsigned long a = 1, b = 0, i;
        for (i = 0; i < s.outn; i++) { a = (a + s.out[i]) % 65521UL; b = (b + a) % 65521UL; }
        if (n - s.pos < 4) s.err = INF_SHORT;
        else if (be32(src + s.pos) != (b << 16 | a)) s.err = INF_CHECK;
    }
    if (!s.err && wrap == INF_GZIP) {                    /* CRC-32 and the size (mod 2^32) */
        if (n - s.pos < 8) s.err = INF_SHORT;
        else if (le32(src + s.pos) != crc32_update(0, s.out, s.outn) || le32(src + s.pos + 4) != (s.outn & 0xFFFFFFFFUL)) s.err = INF_CHECK;
    }
    if (s.err) { free(s.out); return s.err; }
    if (!s.out) s.out = (unsigned char *)malloc(1);      /* (nothing came out: still a buffer, to free) */
    if (!s.out) return INF_MEMORY;
    *out = s.out; *outn = s.outn;
    return INF_OK;
}
const char *inflate_why(int r)
{
    switch (r) {
    case INF_OK: return "ok";
    case INF_SHORT: return "the data ends too soon";
    case INF_BAD: return "not deflate's data (or damaged)";
    case INF_CHECK: return "the check doesn't match: damaged";
    case INF_MEMORY: return "no memory for what it unfolds to";
    case INF_BIG: return "it unfolds past the limit given";
    }
    return "?";
}
