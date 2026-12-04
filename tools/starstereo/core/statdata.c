/*
 * STATDATA.C -- the statistics engine (stats.c) over the active dataset: the
 * report's added part (shape, uniformity, Fisher, the bootstrap cone), and
 * the weights -- Terzaghi's from a scanline or a hole, or any number column.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "statdata.h"
#include "data.h"
#include "net.h"
#include "doc.h"
#include "sets.h"
#include "fault.h"
#include "kin.h"
#include "rose.h"
#include "unc.h"
#include "result.h"

set_fit stat_sets;                                       /* the last sets found (STATDATA.H) */
unsigned long stat_sets_fp; long stat_sets_rows = -1;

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
    if (dw) out += sprintf(out, "%sweighted by \"%s\" (the contours too)%s", nl, cols[data_wcol].name, nl);
    stat_shape(&E, &S);
    fdec(a, S.p, 16, 2); fdec(b, S.g, 16, 2); fdec(c, S.r, 16, 2); fdec(d, S.b, 16, 2);
    if (S.c < 0) strcpy(e, "inf"); else fdec(e, S.c, 16, 2);
    out += sprintf(out, "%sshape (Vollmer 1990)%s P %s  G %s  R %s  B %s%s C %s (Woodcock 1977)%s", nl, nl, a, b, c, d, nl, e, nl);
    fdec(a, S.i, 16, 2);
    out += sprintf(out, " intensity I %s (Lisle 1985: 0 uniform, 5 one direction)%s", a, nl);
    {   s32 bp;
        st = stat_bingham_test(&E, n, &lev, &bp);
        fdec(a, st, 16, 1);
        if (bp < 66) strcpy(b, "< 0.001"); else fdec(b, bp, 16, 3);   /* (66: a thousandth, in 65536ths) */
        out += sprintf(out, " uniformity (Bingham): %s, p %s: %s%s", a, b,
                       lev == 1 ? "not uniform at 1%" : lev == 5 ? "not uniform at 5%" : "uniform can't be ruled out", nl); }
    if (!stat_fisher(dv, n, dw, &F)) return;
    fatt(a, &F.mean, 0); fdec(b, F.rbar, 30, 4); fval(c, F.kappa);
    out += sprintf(out, "%sFisher (folded to S1)%s mean %s %s  R %s  kappa %s%s", nl, nl, akind ? "line" : "pole", a, b, c, nl);
    fval(a, F.a95); fval(b, F.t63);
    out += sprintf(out, " a95 %s  t63 %s%s", F.a95 >= FIX(180) ? "-" : a, F.t63 >= FIX(180) ? "-" : b, nl);
    if (!dw && n >= 10) {                                /* is it Fisher? (unweighted: the tests are for a plain sample) */
        st_fisherfit fit;
        if (stat_fisher_fit(dv, n, &F.mean, &fit)) {
            fdec(a, fit.me, 16, 2); fdec(b, fit.mu, 16, 2);
            out += sprintf(out, " is it Fisher? colatitudes Me %s, longitudes Mu %s:%s  %s%s", a, b, nl,
                           !fit.lme && !fit.lmu ? "not rejected at 5%"
                           : fit.lme && fit.lmu ? (fit.lme == 1 && fit.lmu == 1 ? "rejected at 1%, both" : "rejected at 5%, both")
                           : fit.lme ? (fit.lme == 1 ? "rejected at 1% (the spread isn't Fisher's)" : "rejected at 5% (the spread isn't Fisher's)")
                           : (fit.lmu == 1 ? "rejected at 1% (not round about the mean)" : "rejected at 5% (not round about the mean)"), nl);
        }
    }
    if (n <= 1000 && !dw) {                              /* (200 resamples of n: quick at a thousand, slow past it on a 386) */
        fval(a, stat_bootstrap(dv, n, 200, &F.mean));
        out += sprintf(out, " bootstrap 95%% cone %s (200 resamples)%s", a, nl);
    }
    if (!dw) {                                           /* Kent and Bingham: unweighted, as the tests */
        st_kent K;
        st_bingham B;
        if (stat_kent(dv, n, &K)) {
            fdec(a, K.kappa, 16, 1); fdec(b, K.beta, 16, 1); fdec(c, divsh(K.beta, K.kappa, 16), 16, 2);
            out += sprintf(out, "%sKent (FB5; Kent 1982, moments)%s kappa %s  beta %s  (oval %s; 0.5 the most)%s", nl, nl, a, b, c, nl);
            fatt(a, &K.g2, 0); fdec(b, K.e2, 16, 1); fdec(c, K.e3, 16, 1);
            out += sprintf(out, " major axis %s; the mean's 95%% cone %s x %s%s", a, b, c, nl);
        }
        if (stat_bingham(dv, n, &B)) {
            char f[16], g[16];
            fdec(a, B.k[1], 16, 1); fdec(b, B.k[2], 16, 1);
            out += sprintf(out, "%sBingham (maximum likelihood)%s k 0, %s, %s (for S1, S2, S3)%s", nl, nl, a, b, nl);
            fdec(a, B.c[0][1], 16, 1); fdec(b, B.c[0][2], 16, 1); fdec(f, B.c[2][0], 16, 1); fdec(g, B.c[2][1], 16, 1);
            out += sprintf(out, " 95%% cones: S1 %s x %s, S3 %s x %s (degrees)%s", B.c[0][1] >= FIX(90) ? "-" : a, B.c[0][2] >= FIX(90) ? "-" : b,
                           B.c[2][0] >= FIX(90) ? "-" : f, B.c[2][1] >= FIX(90) ? "-" : g, nl);
        }
    }
    if (E.shape == ST_GIRDLE) strcat(out, " (a girdle: Fisher's numbers describe it poorly; Bingham's S3 cone is its axis)"), strcat(out, nl);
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

