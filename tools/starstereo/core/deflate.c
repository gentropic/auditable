/*
 * DEFLATE.C -- a deflate encoder in a zlib wrapper (see DEFLATE.H).
 *
 * The window is 64 KB, the last 32 KB of input kept behind the place being coded and as much ahead as has come
 * in; when the place reaches the top, the upper half slides down (and every position remembered with it). head[h]
 * is the latest place whose three bytes hash to h, prev[place & WMASK] the place before it with the same hash: a
 * chain from the newest back. Position 0 is "none" (a byte at the very bottom is never matched: as zlib does).
 *
 * What LZ77 finds -- a byte, or a match's length and distance -- is kept as symbols, 16 K of them a block (a block
 * also ends before the window slides, so its bytes are still there to be stored). Each block is then written the
 * cheapest of deflate's three ways, its cost in bits counted exactly: stored (the bytes as they are: noise), the
 * fixed Huffman codes, or codes of its own (Huffman's, 1952, from the block's counts, at most 15 bits long; their
 * lengths sent run-length coded under a code of their own, at most 7: PKZIP 2's "dynamic" blocks, 1993).
 */
#include <stdlib.h>
#include <string.h>
#include "deflate.h"

#define WSIZE     32768U
#define WMASK     (WSIZE - 1)
#define HBITS     15
#define HSIZE     (1U << HBITS)
#define HMASK     (HSIZE - 1)
#define MINM      3
#define MAXM      258
#define LOOK      (MAXM + MINM + 1)           /* the lookahead coding wants ahead of it (all but at the end) */
#define CHAIN     48                          /* places tried along a chain */
#define NICE      128                         /* a match this long is long enough: stop looking */
#define OUTSZ     4096
#define NSYM      16384                       /* symbols a block */
#define NL        286                         /* literal/length codes used (of 288) */
#define ND        30                          /* distance codes */
#define NC        19                          /* code-length codes */

struct defl {
    unsigned char win[2 * WSIZE];
    unsigned short head[HSIZE], prev[WSIZE];
    unsigned at, ahead;                       /* the place being coded; the bytes in the window from it on */
    unsigned blk;                             /* where the block being gathered starts, in the window */
    unsigned short sl[NSYM], sd[NSYM];        /* the block's symbols: a byte (sd 0), or 256 + a length and its distance */
    unsigned nsym;
    unsigned long bits;                       /* bits waiting, the first in the lowest */
    int nbits;
    unsigned long a1, a2;                     /* Adler-32's two sums */
    unsigned char out[OUTSZ];
    unsigned nout;
    defl_sink sink;
    void *ctx;
};

/* ---- the bits out: deflate writes them from the lowest of each byte; a Huffman code goes in from its top bit, so
   the codes are kept reversed ---- */
static void flush_out(defl *z) { if (z->nout) { z->sink(z->ctx, z->out, z->nout); z->nout = 0; } }
static void put_byte(defl *z, unsigned b) { z->out[z->nout++] = (unsigned char)b; if (z->nout == OUTSZ) flush_out(z); }
static void put_bits(defl *z, unsigned long v, int n)            /* n up to 16 */
{
    z->bits |= v << z->nbits;
    z->nbits += n;
    while (z->nbits >= 8) { put_byte(z, (unsigned)(z->bits & 0xFF)); z->bits >>= 8; z->nbits -= 8; }
}

