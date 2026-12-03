/* INFLATETEST.C -- core/inflate.c run on files node makes (test/inflatetest.mjs checks what comes out):
     inflatetest one IN WRAP MOST OUT     IN undone (WRAP 0 raw, 1 zlib, 2 gzip; MOST 0: no limit) into OUT; prints the
                                          result's code (0 ok) and the bytes out
     inflatetest fuzz IN WRAP N SEED      IN damaged N times (bits flipped, bytes changed, cut short, random), each
                                          undone: prints how many came out ok / short / bad / check -- crashing is the
                                          failure (run it under ASan) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "inflate.h"

static unsigned char *slurp(const char *p, long *n)
{
    FILE *f = fopen(p, "rb");
    unsigned char *b;
    if (!f) { fprintf(stderr, "can't read %s\n", p); exit(2); }
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    b = (unsigned char *)malloc((size_t)*n + 1);
    if (*n && fread(b, 1, (size_t)*n, f) != (size_t)*n) exit(2);
    fclose(f);
    return b;
}
static unsigned long rs;
static unsigned long rnd(void) { rs = rs * 1103515245UL + 12345UL; return (rs >> 8) & 0xFFFFFF; }
int main(int argc, char **argv)
{
    long n;
    unsigned char *b, *out;
    unsigned long outn;
    int r;
    if (argc == 6 && !strcmp(argv[1], "one")) {
        FILE *f;
        b = slurp(argv[2], &n);
        r = inflate_mem(b, (unsigned long)n, atoi(argv[3]), strtoul(argv[4], 0, 10), &out, &outn);
        printf("%d %lu\n", r, outn);
        if (!r) { if (!(f = fopen(argv[5], "wb")) || fwrite(out, 1, outn, f) != outn) return 2; fclose(f); free(out); }
        free(b);
        return 0;
    }
    if (argc == 6 && !strcmp(argv[1], "fuzz")) {
        long k, N = atol(argv[4]), tally[8];
        int wrap = atoi(argv[3]);
        unsigned char *c;
        b = slurp(argv[2], &n);
        c = (unsigned char *)malloc((size_t)n + 64);
        memset(tally, 0, sizeof tally);
        rs = strtoul(argv[5], 0, 10);
        for (k = 0; k < N; k++) {
            long m = n, i, j, hits = 1 + (long)(rnd() % 4);
            memcpy(c, b, (size_t)n);
            switch (rnd() % 4) {
            case 0: for (j = 0; j < hits && n; j++) { i = (long)(rnd() % (unsigned long)n); c[i] ^= (unsigned char)(1 << (rnd() % 8)); } break;
            case 1: for (j = 0; j < hits && n; j++) { i = (long)(rnd() % (unsigned long)n); c[i] = (unsigned char)rnd(); } break;
            case 2: m = n ? (long)(rnd() % (unsigned long)n) : 0; break;
            default: m = 1 + (long)(rnd() % (unsigned long)(n + 60)); for (i = 0; i < m; i++) c[i] = (unsigned char)rnd(); break;
            }
            r = inflate_mem(c, (unsigned long)m, wrap, 1UL << 22, &out, &outn);   /* (4 MB at most: a made-up stream may ask for more) */
            if (!r) free(out);
            tally[-r]++;
        }
        printf("%ld %ld %ld %ld %ld %ld\n", tally[0], tally[1], tally[2], tally[3], tally[4], tally[5]);
        free(b); free(c);
        return 0;
    }
    fprintf(stderr, "inflatetest one IN WRAP MOST OUT | fuzz IN WRAP N SEED\n");
    return 2;
}