/* ---- sets ---- */
int stat_find_sets(int method, int k, char *out, const char *nl)
{
    unsigned char *lab;
    set_fit F;
    s32 bic[SET_MAX + 1];
    long i, j;
    int c, s, best = 0;
    char a[16], b[16], e[16], g[16], t[24];
    out[0] = 0;
    if (n < 5) { strcpy(out, "sets need five measurements or more"); return -1; }
    if (!(lab = (unsigned char *)malloc((size_t)n + 1))) { strcpy(out, "no memory"); return -1; }
    if (method == 1) {
        if (k < 1 || k > SET_MAX || !set_kmeans(dv, n, k, lab, &F)) { free(lab); sprintf(out, "k-means can't make %d sets of %ld", k, n); return -1; }
        best = k;
    } else if (k) {
        if (k > SET_MAX || !set_em(dv, n, k, lab, &F)) { free(lab); sprintf(out, "%d sets don't fit (one empties out)", k); return -1; }
        best = k;
    } else best = set_choose(dv, n, SET_MAX, lab, &F, bic);
    if (best) set_order(&F, lab, n);
    stat_sets = F; stat_sets.k = best; stat_sets_fp = res_fingerprint(-1); stat_sets_rows = nrows;   /* (GCS's sets()) */
    for (c = 0; c < ncols; c++) if (lower_eq(cols[c].name, "set")) break;
    if (c == ncols && !col_add(ncols, "set", CT_NUM, 0)) { free(lab); strcpy(out, "no room for another column"); return -1; }
    for (i = j = 0; i < nrows; i++) {
        if (data_valid(&rows[i]) && rows[i].kind == akind) {
            sprintf(t, "%d", best && lab[j] != SET_NONE ? lab[j] + 1 : 0);
            cell_put(&rows[i], c, t);
            j++;
        } else cell_clear(&rows[i], c);
    }
    changed = 1;
    if (method == 1) out += sprintf(out, "%d sets by k-means on the sphere (axial)%s", best, nl);
    else if (k) out += sprintf(out, "%d sets by EM: bipolar Fisher distributions + a uniform background%s", best, nl);
    else {
        out += sprintf(out, "sets by EM: bipolar Fisher distributions + a uniform background;%show many by BIC (the lowest wins)%s", nl, nl);
        out += sprintf(out, " sets  ");
        for (s = 0; s <= SET_MAX; s++) out += sprintf(out, "%7d%s", s, s == best ? "*" : " ");
        out += sprintf(out, "%s BIC   ", nl);
        for (s = 0; s <= SET_MAX; s++) {
            if (bic[s] == 0x7FFFFFFFL) strcpy(a, "-"); else fdec(a, bic[s], 8, 1);
            out += sprintf(out, "%7s ", a);
        }
        out += sprintf(out, "%s", nl);
        if (!best) {
            sprintf(out, "%sno sets: the uniform sphere explains these %ld best%s", nl, n, nl);
            free(lab);
            return 0;
        }
    }
    out += sprintf(out, "%s set     n  %s kappa   a95  share   (drawn J1, J2 ...)%s", nl, akind ? "line    " : "plane   pole    ", nl);
    for (s = 0; s < best; s++) {
        dvec *m = (dvec *)malloc((size_t)F.cnt[s] * sizeof *m + sizeof *m);
        st_fisher Fi;
        long q = 0;
        if (m) for (i = 0; i < n; i++) if (lab[i] == s) m[q++] = dv[i];
        if (!m || q < 2 || !stat_fisher(m, q, 0, &Fi)) Fi.a95 = FIX(180);
        free(m);
        fatt(a, &F.axis[s], 1); fatt(b, &F.axis[s], 0);
        fdec(e, F.kappa[s], 16, 1);
        if (Fi.a95 >= FIX(180)) strcpy(g, "-"); else fdec(g, Fi.a95, 16, 1);
        fdec(t, mulsh(F.pi[s], FIX(100), 30), 16, 0);   /* (a per cent, Q16.16) */
        if (akind) out += sprintf(out, " %3d %5ld  %-7s %6s %5s %5s%%%s", s + 1, F.cnt[s], b, e, g, t, nl);
        else out += sprintf(out, " %3d %5ld  %-7s %-7s %6s %5s %5s%%%s", s + 1, F.cnt[s], a, b, e, g, t, nl);
        ov_add(OV_LINE, &F.axis[s], 0, C_AXIS, 0, (sprintf(t, "J%d", s + 1), t));   /* (J: a joint set, as in the field notebook) */
        if (!akind) ov_add(OV_PLANE, &F.axis[s], 0, C_AXIS, 1, "");
    }
    if (method != 1) {
        fdec(t, mulsh(F.noise, FIX(100), 30), 16, 1);
        out += sprintf(out, " background %s%%: %ld in no set (set 0)%s", t, F.outliers, nl);
    }
    sprintf(out, "%seach row's set is in the column \"set\"%s", nl, dw ? " (found unweighted)" : "");
    free(lab);
    data_refresh();
    return best;
}

int stat_split_by(const char *name, char *msg)
{
    int c, nv = 0, j, src = active, first = -1, li, nc, grp;
    char vals[MAXDS][CNAME], t[CNAME], nm[32], base[32], cn[CNAME];
    s32 nums[MAXDS], v = 0;
    long i, m, made = 0;
    held_row *h;
    coldef *cd = 0;
    if (active < 0) { strcpy(msg, "no dataset"); return -1; }
    for (c = 0; c < ncols; c++) if (lower_eq(cols[c].name, name)) break;
    if (c == ncols) { sprintf(msg, "no column \"%.20s\"", name); return -1; }
    for (i = 0; i < nrows; i++) {                        /* the values, in order (numbers by size) */
        cell_text(t, sizeof t, &rows[i], c);
        if (!t[0]) continue;
        if (cols[c].type != CT_TEXT) v = rows[i].x[c].v;
        for (j = 0; j < nv && strcmp(vals[j], t); j++) ;
        if (j < nv) continue;
        if (nv + ndocs >= MAXDS) { sprintf(msg, "\"%.20s\" has more values than a document has layers left", cols[c].name); return -1; }
        for (j = nv; j > 0 && (cols[c].type != CT_TEXT ? nums[j - 1] > v : strcmp(vals[j - 1], t) > 0); j--) {
            strcpy(vals[j], vals[j - 1]); nums[j] = nums[j - 1];
        }
        strcpy(vals[j], t); nums[j] = v; nv++;
    }
    if (!nv) { sprintf(msg, "\"%.20s\" is empty", cols[c].name); return -1; }
    strcpy(base, ds_name[src]); strcpy(cn, cols[c].name);
    {   int sl = doc_layer_of(src);                      /* the new layers in a group of their own, where the source was */
        sprintf(nm, "%.18s by %.10s", base, cn);
        grp = doc_group_make(nm, sl >= 0 ? layers[sl].group : -1);
    }
    for (j = 0; j < nv; j++) {
        doc_select(src);
        nc = ncols;
        if (!(h = (held_row *)calloc((size_t)nrows + 1, sizeof *h))) { strcpy(msg, "no memory"); return -1; }
        if (nc && !(cd = (coldef *)malloc(nc * sizeof *cd))) { free(h); strcpy(msg, "no memory"); return -1; }
        if (nc) memcpy(cd, cols, nc * sizeof *cd);
        for (i = m = 0; i < nrows; i++) {
            cell_text(t, sizeof t, &rows[i], c);
            if (!strcmp(t, vals[j]) && held_take(&h[m], &rows[i], nc)) m++;
        }
        sprintf(nm, "%.16s %.6s=%.6s", base, cols[c].name, vals[j]);
        sprintf(t, "%.6s = %.12s", cols[c].name, vals[j]);
        if (doc_from_held(nm, h, m, cd, nc) >= 0) {
            int nl_ = doc_layer_of(active);
            if (nl_ >= 0) { layers[nl_].circles = 0; layers[nl_].group = grp; }   /* (the poles in a colour each: that's the point of it) */
            made++;
            if (first < 0) first = active;
            sprintf(data_hist, "split from %.40s by %.60s", base, t);
        }
        held_free(h, m, nc);
        free(h); free(cd); cd = 0;
    }
    if ((li = doc_layer_of(src)) >= 0) layers[li].visible = 0;
    doc_tidy();                                          /* (the group together in the stack; gone if nothing was made) */
    if (first >= 0) doc_select(first);
    sprintf(msg, "%ld layers, one for each value of \"%.20s\" (%.40s hidden)", made, cn, base);
    return (int)made;
}

