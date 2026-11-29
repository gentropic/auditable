/* FAULTTEST.C -- for test/faulttest.mjs. The file read as StarStereo reads one (data_load), then:
     faulttest FILE      a line per row: "kind a1 a2 | line(e n u) off sense slip(e n u) P(e n u) T(e n u) B(e n u)", or
                         "-" for a row that isn't a fault; the first line: the columns found (trend plunge rake sense)
     faulttest FILE k    the kinematic summary: faults sensed off_mean off_max ok | values(3) | P B T (e n u each)
     faulttest FILE d P  the right dihedra on projection P (0 Schmidt, 1 Wulff): the faults counted, then G lines of G */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fault.h"

#define V(v) (v).e / 1073741824.0, (v).n / 1073741824.0, (v).u / 1073741824.0
static long grid[G * G];
int main(int argc, char **argv)
{
    char msg[200];
    fault_cols fc;
    fault_t f;
    dvec p, t, b;
    long i;
    if (argc < 2 || !data_load(argv[1], -1, msg)) { printf("load failed: %s\n", msg); return 2; }
    if (argc > 2 && argv[2][0] == 'k') {
        fault_kin k;
        if (!fault_kinematic(&k)) { printf("none\n"); return 0; }
        printf("%ld %ld %.5f %.5f %d | %.7f %.7f %.7f | %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f\n", k.faults, k.sensed, k.off_mean / 65536.0,
               k.off_max / 65536.0, k.ok, k.M.val[0] / 1073741824.0, k.M.val[1] / 1073741824.0, k.M.val[2] / 1073741824.0, V(k.p), V(k.b), V(k.t));
        return 0;
    }
    if (argc > 3 && (argv[2][0] == 's' || argv[2][0] == 'o')) {   /* faulttest FILE s BOOT: Michael; FILE o 0: the optimisation */
        fault_stress S;
        int k;
        if (!(argv[2][0] == 'o' ? fault_optimise(&S, msg) : fault_invert(&S, atoi(argv[3]), msg))) { printf("refused: %s\n", msg); return 0; }
        printf("%ld | %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f | %.6f %.5f %.5f |", S.n, V(S.s1), V(S.s2), V(S.s3),
               S.phi / 65536.0, S.misfit_mean / 65536.0, S.misfit_max / 65536.0);
        for (k = 0; k < 18; k++) printf(" %d", S.hist[k]);
        printf(" | %d %.5f %.5f %.6f %.6f\n", S.boot, S.c1 / 65536.0, S.c3 / 65536.0, S.phi_lo / 65536.0, S.phi_hi / 65536.0);
        return 0;
    }
    if (argc > 3 && argv[2][0] == 'p') {             /* faulttest FILE p WANT: the stresses sorted out; each row's phase */
        static fault_phases P;
        int k, pc;
        if (!fault_separate(&P, atoi(argv[3]), msg)) { printf("refused: %s\n", msg); return 0; }
        printf("%d %ld %ld\n", P.nph, P.none, P.subsets);
        for (k = 0; k < P.nph; k++) printf("%ld %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.6f %.5f\n", P.ph[k].n, V(P.ph[k].s1), V(P.ph[k].s2), V(P.ph[k].s3),
                                           P.ph[k].phi / 65536.0, P.ph[k].misfit_mean / 65536.0);
        for (pc = 0; pc < ncols && strcmp(cols[pc].name, "phase"); pc++) ;
        for (i = 0; i < nrows; i++) { char t[16]; cell_text(t, sizeof t, &rows[i], pc); printf("%s ", t[0] ? t : "-"); }
        printf("\n");
        return 0;
    }
    if (argc > 2 && argv[2][0] == 't') {             /* faulttest FILE t [S1 S3 PF]: the tendencies of every plane */
        fault_stress S;
        if (!fault_invert(&S, 0, msg)) { printf("refused: %s\n", msg); return 0; }
        if (argc > 5) { fault_s1mag = (s32)(atof(argv[3]) * 65536.0); fault_s3mag = (s32)(atof(argv[4]) * 65536.0); fault_pf = (s32)(atof(argv[5]) * 65536.0); fault_mags = 1; }
        printf("%.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.6f\n", V(S.s1), V(S.s2), V(S.s3), S.phi / 65536.0);
        for (i = 0; i < nrows; i++) {
            s32 sn, tau, ts;
            if (rows[i].kind != 0 || !data_valid(&rows[i])) continue;
            fault_on_plane(&fault_last, &rows[i].d, &sn, &tau);
            ts = fault_slip_tendency(sn, tau);
            printf("%.7f %.7f %.7f %.7f %.7f %.6f %.6f\n", V(rows[i].d), sn / 1073741824.0, tau / 1073741824.0, ts == 0x7FFFFFFFL ? 1e9 : ts / 65536.0, 1.0 - sn / 1073741824.0);
        }
        return 0;
    }
    if (argc > 3 && argv[2][0] == 'd') {
        int j, c;
        printf("%ld\n", fault_dihedra(atoi(argv[3]), grid));
        for (j = 0; j < G; j++) { for (c = 0; c < G; c++) printf("%ld ", grid[(long)j * G + c]); printf("\n"); }
        return 0;
    }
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
