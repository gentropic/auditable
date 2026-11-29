/* SETTEST.C -- the set finder (core/sets.c) on a file of plane attitudes (dip direction, dip a line), printed as
   JSON for test/settest.mjs: the k BIC chose, the BICs, each set's axis, kappa, share, members; and k-means at a
   given k. Usage: settest file [kmeans_k] */
#include <stdio.h>
#include <stdlib.h>
#include "sets.h"

static void fit_json(const set_fit *f)
{
    int j;
    s32 tr, pl;
    printf("{\"k\":%d,\"ll\":%.3f,\"bic\":%.3f,\"noise\":%.6f,\"outliers\":%ld,\"iters\":%d,\"sets\":[", f->k, f->ll / 256.0, f->bic / 256.0, f->noise / 1073741824.0, f->outliers, f->iters);
    for (j = 0; j < f->k; j++) {
        st_to_line(&f->axis[j], &tr, &pl);
        printf("%s{\"trend\":%.4f,\"plunge\":%.4f,\"kappa\":%.4f,\"pi\":%.6f,\"n\":%ld}", j ? "," : "", tr / 65536.0, pl / 65536.0,
               f->kappa[j] / 65536.0, f->pi[j] / 1073741824.0, f->cnt[j]);
    }
    printf("]}");
}

int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "r");
    static dvec d[20000];
    static unsigned char lab[20000];
    long n = 0, i;
    double a, b;
    set_fit F;
    s32 bic[SET_MAX + 1];
    int k, j;
    if (!f) return 2;
    while (n < 20000 && fscanf(f, "%lf %lf", &a, &b) == 2) { st_pole((s32)(a * 65536.0 + 0.5), (s32)(b * 65536.0 + 0.5), &d[n]); n++; }
    fclose(f);
    k = set_choose(d, n, SET_MAX, lab, &F, bic);
    if (k) set_order(&F, lab, n);
    printf("{\"n\":%ld,\"chosen\":%d,\"bics\":[", n, k);
    for (j = 0; j <= SET_MAX; j++) printf("%s%.3f", j ? "," : "", bic[j] == 0x7FFFFFFFL ? -1.0 : bic[j] / 256.0);
    printf("],\"em\":");
    if (k) fit_json(&F); else printf("null");
    printf(",\"labels\":\"");
    for (i = 0; i < n; i++) putchar(lab[i] == SET_NONE ? '-' : '1' + lab[i]);
    printf("\"");
    if (argc > 2 && set_kmeans(d, n, atoi(argv[2]), lab, &F)) { set_order(&F, lab, n); printf(",\"kmeans\":"); fit_json(&F); }
    printf("}\n");
    return 0;
}