/* ---- two groups compared ---- */
static long group_of(int c, const char *v, dvec *out)
{
    long i, k = 0;
    char t[CNAME];
    for (i = 0; i < nrows; i++) {
        if (!data_valid(&rows[i]) || rows[i].kind != akind) continue;
        cell_text(t, sizeof t, &rows[i], c);
        if (lower_eq(t, v)) out[k++] = rows[i].d;
    }
    return k;
}
int stat_compare_groups(const char *name, const char *va, const char *vb, char *out, const char *nl)
{
    int c;
    long na, nb;
    dvec *a, *b;
    st_compare r;
    char s1[16], s2[16], s3[16], s4[16];
    for (c = 0; c < ncols; c++) if (lower_eq(cols[c].name, name)) break;
    if (c == ncols) { sprintf(out, "no column \"%.20s\"", name); return 0; }
    if (!(a = (dvec *)malloc((size_t)(2 * nrows + 2) * sizeof *a))) { strcpy(out, "no memory"); return 0; }
    b = a + nrows + 1;
    na = group_of(c, va, a); nb = group_of(c, vb, b);
    if (!stat_compare(a, na, b, nb, &r)) {
        free(a);
        sprintf(out, "%.20s = %.12s has %ld %s, %.12s has %ld: three each at least", cols[c].name, va, na, akind ? "lines" : "planes", vb, nb);
        return 0;
    }
    free(a);
    out += sprintf(out, "%.20s = %.12s (%ld) against %.20s = %.12s (%ld)%s", cols[c].name, va, na, cols[c].name, vb, nb, nl);
    fatt(s1, &r.m1, akind == 0); fatt(s2, &r.m2, akind == 0); fdec(s3, r.angle, 16, 1);
    out += sprintf(out, " mean %s %s and %s, %s apart%s", akind ? "lines" : "planes", s1, s2, s3, nl);
    fdec(s1, r.fmean, 16, 2);
    out += sprintf(out, "%ssame mean direction? (Watson; FLE 1987)%s F %s on %ld, %ld: %s%s", nl, nl, s1, r.dm1, r.dm2,
                   r.lmean == 1 ? "different at 1%" : r.lmean == 5 ? "different at 5%" : "not shown different at 5%", nl);
    fdec(s1, r.k1, 16, 1); fdec(s2, r.k2, 16, 1); fdec(s4, r.fdisp, 16, 2);
    out += sprintf(out, "%ssame spread? kappa %s and %s%s F %s on %ld, %ld (two-sided): %s%s", nl, s1, s2, nl, s4, r.dd1, r.dd2,
                   r.ldisp == 1 ? "different at 1%" : r.ldisp == 5 ? "different at 5%" : "not shown different at 5%", nl);
    sprintf(out, "%s(approximate tests, for clusters: kappa 3 or more; unweighted)%s", nl, nl);
    return 1;
}

