/* STATTEST.C -- the statistics engine on a file of plane attitudes (dip direction, dip a line), printed for
   test/stattest.mjs to set against bearing's answers: mean, kappa, a95, Bingham's statistic, the eigenvalues */
#include <stdio.h>
#include <stdlib.h>
#include "stats.h"

int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "r");
    static dvec d[5000];
    long n = 0;
    double a, b;
    s32 T[6], tr, pl, st, bp;
    st_eigen E;
    st_fisher F;
    st_shape S;
    int lev;
    if (!f) return 2;
    while (n < 5000 && fscanf(f, "%lf %lf", &a, &b) == 2) {           /* (the harness may read floats; the engine doesn't) */
        st_pole((s32)(a * 65536.0 + 0.5), (s32)(b * 65536.0 + 0.5), &d[n]);
        n++;
    }
    fclose(f);
    if (!stat_fisher(d, n, 0, &F)) return 3;
    st_tensor(d, n, T);
    st_eigen3(T, &E);
    stat_shape(&E, &S);
    st = stat_bingham_test(&E, n, &lev, &bp);
    st_to_line(&F.mean, &tr, &pl);
    printf("{\"n\":%ld,\"meanTrend\":%.4f,\"meanPlunge\":%.4f,\"rbar\":%.6f,\"kappa\":%.4f,\"a95\":%.4f,\"t63\":%.4f,"
           "\"l1\":%.6f,\"l2\":%.6f,\"l3\":%.6f,\"bingham\":%.4f,\"level\":%d,\"p\":%.6f,\"P\":%.5f,\"G\":%.5f,\"R\":%.5f,\"C\":%.4f,\"I\":%.5f,\"boot\":%.4f}\n",
           n, tr / 65536.0, pl / 65536.0, F.rbar / 1073741824.0, F.kappa / 65536.0, F.a95 / 65536.0, F.t63 / 65536.0,
           E.val[0] / 1073741824.0, E.val[1] / 1073741824.0, E.val[2] / 1073741824.0, st / 65536.0, lev, bp / 65536.0,
           S.p / 65536.0, S.g / 65536.0, S.r / 65536.0, S.c / 65536.0, S.i / 65536.0, stat_bootstrap(d, n, 200, &F.mean) / 65536.0);
    return 0;
}
