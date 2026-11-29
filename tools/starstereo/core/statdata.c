/*
 * STATDATA.C -- the statistics engine (stats.c) over the active dataset: the
 * report's added part (shape, uniformity, Fisher, the bootstrap cone), and
 * the weights -- Terzaghi's from a scanline or a hole, or any number column.
 */
#include <stdio.h>
#include <string.h>
#include "statdata.h"
#include "data.h"
#include "net.h"

void stat_report_more(char *out, const char *nl)
{
    st_shape S;
    st_fisher F;
    char a[16], b[16], c[16], d[16], e[16];
    int lev;
    s32 st;
    out[0] = 0;
    if (n < 2) return;
    analyse();
    if (dw) out += sprintf(out, "%sweighted by \"%s\" (the contours are not)%s", nl, cols[data_wcol].name, nl);
    stat_shape(&E, &S);
    fdec(a, S.p, 16, 2); fdec(b, S.g, 16, 2); fdec(c, S.r, 16, 2); fdec(d, S.b, 16, 2);
    if (S.c < 0) strcpy(e, "inf"); else fdec(e, S.c, 16, 2);
    out += sprintf(out, "%sshape (Vollmer 1990)%s P %s  G %s  R %s  B %s%s C %s (Woodcock 1977)%s", nl, nl, a, b, c, d, nl, e, nl);
    st = stat_bingham_test(&E, n, &lev);
    fdec(a, st, 16, 1);
    out += sprintf(out, " uniformity (Bingham): %s, %s%s", a,
                   lev == 1 ? "not uniform at 1%" : lev == 5 ? "not uniform at 5%" : "uniform can't be ruled out", nl);
    if (!stat_fisher(dv, n, dw, &F)) return;
    fatt(a, &F.mean, 0); fdec(b, F.rbar, 30, 4); fval(c, F.kappa);
    out += sprintf(out, "%sFisher (folded to S1)%s mean %s %s  R %s  kappa %s%s", nl, nl, akind ? "line" : "pole", a, b, c, nl);
    fval(a, F.a95); fval(b, F.t63);
    out += sprintf(out, " a95 %s  t63 %s%s", F.a95 >= FIX(180) ? "-" : a, F.t63 >= FIX(180) ? "-" : b, nl);
    if (n <= 1000 && !dw) {                              /* (200 resamples of n: quick at a thousand, slow past it on a 386) */
        fval(a, stat_bootstrap(dv, n, 200, &F.mean));
        sprintf(out, " bootstrap 95%% cone %s (200 resamples)%s", a, nl);
    }
    if (E.shape == ST_GIRDLE) strcat(out, " (a girdle: Fisher's numbers describe it poorly)"), strcat(out, nl);
}

long stat_terzaghi_column(const dvec *line, s32 wmax, char *msg)
{
    int c;
    long i, k = 0;
    char t[24];
    for (c = 0; c < ncols; c++) if (lower_eq(cols[c].name, "terzaghi")) break;
    if (c == ncols && !col_add(ncols, "terzaghi", CT_NUM, 3)) { strcpy(msg, "no room for another column"); return -1; }
    for (i = 0; i < nrows; i++) {
        s32 w = FIX(1);
        if (data_valid(&rows[i]) && rows[i].kind == 0) { w = stat_terzaghi(&rows[i].d, line, wmax); k++; }
        fdec(t, w, 16, 3);
        cell_put(&rows[i], c, t);
    }
    data_wcol = c;
    changed = 1;
    data_refresh();
    fdec(t, wmax, 16, 1);
    sprintf(msg, "Terzaghi weights (cap %s) for %ld planes, in \"terzaghi\": the statistics use them", t, k);
    return k;
}

int stat_cone_overlays(char *msg)
{
    st_fisher F;
    char a[16], b[16], c[16];
    s32 bc = 0;
    if (n < 2 || !stat_fisher(dv, n, dw, &F)) { strcpy(msg, "a cone needs two measurements or more"); return 0; }
    fatt(a, &F.mean, 0); fval(b, F.a95);
    ov_add(OV_LINE, &F.mean, 0, C_AXIS, 0, "mean");
    if (F.a95 < FIX(180)) ov_add(OV_SMALL, &F.mean, F.a95, C_AXIS, 0, "");
    if (n <= 1000 && !dw) {
        bc = stat_bootstrap(dv, n, 200, &F.mean);
        ov_add(OV_SMALL, &F.mean, bc, C_AXIS, 1, "");
        fval(c, bc);
        sprintf(msg, "Fisher mean %s: a95 %s (solid), bootstrap 95%% cone %s (dashed)", a, b, c);
    } else sprintf(msg, "Fisher mean %s: a95 %s", a, b);
    return 1;
}

int stat_weight_by(const char *name, char *msg)
{
    int c;
    if (!name || !name[0]) { data_wcol = -1; data_refresh(); strcpy(msg, "the statistics unweighted"); return 1; }
    for (c = 0; c < ncols; c++) if (lower_eq(cols[c].name, name)) break;
    if (c == ncols || cols[c].type != CT_NUM) { sprintf(msg, "\"%.20s\" isn't a column of numbers", name); return 0; }
    data_wcol = c;
    data_refresh();
    sprintf(msg, "the statistics weighted by \"%.20s\"", cols[c].name);
    return 1;
}