/* ---- set spacing ---- */
static int cmp_long(const void *a, const void *b) { long x = *(const long *)a, y = *(const long *)b; return x < y ? -1 : x > y; }
int stat_spacing(const char *setcol, const char *poscol, const dvec *line, st_spacing *out, int max, char *err)
{
    int cs, cp, nv = 0, j, dec;
    char vals[MAXDS][CNAME], t[CNAME];
    long i, k, *pos, p10 = 1;
    dvec *dirs;
    for (cs = 0; cs < ncols && !lower_eq(cols[cs].name, setcol); cs++) ;
    for (cp = 0; cp < ncols && !lower_eq(cols[cp].name, poscol); cp++) ;
    if (cs == ncols) { sprintf(err, "no column \"%.20s\"", setcol); return 0; }
    if (cp == ncols || cols[cp].type != CT_NUM) { sprintf(err, "\"%.20s\" isn't a column of numbers (distances along the line)", poscol); return 0; }
    dec = cols[cp].dec;
    for (j = 0; j < dec; j++) p10 *= 10;
    for (i = 0; i < nrows; i++) {                        /* the sets */
        if (!data_valid(&rows[i]) || rows[i].kind != 0) continue;
        cell_text(t, sizeof t, &rows[i], cs);
        if (!t[0] || !strcmp(t, "0")) continue;
        for (j = 0; j < nv && strcmp(vals[j], t); j++) ;
        if (j == nv && nv < MAXDS && nv < max) {         /* in order: numbers by size, text alphabetically */
            for (j = nv; j > 0 && (cols[cs].type != CT_TEXT ? atol(vals[j - 1]) > atol(t) : strcmp(vals[j - 1], t) > 0); j--) strcpy(vals[j], vals[j - 1]);
            strcpy(vals[j], t); nv++;
        }
    }
    if (!nv) { sprintf(err, "no planes with a value in \"%.20s\"", cols[cs].name); return 0; }
    if (!(pos = (long *)malloc((size_t)(nrows + 1) * (sizeof *pos + sizeof *dirs)))) { strcpy(err, "no memory"); return 0; }
    dirs = (dvec *)(pos + nrows + 1);
    for (j = 0; j < nv; j++) {
        st_spacing *o = &out[j];
        st_fisher F;
        s32 cd;
        long sum = 0, app, *sp;
        memset(o, 0, sizeof *o);
        strcpy(o->set, vals[j]);
        for (i = k = 0; i < nrows; i++) {
            if (!data_valid(&rows[i]) || rows[i].kind != 0) continue;
            cell_text(t, sizeof t, &rows[i], cs);
            if (strcmp(t, vals[j]) || !CELL_FINITE(rows[i].x[cp].v)) continue;   /* (empty, inf: no position) */
            pos[k] = rows[i].x[cp].v; dirs[k] = rows[i].d; k++;
        }
        o->n = k;
        if (k < 3 || !stat_fisher(dirs, k, 0, &F)) continue;         /* (too few: n says how many) */
        qsort(pos, (size_t)k, sizeof *pos, cmp_long);
        cd = st_dot(&F.mean, line); if (cd < 0) cd = -cd;           /* |cos delta| */
        app = pos[k - 1] - pos[0];                                 /* the apparent spacings' sum */
        sp = pos;                                                  /* the spacings, in place: normal ones, 1/256ths of a column unit */
        for (i = 0; i + 1 < k; i++) { sp[i] = mulsh((s32)(pos[i + 1] - pos[i]), cd, 22); sum += sp[i]; }
        qsort(sp, (size_t)(k - 1), sizeof *sp, cmp_long);
        o->ok = 1;
        o->pole = F.mean;
        o->delta = frac_acos(cd);
        o->apparent = divsh((s32)app, (s32)((k - 1) * p10), 16);
        o->normal = divsh((s32)sum, (s32)((k - 1) * p10), 8);
        o->median = divsh((s32)((k - 1) % 2 ? sp[(k - 1) / 2] : (sp[(k - 1) / 2 - 1] + sp[(k - 1) / 2]) / 2), (s32)p10, 8);
        o->per_unit = sum > 0 ? divsh((s32)((k - 1) * p10), (s32)sum, 24) : 0;
    }
    free(pos);
    return nv;
}
int stat_set_spacing(const char *setcol, const char *poscol, const dvec *line, char *out, const char *nl)
{
    st_spacing S[MAXDS];
    char a[16], b[16], c[16], d[16], e[16];
    int m = stat_spacing(setcol, poscol, line, S, MAXDS, out), j, made = 0, cp;
    if (!m) return 0;
    for (cp = 0; cp < ncols && !lower_eq(cols[cp].name, poscol); cp++) ;
    fatt(a, line, 0);
    out += sprintf(out, "set spacing along %s (Priest & Hudson 1976), in the units of \"%.20s\"%s%s", a, cols[cp].name, nl, nl);
    out += sprintf(out, " set   n  pole     delta  apparent    normal    median  per unit%s", nl);
    for (j = 0; j < m; j++) {
        if (!S[j].ok) { out += sprintf(out, " %-4.4s %3ld  (too few with a distance)%s", S[j].set, S[j].n, nl); continue; }
        fatt(a, &S[j].pole, 0); fdec(b, S[j].delta, 16, 0);
        fdec(c, S[j].apparent, 16, 2); fdec(d, S[j].normal, 16, 2); fdec(e, S[j].median, 16, 2);
        out += sprintf(out, " %-4.4s %3ld  %-7s %5s %9s %9s %9s", S[j].set, S[j].n, a, b, c, d, e);
        if (S[j].per_unit > 0) { fdec(a, S[j].per_unit, 16, 3); out += sprintf(out, " %9s", a); }
        out += sprintf(out, "%s", nl);
        made++;
    }
    sprintf(out, "%snormal = apparent x cos(delta): delta between the set's mean pole and the line%s", nl, nl);
    return made > 0;
}

/* ---- Kent's and Bingham's cones, drawn ---- */
int stat_kent_overlays(char *msg)
{
    st_kent K;
    char a[16], b[16], c[16];
    if (n < 5 || !stat_kent(dv, n, &K)) { strcpy(msg, "Kent's distribution needs five measurements or more, and one mode"); return 0; }
    ov_add(OV_LINE, &K.g1, 0, C_AXIS, 0, "Kent");
    ov_ellipse(&K.g1, &K.g2, K.e2, K.e3, C_AXIS, 0);
    fatt(a, &K.g1, 0); fdec(b, K.e2, 16, 1); fdec(c, K.e3, 16, 1);
    sprintf(msg, "Kent's mean %s: its 95%% cone %s x %s", a, b, c);
    return 1;
}
int stat_bingham_overlays(char *msg)
{
    st_bingham B;
    char a[16], b[16], c[16], d[16];
    if (n < 5 || !stat_bingham(dv, n, &B)) { strcpy(msg, "Bingham's distribution needs five measurements or more"); return 0; }
    ov_add(OV_LINE, &B.E.vec[0], 0, C_AXIS, 0, "S1");
    ov_add(OV_LINE, &B.E.vec[2], 0, C_AXIS, 0, "S3");
    ov_ellipse(&B.E.vec[0], &B.E.vec[1], B.c[0][1], B.c[0][2], C_AXIS, 0);
    ov_ellipse(&B.E.vec[2], &B.E.vec[0], B.c[2][0], B.c[2][1], C_AXIS, 1);
    fdec(a, B.c[0][1], 16, 1); fdec(b, B.c[0][2], 16, 1); fdec(c, B.c[2][0], 16, 1); fdec(d, B.c[2][1], 16, 1);
    sprintf(msg, "Bingham's 95%% cones: S1 %s x %s (solid), S3 %s x %s (dashed)", a, b, c, d);
    return 1;
}
int stat_axis_cone(const dvec *poles, long k, char *s)
{
    st_bingham B;
    char a[16], b[16];
    s[0] = 0;
    if (k < 5 || !stat_bingham(poles, k, &B)) return 0;
    ov_ellipse(&B.E.vec[2], &B.E.vec[0], B.c[2][0], B.c[2][1], C_AXIS, 0);
    fdec(a, B.c[2][0], 16, 1); fdec(b, B.c[2][1], 16, 1);
    sprintf(s, "%s x %s", B.c[2][0] >= FIX(90) ? "-" : a, B.c[2][1] >= FIX(90) ? "-" : b);
    return 1;
}

