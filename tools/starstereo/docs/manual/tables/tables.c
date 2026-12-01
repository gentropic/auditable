/* TABLES.C -- the numbers for the guide's tables, from StarStereo's own trigonometry (FIXMATH.H's cordic_rot: whole
   degrees in, cos and sin in Q2.30 out), rounded to four decimals as printed:
     trig        deg sin cos tan             (tan in Q16.16 sense, -1 at 90: infinite)
     T           91 rows (trend t), 91 values each (plunge p): T(t, p) = cos p . sin t, x 10^4
   One table T holds every direction cosine of every whole-degree direction: with l north, m east, n down,
     l = T(90 - t, p),  m = T(t, p),  n = T(90, 90 - p)      (t in 0..90; other quadrants: the signs)
   (The harness rounds with 64-bit integers; the engine itself never needs them.) */
#include <stdio.h>
#include "fixmath.h"

static long r4(s32 q30)                                  /* Q2.30 -> x 10^4, rounded half away from zero */
{
    long long v = (long long)q30 * 10000;
    return (long)(v >= 0 ? (v + (1LL << 29)) >> 30 : -((-v + (1LL << 29)) >> 30));
}

int main(void)
{
    int d, t, p;
    s32 c[91], s[91];
    for (d = 0; d <= 90; d++) cordic_rot((s32)d << 16, &c[d], &s[d]);
    printf("trig\n");
    for (d = 0; d <= 90; d++) {
        long tn = -1;
        if (d < 90) { long long q = ((long long)s[d] << 30) / c[d]; long long v = q * 10000; tn = (long)((v + (1LL << 29)) >> 30); }
        printf("%d %ld %ld %ld\n", d, r4(s[d]), r4(c[d]), tn);
    }
    printf("half\n");                                    /* x 0..180: half its sine and cosine, x 10^5 (180 - x: sin
                                                            the same, cos the other sign -- as the table prints them) */
    for (d = 0; d <= 180; d++) {
        int k = d <= 90 ? d : 180 - d;
        long long hs = (long long)s[k] * 100000, hc = (long long)c[k] * 100000;
        long vs = (long)((hs + (1LL << 30)) >> 31), vc = (long)((hc + (1LL << 30)) >> 31);   /* (/2 and round: >> 31) */
        printf("%d %ld %ld\n", d, vs, d <= 90 ? vc : -vc);
    }
    printf("T\n");
    for (t = 0; t <= 90; t++) {
        for (p = 0; p <= 90; p++) {
            long long prod = ((long long)c[p] * s[t]) >> 30;   /* cos p . sin t, Q2.30 */
            printf("%ld ", r4((s32)prod));
        }
        printf("\n");
    }
    return 0;
}
