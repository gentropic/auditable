/*
 * DEFLATE.H -- a deflate encoder (RFC 1951) in a zlib wrapper (RFC 1950): what a PNG's pixels are stored in.
 * The lean kind: LZ77 over a 32 KB window, matches found through hash chains (greedy: the longest at each place,
 * a chain followed so far), coded with deflate's fixed Huffman codes -- no tables to build or to send. Streaming: the
 * bytes go in in pieces of any size, the compressed bytes come out through `sink` as they are made. Integers only.
 */
#ifndef DEFLATE_H
#define DEFLATE_H

typedef void (*defl_sink)(void *ctx, const unsigned char *p, unsigned n);
typedef struct defl defl;

defl *defl_new(defl_sink sink, void *ctx);              /* 0: no memory (it takes some 200 KB) */
void  defl_write(defl *z, const unsigned char *p, unsigned long n);
void  defl_end(defl *z);                                 /* the rest, the end of the stream and its checksum; frees z */

unsigned long crc32_update(unsigned long crc, const unsigned char *p, unsigned long n);   /* PNG's (and zip's) CRC:
                                                    crc32_update(0, ...) to start, the result fed back to go on */

#endif