/* ---- faults: the slip and the kinematic axes (FAULT.H) ---- */
int stat_faults(char *out, const char *nl)
{
    fault_kin K;
    fault_cols fc;
    char a[16], b[16];
    if (!fault_kinematic(&K) || !K.faults) {
        fault_find_cols(&fc);
        sprintf(out, "No faults here. A fault is a plane with its slip line in two columns named%s"
                     "trend and plunge (or one named rake: 0-180 from the strike, right-hand%s"
                     "rule), and its sense in a column named sense (normal, reverse, dextral,%s"
                     "sinistral -- or N R D S, or 1 2 3 4). Rename a column to make it one.", nl, nl, nl);
        return 0;
    }
    fdec(a, K.off_mean, 16, 1); fdec(b, K.off_max, 16, 1);
    /* (every line within 78 columns: STAR30's text screen, STAR93's text window) */
    out += sprintf(out, "%ld fault%s (planes with their slip lines), %ld with a sense of movement%s", K.faults, K.faults == 1 ? "" : "s", K.sensed, nl);
    if (K.sensed < K.faults) out += sprintf(out, "(the other %ld are left out below)%s", K.faults - K.sensed, nl);
    out += sprintf(out, "Slip lines off their planes: %s degrees on average, %s at most.%s", a, b, nl);
    if (!K.ok) { sprintf(out, "%sno kinematic axes: %s%s", nl, K.sensed ? "they cancel out" : "no fault has a sense", nl); return 1; }
    out += sprintf(out, "%sKinematic axes, the moment tensors summed (Marrett & Allmendinger 1990):%s", nl, nl);
    fatt(a, &K.p, 0); fdec(b, K.M.val[2], 30, 3);
    out += sprintf(out, "  P  %-7s %7s   shortening%s", a, b, nl);
    fatt(a, &K.b, 0); fdec(b, K.M.val[1], 30, 3);
    out += sprintf(out, "  B  %-7s %7s%s", a, b, nl);
    fatt(a, &K.t, 0); fdec(b, K.M.val[0], 30, 3);
    out += sprintf(out, "  T  %-7s %7s   extension%s", a, b, nl);
    return 1;
}

/* ---- the stress inversion, in words (FAULT.H) -- every line within 78 columns ---- */
int stat_stress(char *out, const char *nl, int boot, int draw, int method)
{
    fault_stress S;
    char a[16], b[16], c[16], err[120];
    s32 p1, p2, p3, tr;
    int k, last = 0, most = 1, j, w;
    if (!(method ? fault_optimise(&S, err) : fault_invert(&S, boot, err))) { sprintf(out, "No stress: %s.", err); return 0; }
    if (method) out += sprintf(out, "Stress from %ld faults (rotational optimisation, Delvaux & Sperner 2003:%s"
                                    "  from Michael's answer, the misfit itself made least)%s%s", S.n, nl, nl, nl);
    else out += sprintf(out, "Stress from %ld faults (Michael 1984:%s  each slips along the shear on its plane)%s%s", S.n, nl, nl, nl);
    fatt(a, &S.s1, 0); out += sprintf(out, "  s1  %-7s  the most compressive", a);
    if (S.boot) { fdec(b, S.c1, 16, 1); out += sprintf(out, "     95%% cone %5s deg", b); }
    fatt(a, &S.s2, 0); out += sprintf(out, "%s  s2  %s%s", nl, a, nl);
    fatt(a, &S.s3, 0); out += sprintf(out, "  s3  %-7s  the least compressive", a);
    if (S.boot) { fdec(b, S.c3, 16, 1); out += sprintf(out, "    95%% cone %5s deg", b); }
    fdec(a, S.phi, 16, 2);
    out += sprintf(out, "%s  phi = (s2 - s3)/(s1 - s3) = %s", nl, a);
    if (S.boot) { fdec(b, S.phi_lo, 16, 2); fdec(c, S.phi_hi, 16, 2); out += sprintf(out, ", 95%%: %s to %s (%d refits)", b, c, S.boot); }
    out += sprintf(out, "%s", nl);
    /* Anderson's regime: which axis stands nearest the vertical */
    st_to_line(&S.s1, &tr, &p1); st_to_line(&S.s2, &tr, &p2); st_to_line(&S.s3, &tr, &p3);
    out += sprintf(out, "  %s%s%s", p1 >= p2 && p1 >= p3 ? "normal faulting (s1 the nearest vertical)" : p2 >= p3 ? "strike-slip faulting (s2 the nearest vertical)"
                                                                                              : "thrust faulting (s3 the nearest vertical)", nl, nl);
    fdec(a, S.misfit_mean, 16, 1); fdec(b, S.misfit_max, 16, 1);
    out += sprintf(out, "Each slip against the shear the stress puts on its plane:%s  %s degrees on average, %s at most%s", nl, a, b, nl);
    for (k = 0; k < 18; k++) { if (S.hist[k]) last = k; if (S.hist[k] > most) most = S.hist[k]; }
    for (k = 0; k <= last; k++) {
        out += sprintf(out, "  %3d-%-3d %4d  ", 10 * k, 10 * k + 10, S.hist[k]);
        w = (int)((long)S.hist[k] * 50 / most); if (S.hist[k] && !w) w = 1;
        for (j = 0; j < w; j++) *out++ = '#';
        out += sprintf(out, "%s", nl);
    }
    if (draw) {
        ov_add(OV_LINE, &S.s1, 0, C_AXIS, 0, "s1"); ov_add(OV_LINE, &S.s2, 0, C_AXIS, 0, "s2"); ov_add(OV_LINE, &S.s3, 0, C_AXIS, 0, "s3");
        if (S.boot) { ov_add(OV_SMALL, &S.s1, S.c1, C_AXIS, 1, 0); ov_add(OV_SMALL, &S.s3, S.c3, C_AXIS, 1, 0); }
    }
    return 1;
}

