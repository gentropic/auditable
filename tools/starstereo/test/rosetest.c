/* ROSETEST.C -- for test/rosetest.mjs. The file read as StarStereo reads one (data_load), then
     rosetest FILE HIST WHAT BIDIR AREA WEIGHTED WIDTH OFFSET KERNEL [WCOL]
   rose_compute, printed: "n total nb top mean rbar z p hmean", the bins (one line), the smoothed rose (one line, 360
   values, or "-"); WCOL: the column weighting it (by name) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rose.h"

int main(int argc, char **argv)
{
    char msg[200];
    rose_spec s;
    rose_result r;
    int k, hist;
    if (argc < 10) { printf("rosetest FILE HIST WHAT BIDIR AREA WEIGHTED WIDTH OFFSET KERNEL [WCOL]\n"); return 2; }
    if (!data_load(argv[1], -1, msg)) { printf("load failed: %s\n", msg); return 2; }
    if (argc > 10) { for (k = 0; k < ncols; k++) if (!strcmp(cols[k].name, argv[10])) { data_wcol = k; data_refresh(); } }
    hist = atoi(argv[2]);
    s.what = atoi(argv[3]); s.bidir = atoi(argv[4]); s.area = atoi(argv[5]); s.weighted = atoi(argv[6]);
    s.width = (s32)(atof(argv[7]) * 65536.0); s.offset = (s32)(atof(argv[8]) * 65536.0); s.kernel = (s32)(atof(argv[9]) * 65536.0);
    if (!rose_compute(&s, hist, &r, msg)) { printf("refused: %s\n", msg); return 0; }
    printf("%ld %.5f %d %.5f %.5f %.7f %.5f %.6f %.5f\n", r.n, r.total / 65536.0, r.nb, r.top / 65536.0, r.mean / 65536.0, r.rbar / 1073741824.0,
           r.z / 65536.0, r.p / 65536.0, r.hmean / 65536.0);
    for (k = 0; k < r.nb; k++) printf("%.5f ", r.bin[k] / 65536.0);
    printf("\n");
    if (s.kernel > 0) { for (k = 0; k < 360; k++) printf("%.5f ", r.smooth[k] / 65536.0); printf("\n"); } else printf("-\n");
    return 0;
}
