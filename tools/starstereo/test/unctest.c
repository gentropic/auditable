/* UNCTEST.C -- for test/unctest.mjs.
     unctest n K                              K standard normal deviates (unc_normal2), a line each
     unctest FILE SAZ SDIP DRAWS [KIN DD/DIP] the uncertainty run: "n draws caz cdip c_mean c_e1 c_e3 a95_0 a95_lo a95_hi
                                              k0 k_lo k_hi kin kin0[2] lo[2] hi[2]"; KIN: a kinematic analysis first */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "unc.h"
#include "kin.h"

#define D(v) ((v) / 65536.0)
int main(int argc, char **argv)
{
    char msg[200];
    unc_spec s;
    unc_result *r = (unc_result *)malloc(sizeof *r);
    kin_result kr;
    int have_kin = 0;
    if (argc > 2 && !strcmp(argv[1], "n")) {
        unsigned long st = 7;
        long k, K = atol(argv[2]);
        s32 g1, g2;
        for (k = 0; k < K; k += 2) { unc_normal2(&st, &g1, &g2); printf("%.6f\n%.6f\n", D(g1), D(g2)); }
        return 0;
    }
    if (argc < 5 || !r) { printf("unctest FILE SAZ SDIP DRAWS [KIN DD/DIP]\n"); return 2; }
    if (!data_load(argv[1], -1, msg)) { printf("load failed: %s\n", msg); return 2; }
    if (argc > 6) {
        kin_spec k;
        double dd = 0, dip = 0;
        sscanf(argv[6], "%lf/%lf", &dd, &dip);
        k.dd = (s32)(dd * 65536); k.dip = (s32)(dip * 65536); k.phi = 30L << 16; k.lat = 20L << 16; k.tlat = 0; k.nolim = 0;   /* (tlat 0: toppling's default 30) */
        if (!kin_analyse(&k, &kr, msg)) { printf("kin refused: %s\n", msg); return 0; }
        have_kin = 1;
    }
    s.saz = (s32)(atof(argv[2]) * 65536); s.sdip = (s32)(atof(argv[3]) * 65536); s.draws = atoi(argv[4]);
    if (!unc_run(&s, have_kin ? &kr : 0, r, msg)) { printf("refused: %s\n", msg); return 0; }
    printf("%ld %d %d %d %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %d %.4f %.4f %.4f %.4f %.4f %.4f\n", r->n, r->draws, r->caz, r->cdip,
           D(r->c_mean), D(r->c_e1), D(r->c_e3), D(r->a95_0), D(r->a95_lo), D(r->a95_hi), D(r->k0), D(r->k_lo), D(r->k_hi), r->kin,
           D(r->kin0[0]), D(r->kin0[1]), D(r->kin_lo[0]), D(r->kin_lo[1]), D(r->kin_hi[0]), D(r->kin_hi[1]));
    return 0;
}
