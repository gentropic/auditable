/*
 * DEFLATE.C -- a deflate encoder in a zlib wrapper (see DEFLATE.H).
 *
 * The window is 64 KB, the last 32 KB of input kept behind the place being coded and as much ahead as has come
 * in; when the place reaches the top, the upper half slides down (and every position remembered with it). head[h]
 * is the latest place whose three bytes hash to h, prev[place & WMASK] the place before it with the same hash: a
 * chain from the newest back. Position 0 is "none" (a byte at the very bottom is never matched: as zlib does).
 * One fixed-Huffman block holds the whole stream; an empty final block ends it (ten bits, and no need to know where
 * the input ends before it does).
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

struct defl {
    unsigned char win[2 * WSIZE];
    unsigned short head[HSIZE], prev[WSIZE];
    unsigned at, ahead;                       /* the place being coded; the bytes in the window from it on */
    unsigned long bits;                       /* bits waiting, the first in the lowest */
    int nbits;
    unsigned long a1, a2;                     /* Adler-32's two sums */
    unsigned char out[OUTSZ];
    unsigned nout;
    defl_sink sink;
    void *ctx;
};

/* ---- the bits out: deflate writes them from the lowest of each byte; a Huffman code goes in from its top bit ---- */
static void flush_out(defl *z) { if (z->nout) { z->sink(z->ctx, z->out, z->nout); z->nout = 0; } }
static void put_byte(defl *z, unsigned b) { z->out[z->nout++] = (unsigned char)b; if (z->nout == OUTSZ) flush_out(z); }
static void put_bits(defl *z, unsigned long v, int n)            /* n up to 16 */
{
    z->bits |= v << z->nbits;
    z->nbits += n;
    while (z->nbits >= 8) { put_byte(z, (unsigned)(z->bits & 0xFF)); z->bits >>= 8; z->nbits -= 8; }
}
static void put_code(defl *z, unsigned code, int n)              /* a Huffman code: its top bit first */
{
    unsigned r = 0;
    int i;
    for (i = 0; i < n; i++) { r = (r << 1) | (code & 1); code >>= 1; }
    put_bits(z, r, n);
}
/* the fixed literal/length code (RFC 1951 3.2.6) */
static void put_lit(defl *z, unsigned c)
{
    if (c < 144) put_code(z, 0x30 + c, 8);
    else if (c < 256) put_code(z, 0x190 + (c - 144), 9);
    else if (c < 280) put_code(z, c - 256, 7);
    else put_code(z, 0xC0 + (c - 280), 8);
}
static const unsigned short LBASE[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const unsigned char LEXTRA[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const unsigned short DBASE[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const unsigned char DEXTRA[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
static void put_match(defl *z, unsigned len, unsigned dist)
{
    int c = 28, d = 29;
    while (LBASE[c] > len) c--;
    put_lit(z, 257 + (unsigned)c);
    if (LEXTRA[c]) put_bits(z, len - LBASE[c], LEXTRA[c]);
    while (DBASE[d] > dist) d--;
    put_code(z, (unsigned)d, 5);
    if (DEXTRA[d]) put_bits(z, dist - DBASE[d], DEXTRA[d]);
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
            put_match(z, len, dist);
            for (k = 1; k < len; k++) if (z->ahead - k >= MINM) insert(z, z->at + k);   /* (the places the match covers) */
            z->at += len; z->ahead -= len;
        } else {
            put_lit(z, z->win[z->at]);
            z->at++; z->ahead--;
        }
    }
}
static void slide(defl *z)                                       /* the upper half down: positions WSIZE fewer */
{
    unsigned i;
    memmove(z->win, z->win + WSIZE, WSIZE);
    z->at -= WSIZE;
    for (i = 0; i < HSIZE; i++) z->head[i] = (unsigned short)(z->head[i] >= WSIZE ? z->head[i] - WSIZE : 0);
    for (i = 0; i < WSIZE; i++) z->prev[i] = (unsigned short)(z->prev[i] >= WSIZE ? z->prev[i] - WSIZE : 0);
}

defl *defl_new(defl_sink sink, void *ctx)
{
    defl *z = (defl *)malloc(sizeof *z);
    if (!z) return 0;
    memset(z->head, 0, sizeof z->head); memset(z->prev, 0, sizeof z->prev);
    z->at = 1; z->ahead = 0;                  /* (place 0 is "none": the input starts at 1) */
    z->bits = 0; z->nbits = 0; z->a1 = 1; z->a2 = 0; z->nout = 0;
    z->sink = sink; z->ctx = ctx;
    put_byte(z, 0x78); put_byte(z, 0x01);     /* zlib: deflate, 32 KB window, (CMF * 256 + FLG) % 31 == 0 */
    put_bits(z, 0, 1); put_bits(z, 1, 2);     /* a block, not the last; fixed Huffman codes */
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
    put_lit(z, 256);                          /* the block's end */
    put_bits(z, 1, 1); put_bits(z, 1, 2); put_lit(z, 256);   /* the last block: fixed, empty */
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
