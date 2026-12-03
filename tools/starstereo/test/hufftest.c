/* HUFFTEST.C -- deflate.c's huff_lengths directly (test/pngtest.mjs builds and runs it): Fibonacci counts (a 25-deep tree wanted), random counts, one symbol, none -- each code no
   longer than allowed and complete (Kraft's sum exactly 1) */
#include <stdio.h>
#include "deflate.c"                 /* (its statics: huff_lengths) */

static int check(const char *what, const unsigned long *f, int n, int most)
{
    unsigned char len[NL];
    unsigned long kraft = 0;               /* in units of 2^-15 */
    int i, deep = 0, used = 0;
    huff_lengths(f, n, most, len);
    for (i = 0; i < n; i++) if (len[i]) { kraft += 1UL << (15 - len[i]); if (len[i] > deep) deep = len[i]; used++; }
    for (i = 0; i < n; i++) if (f[i] && !len[i]) { printf("FAIL %s: a counted symbol without a code\n", what); return 1; }
    if (deep > most || kraft != 1UL << 15) { printf("FAIL %s: deepest %d (at most %d), Kraft %lu/32768\n", what, deep, most, kraft); return 1; }
    printf("ok   %s: %d codes, deepest %d, complete\n", what, used, deep);
    return 0;
}
int main(void)
{
    unsigned long f[NL];
    unsigned long s = 1;
    int i, k, bad = 0;
    memset(f, 0, sizeof f); f[0] = f[1] = 1; for (i = 2; i < 30; i++) f[i] = f[i - 1] + f[i - 2];
    bad += check("Fibonacci, 30 symbols, at most 15", f, NL, 15);
    bad += check("Fibonacci, 19 symbols, at most 7 (the code-length code)", f, NC, 7);
    for (k = 0; k < 2000; k++) {
        int n = 2 + (int)(s % NL);
        memset(f, 0, sizeof f);
        for (i = 0; i < n; i++) { s = s * 1103515245UL + 12345UL; f[i] = (s >> 16) % 7 == 0 ? 0 : 1 + ((s >> 8) & ((1UL << ((s >> 20) % 24)) - 1)); }
        { unsigned char len[NL]; unsigned long kr = 0; int deep = 0, j;
          huff_lengths(f, n, 15, len);
          for (j = 0; j < n; j++) if (len[j]) { kr += 1UL << (15 - len[j]); if (len[j] > deep) deep = len[j]; }
          if (deep > 15 || kr != 1UL << 15) { printf("FAIL random %d: deepest %d, Kraft %lu\n", k, deep, kr); bad++; } }
    }
    printf("%s  2000 random counts\n", bad ? "" : "ok  ");
    memset(f, 0, sizeof f); f[7] = 5;
    bad += check("one symbol", f, ND, 15);
    memset(f, 0, sizeof f);
    bad += check("none (a block without a match: its distance code)", f, ND, 15);
    return bad != 0;
}