/* ---- slip and dilation tendency, in words (FAULT.H) ---- */
int stat_tendency(char *out, const char *nl)
{
    char a[16], b[16], c[16];
    long i, k, m = 0, ready = 0, top[10];
    s32 sn, tau, ts, td, tsmax = 0, tdmax = 0, key[10];
    acc64 sts, std;
    int j, q, nt = 0;
    if (!fault_have) { sprintf(out, "No stress held: Stress inversion (or \"stress\") on a dataset of faults first."); return 0; }
    acc_zero(&sts); acc_zero(&std);
    for (i = 0; i < nrows; i++) {
        if (rows[i].kind != 0 || !data_valid(&rows[i])) continue;
        fault_on_plane(&fault_last, &rows[i].d, &sn, &tau);
        td = FIX(1) - (sn >> 14);
        ts = fault_slip_tendency(sn, tau);
        if (ts > FIX(100)) ts = FIX(100);
        m++; acc_add(&std, td); if (td > tdmax) tdmax = td;
        if (fault_mags) { acc_add(&sts, ts); if (ts > tsmax) tsmax = ts; if (ts >= 39322L) ready++; }   /* (0.6 in Q16.16) */
        /* the ten likeliest: to slip, or (no magnitudes) to open */
        {   s32 v = fault_mags ? ts : td;
            for (q = 0; q < nt && key[q] >= v; q++) ;
            if (q < 10) {
                for (j = nt < 10 ? nt : 9; j > q; j--) { key[j] = key[j - 1]; top[j] = top[j - 1]; }
                key[q] = v; top[q] = i; if (nt < 10) nt++;
            }
        }
    }
    if (!m) { sprintf(out, "No planes in %.40s to read against the stress.", ds_name[active >= 0 ? active : 0]); return 0; }
    out += sprintf(out, "Slip and dilation tendency of %ld plane%s, under the stress held%s", m, m == 1 ? "" : "s", nl);
    fatt(a, &fault_last.s1, 0); fatt(b, &fault_last.s3, 0); fdec(c, fault_last.phi, 16, 2);
    out += sprintf(out, "(s1 %s, s3 %s, phi %s, from %ld faults)%s", a, b, c, fault_last.n, nl);
    if (fault_mags) {
        fval(a, fault_s1mag); fval(b, fault_s3mag); fval(c, fault_pf);
        out += sprintf(out, "magnitudes: s1 %s, s3 %s, pore pressure %s%s%s", a, b, c, nl, nl);
        fdec(a, acc_div(&sts, (s32)m), 16, 2); fdec(b, tsmax, 16, 2);
        out += sprintf(out, "  slip tendency tau/sn (Morris et al. 1996): mean %s, most %s%s", a, b, nl);
        out += sprintf(out, "    %ld at or past 0.6 (Byerlee's friction): ready to slip%s", ready, nl);
    } else out += sprintf(out, "%s  no magnitudes given: the slip tendency needs the sizes of s1 and s3%s", nl, nl);
    fdec(a, acc_div(&std, (s32)m), 16, 2); fdec(b, tdmax, 16, 2);
    out += sprintf(out, "  dilation tendency (s1 - sn)/(s1 - s3) (Ferrill et al. 1999):%s    mean %s, most %s%s%s", nl, a, b, nl, nl);
    out += sprintf(out, "  the %d likeliest to %s:%s     row  plane    %s%s", nt, fault_mags ? "slip" : "open", nl, fault_mags ? "  slip  dilation" : "dilation", nl);
    for (k = 0; k < nt; k++) {
        i = top[k];
        fault_on_plane(&fault_last, &rows[i].d, &sn, &tau);
        fatt(a, &rows[i].d, 1); fdec(c, FIX(1) - (sn >> 14), 16, 2);
        if (fault_mags) { ts = fault_slip_tendency(sn, tau); if (ts > FIX(100)) ts = FIX(100); fdec(b, ts, 16, 2); out += sprintf(out, "  %6ld  %-7s %6s  %6s%s", i + 1, a, b, c, nl); }
        else out += sprintf(out, "  %6ld  %-7s %6s%s", i + 1, a, c, nl);
    }
    return 1;
}

/* ---- several stresses, in words (FAULT.H) ---- */
int stat_phases(char *out, const char *nl, int want, int draw)
{
    static fault_phases P;
    char a[16], b[16], c[16], d[16], err[120], lab[8];
    s32 tr, p1, p2, p3;
    long tot = 0;
    int k;
    if (!fault_separate(&P, want, err)) { sprintf(out, "No phases: %s.", err); return 0; }
    for (k = 0; k < P.nph; k++) tot += P.ph[k].n;
    out += sprintf(out, "%d stress%s among %ld faults, in the manner of Yamaji's (2000) multiple%s", P.nph, P.nph == 1 ? "" : "es", tot + P.none, nl);
    out += sprintf(out, "inverse method: %ld subsets of 4 fitted; the stresses by consensus%s%s", P.subsets, nl, nl);
    out += sprintf(out, "  phase  faults  s1       s3        phi  misfit  regime%s", nl);
    for (k = 0; k < P.nph; k++) {
        fatt(a, &P.ph[k].s1, 0); fatt(b, &P.ph[k].s3, 0); fdec(c, P.ph[k].phi, 16, 2); fdec(d, P.ph[k].misfit_mean, 16, 1);
        st_to_line(&P.ph[k].s1, &tr, &p1); st_to_line(&P.ph[k].s2, &tr, &p2); st_to_line(&P.ph[k].s3, &tr, &p3);
        out += sprintf(out, "  %5d  %6ld  %-7s  %-7s  %5s  %5s   %s%s", k + 1, P.ph[k].n, a, b, c, d,
                       p1 >= p2 && p1 >= p3 ? "normal" : p2 >= p3 ? "strike-slip" : "thrust", nl);
        if (draw) {
            sprintf(lab, "%d:s1", k + 1); ov_add(OV_LINE, &P.ph[k].s1, 0, C_AXIS, 0, lab);
            sprintf(lab, "%d:s3", k + 1); ov_add(OV_LINE, &P.ph[k].s3, 0, C_AXIS, 0, lab);
        }
    }
    out += sprintf(out, "%s  %ld fault%s explained by none of them (past 30 degrees)%s", nl, P.none, P.none == 1 ? "" : "s", nl);
    out += sprintf(out, "%sEach fault's phase is in the column \"phase\": split by it for layers.%s", nl, nl);
    sprintf(out, "The stress held now is phase 1's.%s", nl);
    return 1;
}