static const unsigned short LBASE[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const unsigned char LEXTRA[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const unsigned short DBASE[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const unsigned char DEXTRA[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
static const unsigned char ORDER[NC] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
static int lcode(unsigned len) { int c = 28; while (LBASE[c] > len) c--; return c; }
static int dcode(unsigned dist) { int d = 29; while (DBASE[d] > dist) d--; return d; }

/* ---- Huffman: code lengths from counts, no longer than `most` (too long: the counts halved, kept above 0, and the
   tree built again -- the rare case, a little short of the best); then canonical codes from the lengths ---- */
static void huff_lengths(const unsigned long *freq, int n, int most, unsigned char *len)
{
    unsigned long f[NL], w[2 * NL];
    int up[2 * NL], live[NL], i, nl, m, deep;
    for (i = 0; i < n; i++) f[i] = freq[i];
    for (;;) {
        for (i = 0, m = 0; i < n; i++) { len[i] = 0; if (f[i]) { w[m] = f[i]; up[m] = -1; live[m] = m; m++; } }
        if (m < 2) {                              /* one symbol or none: a code of one bit, and a second beside it
                                                     (a complete code: what every decoder takes) */
            for (i = 0; i < n; i++) if (f[i]) len[i] = 1;
            for (i = 0, nl = m; i < n && nl < 2; i++) if (!len[i]) { len[i] = 1; nl++; }
            return;
        }
        nl = m;                                   /* nl live nodes (live[]); new nodes from m on */
        {   int k = m;
            while (nl > 1) {
                int a = 0, b = 1, j;
                if (w[live[b]] < w[live[a]]) { a = 1; b = 0; }
                for (j = 2; j < nl; j++) {
                    if (w[live[j]] < w[live[a]]) { b = a; a = j; } else if (w[live[j]] < w[live[b]]) b = j;
                }
                w[k] = w[live[a]] + w[live[b]]; up[k] = -1;
                up[live[a]] = k; up[live[b]] = k;
                if (a > b) { j = a; a = b; b = j; }
                live[a] = k; live[b] = live[--nl];
                k++;
            }
        }
        deep = 0;
        for (i = 0, m = 0; i < n; i++) if (f[i]) {
            int d = 0, p = m++;
            while (up[p] >= 0) { p = up[p]; d++; }
            len[i] = (unsigned char)d;
            if (d > deep) deep = d;
        }
        if (deep <= most) return;
        for (i = 0; i < n; i++) if (f[i]) f[i] = f[i] / 2 + 1;
    }
}
static void huff_codes(const unsigned char *len, int n, unsigned short *code)   /* canonical, each reversed */
{
    unsigned short count[16], next[16];
    unsigned c = 0;
    int i, b;
    memset(count, 0, sizeof count);
    for (i = 0; i < n; i++) count[len[i]]++;
    count[0] = 0;
    for (b = 1; b < 16; b++) { c = (c + count[b - 1]) << 1; next[b] = (unsigned short)c; }
    for (i = 0; i < n; i++) if (len[i]) {
        unsigned v = next[len[i]]++, r = 0;
        for (b = 0; b < len[i]; b++) { r = (r << 1) | (v & 1); v >>= 1; }
        code[i] = (unsigned short)r;
    }
}

/* the fixed codes (RFC 1951 3.2.6): made once, the same way */
static unsigned char FLL[288], FDL[ND];
static unsigned short FLC[288], FDC[ND];
static void fixed_codes(void)
{
    int i;
    if (FLL[0]) return;
    for (i = 0; i < 288; i++) FLL[i] = (unsigned char)(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
    for (i = 0; i < ND; i++) FDL[i] = 5;
    huff_codes(FLL, 288, FLC); huff_codes(FDL, ND, FDC);
}

/* the block's data in bits, under codes of these lengths */
static unsigned long data_bits(const unsigned long *lf, const unsigned long *df, const unsigned char *ll, const unsigned char *dl)
{
    unsigned long b = 0;
    int i;
    for (i = 0; i < NL; i++) b += lf[i] * (ll[i] + (i > 256 ? LEXTRA[i - 257] : 0));
    for (i = 0; i < ND; i++) b += df[i] * (dl[i] + DEXTRA[i]);
    return b;
}
static void put_data(defl *z, const unsigned char *ll, const unsigned short *lc, const unsigned char *dl, const unsigned short *dc)
{
    unsigned k;
    for (k = 0; k < z->nsym; k++) {
        unsigned s = z->sl[k];
        if (!z->sd[k]) { put_bits(z, lc[s], ll[s]); continue; }
        {   unsigned len = s - 256, dist = z->sd[k];
            int c = lcode(len), d = dcode(dist);
            put_bits(z, lc[257 + c], ll[257 + c]);
            if (LEXTRA[c]) put_bits(z, len - LBASE[c], LEXTRA[c]);
            put_bits(z, dc[d], dl[d]);
            if (DEXTRA[d]) put_bits(z, dist - DBASE[d], DEXTRA[d]);
        }
    }
    put_bits(z, lc[256], ll[256]);                /* the block's end */
}

/* the block gathered, written the cheapest way; last: the stream's last block */
static void flush_block(defl *z, int last)
{
    unsigned long lf[NL], df[ND], cf[NC], fixed, dyn, stored;
    unsigned char ll[NL], dl[ND], cl[NC], seq[NL + ND], rc[NL + ND], rx[NL + ND];
    unsigned short lc[NL], dc[ND], cc[NC];
    unsigned n = z->at - z->blk, k;
    int hlit, hdist, hclen, nseq = 0, nrle = 0, i;
    fixed_codes();
    memset(lf, 0, sizeof lf); memset(df, 0, sizeof df); memset(cf, 0, sizeof cf);
    for (k = 0; k < z->nsym; k++) {
        if (!z->sd[k]) lf[z->sl[k]]++;
        else { lf[257 + lcode(z->sl[k] - 256u)]++; df[dcode(z->sd[k])]++; }
    }
    lf[256] = 1;
    huff_lengths(lf, NL, 15, ll); huff_lengths(df, ND, 15, dl);
    /* the lengths, literal/length then distance, as one sequence, run-length coded: 16 the last length again 3-6
       times, 17 zeros 3-10, 18 zeros 11-138 */
    for (hlit = NL; hlit > 257 && !ll[hlit - 1]; hlit--) ;
    for (hdist = ND; hdist > 1 && !dl[hdist - 1]; hdist--) ;
    for (i = 0; i < hlit; i++) seq[nseq++] = ll[i];
    for (i = 0; i < hdist; i++) seq[nseq++] = dl[i];
    for (i = 0; i < nseq; ) {
        int v = seq[i], r = 1;
        while (i + r < nseq && seq[i + r] == v) r++;
        i += r;
        if (!v) {
            while (r >= 11) { int t = r < 138 ? r : 138; rc[nrle] = 18; rx[nrle++] = (unsigned char)(t - 11); r -= t; }
            if (r >= 3) { rc[nrle] = 17; rx[nrle++] = (unsigned char)(r - 3); r = 0; }
        } else {
            rc[nrle] = (unsigned char)v; rx[nrle++] = 0; r--;
            while (r >= 3) { int t = r < 6 ? r : 6; rc[nrle] = 16; rx[nrle++] = (unsigned char)(t - 3); r -= t; }
        }
        while (r-- > 0) { rc[nrle] = (unsigned char)v; rx[nrle++] = 0; }
    }
    for (i = 0; i < nrle; i++) cf[rc[i]]++;
    huff_lengths(cf, NC, 7, cl);
    for (hclen = NC; hclen > 4 && !cl[ORDER[hclen - 1]]; hclen--) ;
    huff_codes(ll, NL, lc); huff_codes(dl, ND, dc); huff_codes(cl, NC, cc);
    /* what each way costs, in bits */
    dyn = 3 + 5 + 5 + 4 + 3UL * (unsigned)hclen + data_bits(lf, df, ll, dl);
    for (i = 0; i < nrle; i++) dyn += cl[rc[i]] + (rc[i] == 16 ? 2 : rc[i] == 17 ? 3 : rc[i] == 18 ? 7 : 0);
    fixed = 3 + data_bits(lf, df, FLL, FDL);
    stored = 3 + (unsigned long)((8 - (z->nbits + 3) % 8) % 8) + 32 + 8UL * n;   /* (a stored block holds at most
                                                     65 535 bytes; one here at most the window less its lookahead) */
    if (stored <= fixed && stored <= dyn) {
        put_bits(z, (unsigned)last, 1); put_bits(z, 0, 2);
        if (z->nbits) put_bits(z, 0, 8 - z->nbits);
        put_byte(z, n & 0xFF); put_byte(z, n >> 8 & 0xFF); put_byte(z, ~n & 0xFF); put_byte(z, ~n >> 8 & 0xFF);
        for (k = 0; k < n; k++) put_byte(z, z->win[z->blk + k]);
    } else if (fixed <= dyn) {
        put_bits(z, (unsigned)last, 1); put_bits(z, 1, 2);
        put_data(z, FLL, FLC, FDL, FDC);
    } else {
        put_bits(z, (unsigned)last, 1); put_bits(z, 2, 2);
        put_bits(z, (unsigned)(hlit - 257), 5); put_bits(z, (unsigned)(hdist - 1), 5); put_bits(z, (unsigned)(hclen - 4), 4);
        for (i = 0; i < hclen; i++) put_bits(z, cl[ORDER[i]], 3);
        for (i = 0; i < nrle; i++) {
            put_bits(z, cc[rc[i]], cl[rc[i]]);
            if (rc[i] == 16) put_bits(z, rx[i], 2); else if (rc[i] == 17) put_bits(z, rx[i], 3); else if (rc[i] == 18) put_bits(z, rx[i], 7);
        }
        put_data(z, ll, lc, dl, dc);
    }
    z->nsym = 0; z->blk = z->at;
}

/* ---- the matches ---- */
static unsigned hash3(const unsigned char *p) { return ((unsigned)p[0] << 10 ^ (unsigned)p[1] << 5 ^ p[2]) & HMASK; }
static void insert(defl *z, unsigned s)                          /* s into its chain (three bytes there to hash) */
{
    unsigned h = hash3(z->win + s);
    z->prev[s & WMASK] = z->head[h];
    z->head[h] = (unsigned short)s;
}
/* the longest match for the place at, from the chain its hash starts (at already inserted: the chain after it) */
static unsigned longest(defl *z, unsigned *dist)
{
    /* back less than WSIZE: a place WSIZE back shares its prev slot with this one, just overwritten (and the window
       always holds what's that far back, the bottom place apart) */
    unsigned s = z->at, cur = z->prev[s & WMASK], best = MINM - 1, limit = s >= WSIZE ? s - WSIZE : 0;
    unsigned most = z->ahead < MAXM ? z->ahead : MAXM;
    int chain = CHAIN;
    const unsigned char *here = z->win + s;
    while (cur > limit && cur && chain--) {
        const unsigned char *there = z->win + cur;
        if (there[best] == here[best] && there[0] == here[0] && there[1] == here[1]) {
            unsigned n = 2;
            while (n < most && there[n] == here[n]) n++;
            if (n > best) { best = n; *dist = s - cur; if (n >= most || n >= NICE) break; }
        }
        cur = z->prev[cur & WMASK];
    }
    return best >= MINM ? best : 0;
}
/* code what's in the window, down to `keep` bytes ahead (LOOK while more may come; 0 at the end) */
static void code(defl *z, unsigned keep)
{
    while (z->ahead > keep) {
        unsigned len = 0, dist = 0;
        if (z->ahead >= MINM) { insert(z, z->at); len = longest(z, &dist); }
        if (len) {
            unsigned k;
            z->sl[z->nsym] = (unsigned short)(256 + len); z->sd[z->nsym++] = (unsigned short)dist;
            for (k = 1; k < len; k++) if (z->ahead - k >= MINM) insert(z, z->at + k);   /* (the places the match covers) */
            z->at += len; z->ahead -= len;
        } else {
            z->sl[z->nsym] = z->win[z->at]; z->sd[z->nsym++] = 0;
            z->at++; z->ahead--;
        }
        if (z->nsym == NSYM) flush_block(z, 0);
    }
}
static void slide(defl *z)                                       /* the upper half down: positions WSIZE fewer */
{
    unsigned i;
    if (z->nsym) flush_block(z, 0);           /* (the block's bytes, while they're here: stored, it needs them) */
    memmove(z->win, z->win + WSIZE, WSIZE);
    z->at -= WSIZE; z->blk = z->at;
    for (i = 0; i < HSIZE; i++) z->head[i] = (unsigned short)(z->head[i] >= WSIZE ? z->head[i] - WSIZE : 0);
    for (i = 0; i < WSIZE; i++) z->prev[i] = (unsigned short)(z->prev[i] >= WSIZE ? z->prev[i] - WSIZE : 0);
}

defl *defl_new(defl_sink sink, void *ctx)
{
    defl *z = (defl *)malloc(sizeof *z);
    if (!z) return 0;
    memset(z->head, 0, sizeof z->head); memset(z->prev, 0, sizeof z->prev);
    z->at = z->blk = 1; z->ahead = 0; z->nsym = 0;   /* (place 0 is "none": the input starts at 1) */
    z->bits = 0; z->nbits = 0; z->a1 = 1; z->a2 = 0; z->nout = 0;
    z->sink = sink; z->ctx = ctx;
    put_byte(z, 0x78); put_byte(z, 0x01);     /* zlib: deflate, 32 KB window, (CMF * 256 + FLG) % 31 == 0 */
    return z;
}
void defl_write(defl *z, const unsigned char *p, unsigned long n)
{
    while (n) {
        unsigned room, k, i;
        if (z->at + z->ahead == 2 * WSIZE) slide(z);
        room = 2 * WSIZE - (z->at + z->ahead);
        k = n < room ? (unsigned)n : room;
        memcpy(z->win + z->at + z->ahead, p, k);
        for (i = 0; i < k; i++) {             /* Adler-32, its sums kept below 65521 */
            z->a1 += p[i]; if (z->a1 >= 65521UL) z->a1 -= 65521UL;
            z->a2 += z->a1; if (z->a2 >= 65521UL) z->a2 -= 65521UL;
        }
        z->ahead += k; p += k; n -= k;
        code(z, LOOK);
    }
}
void defl_end(defl *z)
{
    unsigned long ad;
    code(z, 0);
    flush_block(z, 1);
    if (z->nbits) put_bits(z, 0, 8 - z->nbits);              /* to a whole byte */
    ad = z->a2 << 16 | z->a1;
    put_byte(z, (unsigned)(ad >> 24 & 0xFF)); put_byte(z, (unsigned)(ad >> 16 & 0xFF));
    put_byte(z, (unsigned)(ad >> 8 & 0xFF)); put_byte(z, (unsigned)(ad & 0xFF));
    flush_out(z);
    free(z);
}

unsigned long crc32_update(unsigned long crc, const unsigned char *p, unsigned long n)
{
    static unsigned long T[256];
    static int made = 0;
    if (!made) {
        unsigned i;
        int k;
        for (i = 0; i < 256; i++) { unsigned long c = i; for (k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320UL ^ (c >> 1) : c >> 1; T[i] = c; }
        made = 1;
    }
    crc ^= 0xFFFFFFFFUL;
    while (n--) crc = T[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return (crc ^ 0xFFFFFFFFUL) & 0xFFFFFFFFUL;
}
