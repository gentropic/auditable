/* KINTEST.C -- for test/kintest.mjs. The file read as StarStereo reads one (data_load), then:
     kintest FILE DD DIP PHI LAT NOLIM     kin_analyse: "planes planar topple pairs wedge1 wedge2", then a line per
                                           row: its "kinematic" cell ("-" empty)
     kintest - DD DIP PHI LAT NOLIM        kin_zone on directions read from stdin ("mode trend plunge" a line, the
                                           direction as a LINE: a pole for planar/toppling): the zone, a line each */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kin.h"

static s32 fx(const char *s) { return (s32)(atof(s) * 65536.0 + (atof(s) < 0 ? -0.5 : 0.5)); }
int main(int argc, char **argv)
{
    char msg[200];
    kin_spec s;
    kin_result r;
    long i;
    int c;
    if (argc < 7) { printf("kintest FILE|- DD DIP PHI LAT NOLIM\n"); return 2; }
    s.dd = fx(argv[2]); s.dip = fx(argv[3]); s.phi = fx(argv[4]); s.lat = fx(argv[5]); s.nolim = atoi(argv[6]); s.tlat = argc > 7 ? fx(argv[7]) : 0;   /* (toppling's own limits; 0: 30) */
    if (!strcmp(argv[1], "-")) {
        char line[120];
        kin_setup(&r, &s);
        while (fgets(line, sizeof line, stdin)) {
            int mode;
            double tr, pl;
            dvec d;
            if (sscanf(line, "%d %lf %lf", &mode, &tr, &pl) != 3) continue;
            st_line((s32)(tr * 65536.0 + 0.5), (s32)(pl * 65536.0 + 0.5), &d);
            printf("%d\n", kin_zone(&r, mode, &d));
        }
        return 0;
    }
    if (!data_load(argv[1], -1, msg)) { printf("load failed: %s\n", msg); return 2; }
    if (!kin_analyse(&s, &r, msg)) { printf("refused: %s\n", msg); return 0; }
    printf("%ld %ld %ld %ld %ld %ld\n", r.planes, r.planar, r.topple, r.pairs, r.wedge1, r.wedge2);
    for (c = 0; c < ncols && strcmp(cols[c].name, "kinematic"); c++) ;
    for (i = 0; i < nrows; i++) { char t[48]; cell_text(t, sizeof t, &rows[i], c); printf("%s\n", t[0] ? t : "-"); }
    return 0;
}