/* ---- kinematic analysis of a slope, in words (KIN.H) ---- */
static void pct(char *t, long num, long of) { fdec(t, of ? divsh((s32)num * 100L, (s32)of, 16) : 0, 16, 1); }
int stat_kinematic(char *out, const char *nl, const kin_spec *s, int show)
{
    kin_result *rp = (kin_result *)calloc(1, sizeof *rp);
    char err[120], a[16], b[16], c[16], t[16], p[16], *o0 = out;
    dvec fp;
    int ri;
    if (!rp) { strcpy(out, "No analysis: out of memory."); return 0; }
    if (!kin_analyse(s, rp, err)) { sprintf(out, "No analysis: %s.", err); free(rp); return 0; }
    if ((ri = res_for(RK_KIN, s, "Kinematic analysis")) < 0) { strcpy(out, "No analysis: too many results (remove some)."); kin_free(rp); free(rp); return 0; }
    st_pole(s->dd, s->dip, &fp); fatt(a, &fp, 1); fval(b, s->phi); fval(c, s->lat); fval(t, rp->s.tlat);
    out += sprintf(out, "Kinematic analysis of %ld planes against a slope face%s", rp->planes, nl);
    out += sprintf(out, "(Markland 1972; Hoek & Bray 1981; Goodman 1976)%s%s", nl, nl);
    out += sprintf(out, "  slope face %s, friction angle %s%s", a, b, nl);
    if (s->nolim) out += sprintf(out, "  lateral limits: none for planar sliding, +/-%s for flexural toppling%s", t, nl);
    else out += sprintf(out, "  lateral limits +/-%s for planar sliding, +/-%s for flexural toppling%s", c, t, nl);
    out += sprintf(out, "%s", nl);
    pct(p, rp->planar, rp->planes);
    out += sprintf(out, "  planar sliding       %6ld of %6ld planes        %5s%%%s", rp->planar, rp->planes, p, nl);
    pct(p, rp->topple, rp->planes);
    if (rp->topple_ok) out += sprintf(out, "  flexural toppling    %6ld of %6ld planes        %5s%%%s", rp->topple, rp->planes, p, nl);
    else out += sprintf(out, "  flexural toppling    none: the face is no steeper than phi%s", nl);
    pct(p, rp->wedge1, rp->pairs);
    out += sprintf(out, "  wedge sliding        %6ld of %6ld intersections %5s%%%s", rp->wedge1, rp->pairs, p, nl);
    pct(p, rp->wedge2, rp->pairs);
    out += sprintf(out, "    on one plane only  %6ld (the secondary zone)    %5s%%%s", rp->wedge2, p, nl);
    if (rp->s.dip <= rp->s.phi) out += sprintf(out, "%s  The face is no steeper than the friction angle: nothing can slide.%s", nl, nl);
    out += sprintf(out, "%sEach plane's modes are in the column \"kinematic\".%s", nl, nl);
    sprintf(out, "(Direct toppling is not analysed.)%s", nl);
    results[ri].pay = rp; results[ri].mode = show;
    sprintf(results[ri].name, "Slope %s", a);
    res_text(ri, o0);
    if (show) res_show_only(ri); else results[ri].shown = 0;
    res_made = ri;
    return 1;
}

/* ---- a rose, a histogram, in words (ROSE.H) ---- */
int stat_rose(char *out, const char *nl, const rose_spec *s, int hist)
{
    static const char *const RWHAT[3] = { "strike (planes, right-hand rule)", "dip direction (planes)", "trend (lines)" };
    static const char *const HWHAT[3] = { "dip (planes)", "plunge (lines)", "rake (the faults' slip)" };
    rose_result *rp = (rose_result *)malloc(sizeof *rp);
    char err[120], a[16], b[16], c[16], *o0 = out;
    int k, wd, ri;
    if (!rp) { strcpy(out, "No chart: out of memory."); return 0; }
    if (!rose_compute(s, hist, rp, err)) { sprintf(out, "No %s: %s.", hist ? "histogram" : "rose", err); free(rp); return 0; }
    if ((ri = res_for(hist ? RK_HIST : RK_ROSE, s, hist ? "Histogram" : "Rose diagram")) < 0) { strcpy(out, "No chart: too many results (remove some)."); free(rp); return 0; }
    if (!res_charts_many) show_mohr = 0;                 /* (one thing in the net's place; STAR93's are tabs) */
    wd = (int)(s->width >> 16);
    fdec(a, s->offset, 16, 0);
    if (!hist) {
        out += sprintf(out, "Rose of the %s: %ld measured%s", RWHAT[s->what], rp->n, nl);
        out += sprintf(out, "%d deg bins from %s, %s; petals by %s%s%s", wd, a, s->bidir ? "both ways" : "one way",
                       s->area ? "area (the square root)" : "length", s->weighted && data_wcol >= 0 ? ", weighted" : "", nl);
        fdec(a, rp->mean, 16, 1); fdec(b, rp->rbar, 30, 3);
        out += sprintf(out, "%s  mean %s%s, resultant R %s%s", nl, a, s->bidir ? " (an axis: doubled angles)" : "", b, nl);
        fdec(a, rp->z, 16, 2);
        if (rp->p < 66) strcpy(b, "< 0.001"); else fdec(b, rp->p, 16, 4);
        out += sprintf(out, "  Rayleigh's test: Z %s, p %s%s    %s%s", a, b, nl,
                       rp->p < FIX(1) / 100 ? "not uniform at 1%: a preferred direction" : rp->p < FIX(1) / 20 ? "not uniform at 5%" : "could be uniform", nl);
        if (s->weighted && data_wcol >= 0) out += sprintf(out, "  (weighted: the test is approximate, made for counts)%s", nl);
        if (s->kernel > 0) { fdec(c, s->kernel, 16, 0); out += sprintf(out, "  the smoothed rose: within %s deg of each, 1 - (d/h)^2%s", c, nl); }
    } else {
        out += sprintf(out, "Histogram of the %s: %ld measured%s", HWHAT[s->what], rp->n, nl);
        fdec(b, rp->hmean, 16, 1);
        out += sprintf(out, "%d deg bins; the mean %s%s", wd, b, nl);
    }
    out += sprintf(out, "%s", nl);
    for (k = 0; k < rp->nb; k++) {                         /* the bins, four to a line */
        int from = (int)((hist ? 0 : s->offset >> 16) + k * wd) % 360;
        int to;
        fdec(c, rp->bin[k], 16, s->weighted && data_wcol >= 0 ? 1 : 0);
        to = hist ? from + wd : (from + wd) % 360 ? (from + wd) % 360 : 360;   /* (a rose's last bin may wrap: 355-5) */
        out += sprintf(out, "  %3d-%3d %6s", from, to, c);
        if (k % 4 == 3 || k == rp->nb - 1) out += sprintf(out, "%s", nl);
    }
    if (res_charts_many) sprintf(out, "%sThe %s has a tab of its own; closing it puts the chart away.%s", nl, hist ? "histogram" : "rose", nl);
    else sprintf(out, "%sThe %s is in the net's place until it is turned off.%s", nl, hist ? "histogram" : "rose", nl);
    results[ri].pay = rp;
    sprintf(results[ri].name, "%s: %s", hist ? "Histogram" : "Rose", hist ? (s->what == HS_DIP ? "dip" : s->what == HS_PLUNGE ? "plunge" : "rake")
            : (s->what == RS_STRIKE ? "strike" : s->what == RS_DIPDIR ? "dip direction" : "trend"));
    res_text(ri, o0);
    res_show_only(ri);
    res_made = ri;
    return 1;
}

