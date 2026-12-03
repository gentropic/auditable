/*
 * INFLATE.H -- deflate undone (RFC 1951): raw, in a zlib wrapper (RFC 1950: its Adler-32 checked) or a gzip file's
 * (RFC 1952: its CRC-32 and size checked). Memory to memory; the output grows as it needs to. Whatever it is given --
 * cut short, corrupted, made up -- it answers, and never reads or writes past what it has. Integers only.
 */
#ifndef INFLATE_H
#define INFLATE_H

enum { INF_RAW, INF_ZLIB, INF_GZIP };
enum { INF_OK = 0, INF_SHORT = -1, INF_BAD = -2, INF_CHECK = -3, INF_MEMORY = -4, INF_BIG = -5 };

/* src's n bytes undone, as `wrap` says, into *out (malloc'd; the caller frees it; 0 on an error), *outn bytes. At most
   `most` bytes out (0: no limit) -- a guard against a small file that would unfold into a huge one. INF_OK or why not */
int inflate_mem(const unsigned char *src, unsigned long n, int wrap, unsigned long most, unsigned char **out, unsigned long *outn);
const char *inflate_why(int r);                   /* the error in words */

#endif
