/* KBTEST.C -- for test/kbtest.mjs. `kbtest m FILE`: lines "k2 k3" -> Bingham's E[x2^2] E[x3^2] for each.
   `kbtest s FILE`: samples (unit vectors "e n u" a line, a blank line between samples) -> a line each:
   Kent: g1 g2 kappa beta e2 e3 | Bingham: e1 e2 e3 k2 k3 c01 c02 c20 c21 S2 S3 (vectors as e n u; - when refused) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stats.h"

#define V(v) (v).e / 1073741824.0, (v).n / 1073741824.0, (v).u / 1073741824.0
static dvec d[5000];
static void one(long n)
{
    st_kent K;
    st_bingham B;
    if (stat_kent(d, n, &K)) printf("%.7f %.7f %.7f %.7f %.7f %.7f %.5f %.5f %.5f %.5f", V(K.g1), V(K.g2), K.kappa / 65536.0, K.beta / 65536.0, K.e2 / 65536.0, K.e3 / 65536.0);
    else printf("- - - - - - - - - -");
    if (stat_bingham(d, n, &B))
        printf(" | %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.4f %.4f %.5f %.5f %.5f %.5f %.8f %.8f %d\n", V(B.E.vec[0]), V(B.E.vec[1]), V(B.E.vec[2]),
               B.k[1] / 65536.0, B.k[2] / 65536.0, B.c[0][1] / 65536.0, B.c[0][2] / 65536.0, B.c[2][0] / 65536.0, B.c[2][1] / 65536.0,
               B.E.val[1] / 1073741824.0, B.E.val[2] / 1073741824.0, B.iters);
    else printf(" | -\n");
}
int main(int argc, char **argv)
{
    FILE *f = fopen(argv[2], "r");
    char line[120];
    long n = 0;
    double a, b, c;
    if (!f) return 2;
    if (argv[1][0] == 'm') {
        while (fgets(line, sizeof line, f)) if (sscanf(line, "%lf %lf", &a, &b) == 2) {
            s32 t2, t3;
            stat_bingham_moments((s32)(a * 65536.0), (s32)(b * 65536.0), &t2, &t3);
            printf("%.8f %.8f\n", t2 / 1073741824.0, t3 / 1073741824.0);
        }
        return 0;
    }
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%lf %lf %lf", &a, &b, &c) == 3) {
            if (n < 5000) { d[n].e = (s32)(a * 1073741824.0); d[n].n = (s32)(b * 1073741824.0); d[n].u = (s32)(c * 1073741824.0); st_unit(&d[n]); n++; }
        } else { if (n) one(n); n = 0; }
    }
    if (n) one(n);
    fclose(f);
    return 0;
}