/* ---- uncertainty, in words (UNC.H) ---- */
static void halfw(char *t, s32 lo, s32 hi, int dec) { fdec(t, (hi - lo) / 2, 16, dec); }   /* +/- half the draws' 95% width */
int stat_uncertainty(char *out, const char *nl, const unc_spec *s, int clouds)
{
    unc_result *rp = (unc_result *)malloc(sizeof *rp);   /* (big: the draws' clouds) */
    char a[16], b[16], c[16], err[120], *o0 = out;
    int ri, k;
    const kin_result *kin = 0;
    if (!rp) { strcpy(out, "No uncertainty: out of memory."); return 0; }
    for (k = nres - 1; k >= 0 && !kin; k--)              /* the slope analysed on this dataset: its percentages drawn too */
        if (results[k].kind == RK_KIN && results[k].pay && results[k].ds == (ndocs ? active : -1) && (results[k].shown || k == res_latest(RK_KIN))) kin = (const kin_result *)results[k].pay;
    if (!unc_run(s, kin, rp, err)) { sprintf(out, "No uncertainty: %s.", err); free(rp); return 0; }
    if ((ri = res_for(RK_UNC, s, "Uncertainty")) < 0) { strcpy(out, "No uncertainty: too many results (remove some)."); free(rp); return 0; }
    fdec(a, s->saz, 16, 1); fdec(b, s->sdip, 16, 1);
    out += sprintf(out, "Uncertainty from the readings' error, by Monte Carlo:%s", nl);
    out += sprintf(out, "%ld %s, each moved at random %d times%s", rp->n, akind ? "lines" : "planes", rp->draws, nl);
    out += sprintf(out, "errors (1 sigma): %s +/-%s, %s +/-%s%s", akind ? "trend" : "dip direction", a, akind ? "plunge" : "dip", b, nl);
    if (rp->caz >= 0 || rp->cdip >= 0)
        out += sprintf(out, "  -- or each row's own, from the column%s %s%s%s%s", rp->caz >= 0 && rp->cdip >= 0 ? "s" : "",
                       rp->caz >= 0 ? cols[rp->caz].name : "", rp->caz >= 0 && rp->cdip >= 0 ? " and " : "", rp->cdip >= 0 ? cols[rp->cdip].name : "", nl);
    out += sprintf(out, "%s", nl);
    fatt(a, &rp->mean0, akind == 0); fdec(b, rp->c_mean, 16, 1);
    out += sprintf(out, "  Fisher mean      %-8s  95%% of the draws within %s deg of it%s", a, b, nl);
    fatt(a, &rp->e1_0, 0); fdec(b, rp->c_e1, 16, 1);
    out += sprintf(out, "  S1 axis          %-8s  within %s deg%s", a, b, nl);
    if (rp->girdle) { fatt(a, &rp->e3_0, 0); fdec(b, rp->c_e3, 16, 1); out += sprintf(out, "  S3 (the girdle's pole) %-8s  within %s deg%s", a, b, nl); }
    fdec(a, rp->a95_0, 16, 2); halfw(b, rp->a95_lo, rp->a95_hi, 2);
    out += sprintf(out, "  alpha95          %-8s  moved +/-%s by the error%s", a, b, nl);
    fdec(a, rp->k0, 16, 2); halfw(b, rp->k_lo, rp->k_hi, 2);
    out += sprintf(out, "  K (Woodcock)     %-8s  moved +/-%s%s", a, b, nl);
    if (rp->kin) {
        fdec(a, rp->kin0[0], 16, 1); halfw(b, rp->kin_lo[0], rp->kin_hi[0], 1);
        out += sprintf(out, "  planar sliding   %s%%%-*s moved +/-%s%s", a, (int)(7 - strlen(a)), "", b, nl);
        fdec(a, rp->kin0[1], 16, 1); halfw(b, rp->kin_lo[1], rp->kin_hi[1], 1);
        out += sprintf(out, "  toppling         %s%%%-*s moved +/-%s%s", a, (int)(7 - strlen(a)), "", b, nl);
    }
    fdec(c, rp->a95_lo, 16, 2); fdec(a, rp->a95_hi, 16, 2);
    out += sprintf(out, "%sThe mean and the axes move about where they were measured. alpha95,%s", nl, nl);
    out += sprintf(out, "K and the percentages are spreads: error added to readings that carry%s", nl);
    out += sprintf(out, "it already widens them (the draws' alpha95: %s to %s), so read how%s", c, a, nl);
    out += sprintf(out, "far they move, not where the draws sit.%s", nl);
    if (clouds) sprintf(out, "%sOn the net: the draws' means%s%s", nl, rp->girdle ? " and S3 axes" : "", clouds == 2 ? ", and each reading's own cloud." : ".");
    results[ri].pay = rp; results[ri].mode = clouds;
    fval(a, s->saz); fval(b, s->sdip);
    sprintf(results[ri].name, "Uncertainty +/-%s, %s", a, b);
    res_text(ri, o0);
    if (clouds) res_show_only(ri); else results[ri].shown = 0;
    res_made = ri;
    return 1;
}

/* ---- the statistics report, whole (both editions' Analysis > Report) ---- */
void stat_report(char *out, const char *nl)
{
    char s[40], t[16];
    int k;
    const char *base = strrchr(fname, '\\');
    base = base ? base + 1 : fname;
    analyse();
    out += sprintf(out, "%s%s%ld planes, %ld lines%s", base[0] ? base : "(untitled)", nl, nplanes, nlines, nl);
    if (skipped) out += sprintf(out, "%ld rows skipped%s", skipped, nl);
    if (n < 2) { sprintf(out, "%stoo few %s for statistics%s", nl, akind ? "lines" : "planes", nl); return; }
    out += sprintf(out, "%sorientation tensor of the %s%s", nl, akind ? "lines" : "poles", nl);
    for (k = 0; k < 3; k++) { fdec(t, E.val[k], 30, 4); fatt(s, &E.vec[k], 0); out += sprintf(out, " S%d %s  axis %s%s", k + 1, t, s, nl); }
    if (Kinf) strcpy(t, "inf"); else fdec(t, K, 16, 3);
    out += sprintf(out, " K  %s  %s%s", t, E.shape == ST_GIRDLE ? "girdle" : E.shape == ST_CLUSTER ? "cluster" : "no preferred orientation", nl);
    if (E.shape == ST_GIRDLE) { fatt(s, &E.vec[2], 0); out += sprintf(out, " girdle axis (beta) %s%s", s, nl); }
    fatt(s, &mean, akind == 0); fdec(t, rbar, 30, 4);
    out += sprintf(out, " mean %s %s  R %s%s", akind ? "line" : "plane", s, t, nl);
    stat_report_more(out, nl);
}
