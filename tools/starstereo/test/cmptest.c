/* CMPTEST.C -- for test/cmptest.mjs. `cmptest z FILE`: lines "F d1 d2" -> Paulson's z for each. `cmptest g FILE`:
   pairs of samples (plane attitudes, dip direction dip a line; a line "--" between the two of a pair, a blank line
   between pairs) -> "fmean dm1 dm2 lmean fdisp dd1 dd2 ldisp k1 k2 angle" a pair */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stats.h"

static dvec A[4000], B[4000];
int main(int argc, char **argv)
{
    FILE *f = fopen(argv[2], "r");
    char line[80];
    double x, y, z;
    long na = 0, nb = 0, *cur = &na;
    dvec *into = A;
    if (!f) return 2;
    if (argv[1][0] == 'z') {
        while (fgets(line, sizeof line, f)) if (sscanf(line, "%lf %lf %lf", &x, &y, &z) == 3)
            printf("%.4f\n", stat_f_z((s32)(x * 65536.0 + 0.5), (long)y, (long)z) / 65536.0);
        return 0;
    }
    for (;;) {
        int got = fgets(line, sizeof line, f) != 0;
        if (got && !strncmp(line, "--", 2)) { cur = &nb; into = B; continue; }
        if (got && sscanf(line, "%lf %lf", &x, &y) == 2) { if (*cur < 4000) st_pole((s32)(x * 65536.0 + 0.5), (s32)(y * 65536.0 + 0.5), &into[(*cur)++]); continue; }
        if (na || nb) {
            st_compare r;
            if (stat_compare(A, na, B, nb, &r))
                printf("%.4f %ld %ld %d %.4f %ld %ld %d %.3f %.3f %.3f\n", r.fmean / 65536.0, r.dm1, r.dm2, r.lmean, r.fdisp / 65536.0,
                       r.dd1, r.dd2, r.ldisp, r.k1 / 65536.0, r.k2 / 65536.0, r.angle / 65536.0);
            else printf("-\n");
        }
        na = nb = 0; cur = &na; into = A;
        if (!got) break;
    }
    fclose(f);
    return 0;
}
