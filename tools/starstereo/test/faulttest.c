/* FAULTTEST.C -- for test/faulttest.mjs. `faulttest FILE`: the file read as StarStereo reads one (data_load), then a
   line per row: "kind a1 a2 | found | line(e n u) off sense slip(e n u) P(e n u) T(e n u) B(e n u)", or "-" for a row
   that isn't a fault. The first line: the columns found (trend plunge rake sense, -1 none) and the rows read. */
#include <stdio.h>
#include "fault.h"

#define V(v) (v).e / 1073741824.0, (v).n / 1073741824.0, (v).u / 1073741824.0
int main(int argc, char **argv)
{
    char msg[200];
    fault_cols fc;
    fault_t f;
    dvec p, t, b;
    long i;
    if (argc < 2 || !data_load(argv[1], -1, msg)) { printf("load failed: %s\n", msg); return 2; }
    fault_find_cols(&fc);
    printf("cols %d %d %d %d rows %ld\n", fc.trend, fc.plunge, fc.rake, fc.sense, nrows);
    for (i = 0; i < nrows; i++) {
        const row *w = &rows[i];
        printf("%d %.4f %.4f | ", w->kind, w->a1 / 65536.0, w->a2 / 65536.0);
        if (!fault_of(w, &fc, &f)) { printf("-\n"); continue; }
        printf("%.7f %.7f %.7f %.5f %d %.7f %.7f %.7f", V(f.line), f.off / 65536.0, f.sense, V(f.slip));
        if (f.sense != FS_NONE) { fault_pt(&f, &p, &t, &b); printf(" %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f", V(p), V(t), V(b)); }
        printf("\n");
    }
    return 0;
}
