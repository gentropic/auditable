/* FITTEST.C -- the is-it-Fisher statistics (stats.c stat_fisher_fit) on many samples: a file of plane attitudes
   (dip direction, dip a line), samples apart by a blank line; for each, "me mu lme lmu" on a line, for
   test/fittest.mjs */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stats.h"

static dvec d[5000];
static void one(long n)
{
    st_fisher F;
    st_fisherfit r;
    if (n < 5 || !stat_fisher(d, n, 0, &F) || !stat_fisher_fit(d, n, &F.mean, &r)) { printf("- - - -\n"); return; }
    printf("%.5f %.5f %d %d\n", r.me / 65536.0, r.mu / 65536.0, r.lme, r.lmu);
}
int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "r");
    char line[80];
    long n = 0;
    double a, b;
    if (!f) return 2;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%lf %lf", &a, &b) == 2) { if (n < 5000) st_pole((s32)(a * 65536.0 + 0.5), (s32)(b * 65536.0 + 0.5), &d[n++]); }
        else { if (n) one(n); n = 0; }
    }
    if (n) one(n);
    fclose(f);
    return 0;
}
