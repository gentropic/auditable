/* BINTEST.C -- the bins (STEREO.H) against the plain loop: the same counts, node for node, and how long each took.
     bintest FILE.CSV [WEIGHTED]
   The file read as StarStereo reads one; then every density method (Kamb, 1%, modified Kamb, kernel), on both nets,
   counted twice -- once with the bins forbidden (st_bins_min past n), once with them -- and the two grids compared.
   WEIGHTED 1: each direction weighed (1 + its row number mod 7, so the weights vary). Prints a line per case:
     ok|FAIL method proj  plain-seconds  bins-seconds  nodes
   exits 1 if any grid differs at any node. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "data.h"
#include "net.h"
#include "stereo.h"

int main(int argc, char **argv)
{
    char msg[200];
    static const int methods[] = { 1, 2, 4, 5 };
    static const char *const names[] = { "", "kamb", "1%", "", "modkamb", "kernel" };
    long *plain = (long *)malloc((size_t)G * G * sizeof(long)), i, nodes;
    s32 *w = 0;
    int mi, pj, fails = 0, weighted = argc > 2 && atoi(argv[2]);
    clock_t t0;
    double tp, tb;
    if (argc < 2) { printf("bintest FILE.CSV [WEIGHTED]\n"); return 2; }
    if (!data_load(argv[1], -1, msg)) { printf("load failed: %s\n", msg); return 2; }
    printf("%ld directions%s\n", n, weighted ? ", weighted" : "");
    if (weighted) {
        w = (s32 *)malloc((size_t)n * sizeof(s32));
        for (i = 0; i < n; i++) w[i] = (s32)(1 + i % 7) << 16;
        dw = w;
    }
    for (mi = 0; mi < 4; mi++) for (pj = 0; pj < 2; pj++) {
        int same = 1;
        st_bins_min = 0x7FFFFFFFL;                      /* the plain loop */
        t0 = clock(); data_count(methods[mi], pj, 0, 0); tp = (double)(clock() - t0) / CLOCKS_PER_SEC;
        memcpy(plain, counts, (size_t)G * G * sizeof(long));
        st_bins_min = 0;                                /* the bins, whatever n */
        t0 = clock(); data_count(methods[mi], pj, 0, 0); tb = (double)(clock() - t0) / CLOCKS_PER_SEC;
        for (i = 0, nodes = 0; i < (long)G * G; i++) { if (plain[i] != counts[i]) same = 0; if (counts[i] >= 0) nodes++; }
        if (!same) {
            fails++;
            for (i = 0; i < (long)G * G; i++) if (plain[i] != counts[i]) { printf("  node %ld: %ld vs %ld\n", i, plain[i], counts[i]); break; }
        }
        printf("%s  %-8s %-7s %8.2f s %8.2f s  %ld nodes\n", same ? "ok  " : "FAIL", names[methods[mi]], pj ? "wulff" : "schmidt", tp, tb, nodes);
        fflush(stdout);
    }
    if (w) { dw = 0; free(w); }
    printf(fails ? "%d differ\n" : "all the same\n", fails);
    return fails ? 1 : 0;
}
