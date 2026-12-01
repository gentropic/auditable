/* DENSITY.C -- the box's figure, from StarStereo's own counting: a data file read as StarStereo reads one, its poles
   counted in the Kamb cone (st_kamb_cos: 3 sigma) on a fine grid over the Schmidt net, exactly as the net's contours
   count them -- only finer, for print -- with the net's own four levels (net_threshold: 2 4 6 8 sigma).
     density FILE.CSV G > grid.txt
   Prints: G n; the four thresholds (counts, as decimals); then G rows of G counts, -1 off the net. */
#include <stdio.h>
#include <stdlib.h>
#include "data.h"
#include "net.h"
#include "stereo.h"

int main(int argc, char **argv)
{
    char msg[200];
    int g, i, j, k;
    long *c;
    if (argc < 3) { printf("density FILE.CSV G\n"); return 2; }
    if (!data_load(argv[1], -1, msg)) { fprintf(stderr, "load failed: %s\n", msg); return 2; }
    g = atoi(argv[2]);
    c = (long *)malloc((size_t)g * g * sizeof(long));
    st_counts(dv, n, 0, g, st_kamb_cos(n), c);           /* (0: the Schmidt net) */
    printf("%d %ld\n", g, n);
    for (k = 0; k < 4; k++) printf("%.4f ", net_threshold(1, k) / 65536.0);   /* (Q16.16 counts) */
    printf("\n");
    for (j = 0; j < g; j++) {
        for (i = 0; i < g; i++) printf("%ld ", c[(long)j * g + i]);
        printf("\n");
    }
    return 0;
}
