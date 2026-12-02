/* CONTOURTEST.C -- for test/contourtest.mjs. The file read as StarStereo reads one (data_load), then
     contourtest FILE METHOD PROJ [GRID]     (GRID: 0 the square grid, the default here; N a lattice of N nodes)
   data_count, printed: "n kappa" (kappa 0 unless the kernel), the four thresholds (counts), then each grid node with
   a value: "i j e n u value" (the node's direction, the value in counts), and the analysed directions: "d e n u" */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "data.h"
#include "net.h"
#include "stereo.h"
#include "lattice.h"

int main(int argc, char **argv)
{
    char msg[200];
    int method, pj, i, j, k;
    s32 step;
    if (argc < 4) { printf("contourtest FILE METHOD PROJ\n"); return 2; }
    if (!data_load(argv[1], -1, msg)) { printf("load failed: %s\n", msg); return 2; }
    method = atoi(argv[2]); pj = atoi(argv[3]);
    cnt_lattice = argc > 4 ? atoi(argv[4]) : 0;
    data_count(method, pj, 0, 0);
    printf("%ld %.6f\n", n, cnt_kappa / 65536.0);
    for (k = 0; k < 4; k++) printf("%.6f ", net_threshold(method, k) / 65536.0);
    printf("\n");
    if (cnt_grid) {                                     /* the lattice: each node, "L k e n u value" */
        long q;
        for (q = 0; q < lat_count(); q++) {
            dvec node;
            if (!lat_dir(q, &node)) continue;
            printf("L %ld %.9f %.9f %.9f %.6f\n", q, node.e / 1073741824.0, node.n / 1073741824.0, node.u / 1073741824.0,
                   (double)counts[q] / (CNT_FRAC(method) ? 256.0 : 1.0));
        }
    }
    step = divsh(2, G - 1, 30);
    for (j = 0; !cnt_grid && j < G; j++) for (i = 0; i < G; i++) {
        dvec node;
        long v = counts[j * G + i];
        if (v < 0) continue;
        if (!st_inverse(-FRAC_ONE + i * step, FRAC_ONE - j * step, pj, &node)) continue;
        printf("%d %d %.9f %.9f %.9f %.6f\n", i, j, node.e / 1073741824.0, node.n / 1073741824.0, node.u / 1073741824.0,
               (double)v / (CNT_FRAC(method) ? 256.0 : 1.0));
    }
    for (k = 0; k < n; k++) printf("d %.9f %.9f %.9f\n", dv[k].e / 1073741824.0, dv[k].n / 1073741824.0, dv[k].u / 1073741824.0);
    return 0;
}
