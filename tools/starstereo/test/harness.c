/*
 * HARNESS.C -- the engine, natively, for the cross-check against bearing
 * (test/identity.mjs and the other tests). Not part of STAR30.EXE.
 *
 *   harness cordic              CORDIC against itself over the circle (raw Q values)
 *   harness data P|L G < pairs  everything STAR30 computes for a dataset, as JSON
 *
 * Everything printed is the raw fixed-point integer; the test divides.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../core/stereo.h"

#ifndef MAXN                     /* (smaller for the 16-bit build, which has 640 KB of DOS) */
#define MAXN 200000L
#endif
#ifndef GMAX
#define GMAX 200
#endif
static dvec D[MAXN];
static long counts[GMAX * GMAX];

static void pv(const char *k, const dvec *v) { printf("\"%s\":[%ld,%ld,%ld]", k, (long)v->e, (long)v->n, (long)v->u); }

static int cordic(void)
{
    s32 a, c, s;
    int first = 1;
    printf("{\"rot\":[");
    for (a = -(400L << 16); a <= (400L << 16); a += 45875L) {          /* 0.7 degrees */
        cordic_rot(a, &c, &s);
        printf("%s[%ld,%ld,%ld,%ld]", first ? "" : ",", (long)a, (long)c, (long)s, (long)cordic_atan2(s, c));
        first = 0;
    }
    printf("],\"log2\":[");
    first = 1;
    for (a = 1000; a < 0x7FFFFFFFL / 3; a = a * 3 + 7) { printf("%s[%ld,%ld]", first ? "" : ",", (long)a, (long)log2_frac(a)); first = 0; }
    printf("],\"sqrt\":[");
    first = 1;
    for (a = 1; a < 0x7FFFFFFFL / 2; a = a * 5 + 3) { printf("%s[%ld,%ld]", first ? "" : ",", (long)a, (long)frac_sqrt(a)); first = 0; }
    printf("]}\n");
    return 0;
}

int main(int argc, char **argv)
{
    char line[256];
    long n = 0, i;
    int g, k, inf;
    s32 a1, a2, T[6], x, y, tr, pl, K, rbar;
    st_eigen E;
    dvec mean, circ[19];
    const char *p;
    int plane;

    if (argc > 1 && !strcmp(argv[1], "cordic")) return cordic();
    if (argc < 4 || strcmp(argv[1], "data")) { fprintf(stderr, "harness cordic | harness data P|L G < pairs\n"); return 2; }
    plane = argv[2][0] == 'P';
    g = atoi(argv[3]);
    while (fgets(line, sizeof line, stdin) && n < MAXN) {
        p = line;
        if (*p == '#') continue;
        k = st_parse_deg(p, &a1); if (!k) continue; p += k;
        while (*p == ' ' || *p == '\t' || *p == ',' || *p == '/') p++;
        k = st_parse_deg(p, &a2); if (!k) continue;
        if (plane) st_pole(a1, a2, &D[n]); else st_line(a1, a2, &D[n]);
        n++;
    }
    printf("{\"n\":%ld,\"d\":[", n);
    for (i = 0; i < n; i++) printf("%s[%ld,%ld,%ld]", i ? "," : "", (long)D[i].e, (long)D[i].n, (long)D[i].u);
    printf("],\"ea\":[");
    for (i = 0; i < n; i++) { st_project(&D[i], ST_EQUAL_AREA, &x, &y); printf("%s[%ld,%ld]", i ? "," : "", (long)x, (long)y); }
    printf("],\"wulff\":[");
    for (i = 0; i < n; i++) { st_project(&D[i], ST_EQUAL_ANGLE, &x, &y); printf("%s[%ld,%ld]", i ? "," : "", (long)x, (long)y); }
    printf("],\"back\":[");
    for (i = 0; i < n; i++) {
        if (plane) st_to_plane(&D[i], &tr, &pl); else st_to_line(&D[i], &tr, &pl);
        printf("%s[%ld,%ld]", i ? "," : "", (long)tr, (long)pl);
    }
    printf("],");
    st_tensor(D, n, T);
    printf("\"T\":[%ld,%ld,%ld,%ld,%ld,%ld],", (long)T[0], (long)T[1], (long)T[2], (long)T[3], (long)T[4], (long)T[5]);
    st_eigen3(T, &E);
    printf("\"val\":[%ld,%ld,%ld],", (long)E.val[0], (long)E.val[1], (long)E.val[2]);
    pv("v1", &E.vec[0]); printf(","); pv("v2", &E.vec[1]); printf(","); pv("v3", &E.vec[2]);
    K = st_woodcock(&E, &inf);
    printf(",\"shape\":%d,\"K\":%ld,\"Kinf\":%d,", E.shape, (long)K, inf);
    st_mean(D, n, &mean, &rbar);
    pv("mean", &mean); printf(",\"rbar\":%ld,", (long)rbar);
    st_gcircle(&D[0], circ, 19);
    printf("\"gc\":[");
    for (k = 0; k < 19; k++) printf("%s[%ld,%ld,%ld]", k ? "," : "", (long)circ[k].e, (long)circ[k].n, (long)circ[k].u);
    printf("],\"kambcos\":%ld,\"kamb\":[", (long)st_kamb_cos(n));
    st_counts(D, n, ST_EQUAL_AREA, g, st_kamb_cos(n), counts);
    for (k = 0; k < g * g; k++) printf("%s%ld", k ? "," : "", counts[k]);
    printf("],\"kambsig\":%ld,\"pct\":[", (long)st_kamb_sigma(n / 10, n));
    st_counts(D, n, ST_EQUAL_ANGLE, g, st_percent_cos(1L << 16), counts);
    for (k = 0; k < g * g; k++) printf("%s%ld", k ? "," : "", counts[k]);
    printf("]}\n");
    return 0;
}
