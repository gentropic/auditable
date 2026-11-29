/*
 * SSD.C -- the StarStereo document (see SSD.H).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doc.h"
#include "ssd.h"
#include "fault.h"
#include "kin.h"
#include "rose.h"
#include "unc.h"

char ssd_path[260] = "";

static const char *const CIRC[3] = { "auto", "off", "on" };          /* layer.circles -1 0 1 */
static const char *const CONT[4] = { "off", "kamb", "1%", "dihedra" };
static const char *const TEND[3] = { "off", "slip", "dilation" };   /* show_tend */
static const char *const KSHOW[4] = { "off", "planar", "wedge", "toppling" };   /* kin_show */
static const char *const CSHOW[3] = { "off", "rose", "histogram" };              /* show_chart */
static const char *const RWHAT[3] = { "strike", "dip direction", "trend" };
static const char *const HWHAT[3] = { "dip", "plunge", "rake" };
static const char *const FILLS[3] = { "solid", "hatched", "outline" };
static void att2(char *s, const dvec *d) { s32 tr, pl; char a[16], b[16]; st_to_line(d, &tr, &pl); fdec(a, tr, 16, 2); fdec(b, pl, 16, 2); sprintf(s, "%s/%s", a, b); }

int ssd_save(const char *path, char *msg)
{
    FILE *f = fopen(path, "w");
    int i, was = active, L;
    if (!f) { sprintf(msg, "can't write %s", path); return 0; }
    fprintf(f, "; StarStereo 93 document\n[StarStereo]\nversion=1\nprojection=%s\n", proj == ST_EQUAL_ANGLE ? "wulff" : "schmidt");
    for (i = 0; i < ngroups; i++)                         /* the layer list's groups (DOC.H): parent 0 is the top */
        fprintf(f, "\n[group %d]\nname=%s\nparent=%d\nopen=%d\n", i + 1, groups[i].name, groups[i].parent + 1, groups[i].open);
    if (fault_have) {                                    /* the stress the program holds (FAULT.H): its axes, its shape, its size */
        char a[32], b[32], c[32];
        att2(a, &fault_last.s1); att2(b, &fault_last.s2); att2(c, &fault_last.s3);
        fprintf(f, "\n[stress]\nfrom=%ld faults (Michael 1984)\ns1=%s\ns2=%s\ns3=%s\n", fault_last.n, a, b, c);
        fdec(a, fault_last.phi, 16, 4); fprintf(f, "phi=%s\n", a);
        if (fault_mags) { fdec(a, fault_s1mag, 16, 3); fdec(b, fault_s3mag, 16, 3); fdec(c, fault_pf, 16, 3); fprintf(f, "s1 magnitude=%s\ns3 magnitude=%s\npore pressure=%s\n", a, b, c); }
        fprintf(f, "tendency=%s\nmohr=%d\n", TEND[show_tend], show_mohr);
    }
    if (kin_have) {                                      /* the slope analysed (KIN.H): redone on opening, not stored */
        char a[16], b[16], c[16], d[16];
        int dsl = 0;
        for (L = 0; L < nlayers; L++) if (layers[L].ds == kin_ds) dsl = L + 1;
        fdec(a, kin_last.s.dd, 16, 2); fdec(b, kin_last.s.dip, 16, 2); fdec(c, kin_last.s.phi, 16, 2); fdec(d, kin_last.s.lat, 16, 2);
        fprintf(f, "\n[kinematic]\nface=%s/%s\nfriction=%s\nlateral=%s\nno lateral limits=%d\nshown=%s\n", a, b, c, d, kin_last.s.nolim, KSHOW[kin_show]);
        if (dsl) fprintf(f, "dataset=%d\n", dsl);
    }
    {   /* the chart (ROSE.H): the rose's and the histogram's settings, which is shown, of which dataset -- redone on opening */
        const rose_spec *r = &rose_spec_of[0], *h = &rose_spec_of[1];
        char a[16], b[16], c[16], d[16];
        int dsl = 0;
        for (L = 0; L < nlayers; L++) if (layers[L].ds == rose_ds) dsl = L + 1;
        fdec(a, r->width, 16, 2); fdec(b, r->offset, 16, 2); fdec(c, r->kernel, 16, 2); fdec(d, h->width, 16, 2);
        fprintf(f, "\n[chart]\nshown=%s\nrose=%s\nrose bins=%s\nrose from=%s\nboth ways=%d\nequal area=%d\nweighted=%d\nsmoothed=%s\nhistogram=%s\nhistogram bins=%s\n",
                CSHOW[rose_have ? show_chart : 0], RWHAT[r->what], a, b, r->bidir, r->area, r->weighted, c, HWHAT[h->what], d);
        fprintf(f, "rose fill=%s\nhistogram fill=%s\n", FILLS[r->fill], FILLS[h->fill]);
        if (dsl) fprintf(f, "dataset=%d\n", dsl);
    }
    if (unc_have) {                                      /* the readings' error (UNC.H): redone on opening, the same seed */
        char a[16], b[16];
        int dsl = 0;
        for (L = 0; L < nlayers; L++) if (layers[L].ds == unc_ds) dsl = L + 1;
        fdec(a, unc_last.s.saz, 16, 2); fdec(b, unc_last.s.sdip, 16, 2);
        fprintf(f, "\n[uncertainty]\nazimuth error=%s\ndip error=%s\ndraws=%d\nclouds=%d\n", a, b, unc_last.s.draws, show_unc);
        if (dsl) fprintf(f, "dataset=%d\n", dsl);
    }
    for (L = 0; L < nlayers; L++) {
        const layer *y = &layers[L];
        doc_select(y->ds);                               /* (its rows become the active ones, to be written) */
        fprintf(f, "\n[dataset %d]\nname=%s\nsource=%s\nconvention=%s\nstatistics=%s\n", L + 1, ds_name[y->ds], fname,
                data_conv ? "strike" : "dipdir", akind ? "lines" : "planes");
        if (data_hist[0]) fprintf(f, "history=%s\n", data_hist);
        if (data_wcol >= 0 && data_wcol < ncols) fprintf(f, "weights=%s\n", cols[data_wcol].name);
        if (y->group >= 0) fprintf(f, "group=%d\n", y->group + 1);
        fprintf(f, "shown=%d\npoints=%d\ncircles=%s\ncontours=%s\neigenvectors=%d\nslip arrows=%d\npt axes=%d\ncolour=%d\ncircle colour=%s\n",
                y->visible, y->points, CIRC[y->circles + 1], CONT[y->contour], y->stats, y->faults & 1, (y->faults & 2) != 0,
                y->pcol >= C_L1 && y->pcol <= C_L8 ? y->pcol - C_L1 + 1 : 1, y->gcol == y->pcol ? "own" : "green");
        fprintf(f, "\n[data %d]\n", L + 1);
        data_write(f);
    }
    if (was >= 0) doc_select(was);
    i = ferror(f);
    fclose(f);
    if (i) { sprintf(msg, "couldn't write %s", path); return 0; }
    for (i = 0; i < ndocs; i++) { doc_select(i); changed = 0; }   /* (the document holds them now) */
    if (was >= 0) doc_select(was);
    strncpy(ssd_path, path, sizeof ssd_path - 1); ssd_path[sizeof ssd_path - 1] = 0;
    sprintf(msg, "saved %s: %d dataset%s", path, nlayers, nlayers == 1 ? "" : "s");
    return 1;
}

/* "key=value": the value, if the line's key is this one (any case) */
static const char *val(const char *line, const char *key)
{
    size_t k = strlen(key);
    char head[40];
    if (k >= sizeof head || strncmp(line, key, 0) != 0) return 0;
    memcpy(head, line, k); head[k] = 0;
    return lower_eq(head, key) && line[k] == '=' ? line + k + 1 : 0;
}
static int which(const char *v, const char *const *names, int n)
{
    int k;
    for (k = 0; k < n; k++) if (lower_eq(v, names[k])) return k;
    return -1;
}

int ssd_load(const char *path, char *msg)
{
    FILE *f = fopen(path, "r");
    char line[1024], name[32] = "", source[260] = "", t[120], hist[HIST] = "", wname[CNAME] = "";
    const char *v;
    int in_set = 0, conv = 0, of = -1, k, n = 0, sect = 0, g = -1, axes = 0;   /* sect: 0 [StarStereo], 1 a dataset, 2 a group,
                                                                                    3 not known, 4 the stress */
    layer props;
    kin_spec ks;                                         /* sect 5: the slope analysed (KIN.H) */
    int kface = 0, kshow = KM_OFF, kdsl = 0;
    rose_spec rs = rose_spec_of[0], hs = rose_spec_of[1];    /* sect 6: the chart (ROSE.H) */
    unc_spec us;                                         /* sect 7: the readings' error (UNC.H) */
    int uhave = 0, uclouds = 0, udsl = 0;
    int cshow = CH_OFF, cdsl = 0;
    ks.dd = 0; ks.dip = 0; ks.phi = 30L << 16; ks.lat = 20L << 16; ks.nolim = 0;
    us.saz = 2L << 16; us.sdip = 3L << 16; us.draws = 300;
    if (!f) { sprintf(msg, "can't open %s", path); return 0; }
    if (!fgets(line, sizeof line, f) || !strstr(line, "StarStereo")) { fclose(f); sprintf(msg, "%s isn't a StarStereo document", path); return 0; }
    doc_clear();
    fault_have = fault_mags = 0; show_tend = 0; show_mohr = 0;   /* (no other document's stress lingers) */
    memset(&fault_last, 0, sizeof fault_last);
    memset(&props, 0, sizeof props);
    line[0] = 0;
    for (;;) {
        if (!line[0] && !fgets(line, sizeof line, f)) break;
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "[dataset", 8)) {             /* a dataset's layer: what it shows */
            in_set = 1; sect = 1; conv = 0; of = -1; name[0] = source[0] = hist[0] = wname[0] = 0;
            memset(&props, 0, sizeof props);
            props.visible = 1; props.points = 1; props.circles = -1; props.pcol = C_L1; props.gcol = C_GC; props.faults = 1; props.group = -1;
        } else if (!strncmp(line, "[group ", 7)) {        /* a group of the layer list: [group N], N from 1 */
            k = atoi(line + 7) - 1;
            in_set = 0; sect = 2; g = -1;
            if (k >= 0 && k < MAXGRP) {
                while (ngroups <= k) { memset(&groups[ngroups], 0, sizeof groups[ngroups]); groups[ngroups].parent = -1; groups[ngroups].open = 1; ngroups++; }
                g = k;
            }
        } else if (!strncmp(line, "[stress]", 8)) {
            in_set = 0; sect = 4;
        } else if (!strncmp(line, "[kinematic]", 11)) {
            in_set = 0; sect = 5;
        } else if (!strncmp(line, "[chart]", 7)) {
            in_set = 0; sect = 6;
        } else if (!strncmp(line, "[uncertainty]", 13)) {
            in_set = 0; sect = 7; uhave = 1;
        } else if (line[0] == '[' && strncmp(line, "[data ", 6)) {   /* [StarStereo] -- or a section this program doesn't know
                                                                         (another's, wuffle's): its keys skipped, all of them */
            in_set = 0; sect = !strncmp(line, "[StarStereo]", 12) ? 0 : 3;
        } else if (!strncmp(line, "[data ", 6) && in_set) {   /* its rows, to the next section */
            if (!doc_new(name[0] ? name : "data")) { sprintf(msg, "%s: more than 16 datasets", path); break; }
            data_read(f, -1, 0, line, t);
            strncpy(fname, source, sizeof fname - 1); fname[sizeof fname - 1] = 0;
            data_conv = conv;
            strcpy(data_hist, hist);
            if (wname[0]) { for (k = 0; k < ncols; k++) if (lower_eq(cols[k].name, wname)) { data_wcol = k; data_refresh(); break; } }
            if (of >= 0 && ((of == 0 && nplanes) || (of == 1 && nlines))) { akind = of; data_refresh(); }
            props.ds = active;
            layers[nlayers - 1] = props;
            changed = 0;
            in_set = 0; sect = 3; n++;                   /* (keys after the rows, before a heading: nobody's) */
            continue;                                    /* (line now holds the next section, or nothing) */
        } else if (in_set) {
            if ((v = val(line, "name"))) { strncpy(name, v, sizeof name - 1); name[sizeof name - 1] = 0; }
            else if ((v = val(line, "history"))) { strncpy(hist, v, HIST - 1); hist[HIST - 1] = 0; }
            else if ((v = val(line, "weights"))) { strncpy(wname, v, CNAME - 1); wname[CNAME - 1] = 0; }
            else if ((v = val(line, "source"))) { strncpy(source, v, sizeof source - 1); source[sizeof source - 1] = 0; }
            else if ((v = val(line, "convention"))) conv = lower_eq(v, "strike");
            else if ((v = val(line, "statistics"))) of = lower_eq(v, "lines");
            else if ((v = val(line, "shown"))) props.visible = atoi(v) != 0;
            else if ((v = val(line, "points"))) props.points = atoi(v) != 0;
            else if ((v = val(line, "circles"))) { if ((k = which(v, CIRC, 3)) >= 0) props.circles = k - 1; }
            else if ((v = val(line, "contours"))) { if ((k = which(v, CONT, 4)) >= 0) props.contour = k; }
            else if ((v = val(line, "eigenvectors"))) props.stats = atoi(v) != 0;
            else if ((v = val(line, "slip arrows"))) props.faults = (props.faults & ~1) | (atoi(v) != 0);
            else if ((v = val(line, "pt axes"))) props.faults = (props.faults & ~2) | (atoi(v) != 0 ? 2 : 0);
            else if ((v = val(line, "colour"))) { k = atoi(v); if (k >= 1 && k <= 8) props.pcol = C_L1 + k - 1; }
            else if ((v = val(line, "circle colour"))) props.gcol = lower_eq(v, "own") ? -1 : C_GC;
            else if ((v = val(line, "group"))) props.group = atoi(v) - 1;   /* (checked by doc_tidy, at the end) */
            if (props.gcol == -1) props.gcol = props.pcol;
        } else if (sect == 2 && g >= 0) {
            if ((v = val(line, "name"))) { strncpy(groups[g].name, v, sizeof groups[g].name - 1); groups[g].name[sizeof groups[g].name - 1] = 0; }
            else if ((v = val(line, "parent"))) groups[g].parent = atoi(v) - 1;
            else if ((v = val(line, "open"))) groups[g].open = atoi(v) != 0;
        } else if (sect == 4) {                           /* s1 s2 s3 as trend/plunge, phi, the magnitudes, what's contoured */
            dvec *ax = 0;
            s32 tr, pl;
            char *sl;
            if ((v = val(line, "s1"))) ax = &fault_last.s1; else if ((v = val(line, "s2"))) ax = &fault_last.s2; else if ((v = val(line, "s3"))) ax = &fault_last.s3;
            if (ax && (sl = strchr(v, '/')) != 0) {
                char a[24];
                size_t m = (size_t)(sl - v) < sizeof a ? (size_t)(sl - v) : sizeof a - 1;
                memcpy(a, v, m); a[m] = 0;
                if (st_parse_deg(a, &tr) && st_parse_deg(sl + 1, &pl)) { st_line(tr, pl, ax); axes |= ax == &fault_last.s1 ? 1 : ax == &fault_last.s2 ? 2 : 4; }
            } else if ((v = val(line, "phi"))) { if (st_parse_deg(v, &tr)) fault_last.phi = tr; }
            else if ((v = val(line, "from"))) fault_last.n = atol(v);
            else if ((v = val(line, "s1 magnitude"))) { if (st_parse_deg(v, &tr)) { fault_s1mag = tr; fault_mags |= 1; } }
            else if ((v = val(line, "s3 magnitude"))) { if (st_parse_deg(v, &tr)) { fault_s3mag = tr; fault_mags |= 2; } }
            else if ((v = val(line, "pore pressure"))) { if (st_parse_deg(v, &tr)) fault_pf = tr; }
            else if ((v = val(line, "tendency"))) { if ((k = which(v, TEND, 3)) >= 0) show_tend = k; }
            else if ((v = val(line, "mohr"))) show_mohr = atoi(v) != 0;
        } else if (sect == 5) {                           /* the slope: redone once the datasets are in */
            s32 x;
            char *sl;
            if ((v = val(line, "face")) && (sl = strchr(v, '/')) != 0) {
                *sl = 0;
                if (st_parse_deg(v, &x)) ks.dd = x;
                if (st_parse_deg(sl + 1, &x)) { ks.dip = x; kface = 1; }
            } else if ((v = val(line, "friction"))) { if (st_parse_deg(v, &x)) ks.phi = x; }
            else if ((v = val(line, "lateral"))) { if (st_parse_deg(v, &x)) ks.lat = x; }
            else if ((v = val(line, "no lateral limits"))) ks.nolim = atoi(v) != 0;
            else if ((v = val(line, "shown"))) { if ((k = which(v, KSHOW, 4)) >= 0) kshow = k; }
            else if ((v = val(line, "dataset"))) kdsl = atoi(v);
        } else if (sect == 7) {
            s32 x;
            if ((v = val(line, "azimuth error"))) { if (st_parse_deg(v, &x)) us.saz = x; }
            else if ((v = val(line, "dip error"))) { if (st_parse_deg(v, &x)) us.sdip = x; }
            else if ((v = val(line, "draws"))) us.draws = atoi(v);
            else if ((v = val(line, "clouds"))) uclouds = atoi(v);
            else if ((v = val(line, "dataset"))) udsl = atoi(v);
        } else if (sect == 6) {                           /* the chart: redone once the datasets are in */
            s32 x;
            if ((v = val(line, "shown"))) { if ((k = which(v, CSHOW, 3)) >= 0) cshow = k; }
            else if ((v = val(line, "rose bins"))) { if (st_parse_deg(v, &x)) rs.width = x; }
            else if ((v = val(line, "rose from"))) { if (st_parse_deg(v, &x)) rs.offset = x; }
            else if ((v = val(line, "rose"))) { if ((k = which(v, RWHAT, 3)) >= 0) rs.what = k; }
            else if ((v = val(line, "both ways"))) rs.bidir = atoi(v) != 0;
            else if ((v = val(line, "equal area"))) rs.area = atoi(v) != 0;
            else if ((v = val(line, "weighted"))) rs.weighted = atoi(v) != 0;
            else if ((v = val(line, "smoothed"))) { if (st_parse_deg(v, &x)) rs.kernel = x; }
            else if ((v = val(line, "histogram bins"))) { if (st_parse_deg(v, &x)) hs.width = x; }
            else if ((v = val(line, "histogram"))) { if ((k = which(v, HWHAT, 3)) >= 0) hs.what = k; }
            else if ((v = val(line, "rose fill"))) { if ((k = which(v, FILLS, 3)) >= 0) rs.fill = k; }
            else if ((v = val(line, "histogram fill"))) { if ((k = which(v, FILLS, 3)) >= 0) hs.fill = k; }
            else if ((v = val(line, "dataset"))) cdsl = atoi(v);
        } else if (sect == 0 && (v = val(line, "projection"))) { proj = lower_eq(v, "wulff") ? ST_EQUAL_ANGLE : ST_EQUAL_AREA; cdirty = 1; }
        line[0] = 0;
    }
    fclose(f);
    fault_have = axes == 7;                              /* (all three axes, or no stress) */
    fault_mags = fault_mags == 3 && fault_s1mag > fault_s3mag;
    if (!fault_have) show_tend = show_mohr = 0;
    doc_tidy();                                          /* (groups: bad parents and loops to the top, empty ones gone; the
                                                            layers in the tree's order) */
    rose_spec_of[0] = rs; rose_spec_of[1] = hs; rose_have = 0; show_chart = CH_OFF;
    if (cshow && n) {                                    /* the chart, redone on its dataset */
        rose_result rr;
        char rerr[120];
        int keep = active;
        if (cdsl >= 1 && cdsl <= nlayers) doc_select(layers[cdsl - 1].ds);
        if (rose_compute(cshow == CH_HIST ? &hs : &rs, cshow == CH_HIST, &rr, rerr)) { show_chart = cshow; rose_ds = active; }
        doc_select(keep);
    }
    kin_have = 0; kin_show = KM_OFF;
    if (kface && n) {                                    /* the slope analysis, redone on its dataset (it rewrites the column
                                                            "kinematic" to what it held: nothing changes, nothing to save) */
        kin_result kr;
        char kerr[120];
        int keep = active, ch;
        if (kdsl >= 1 && kdsl <= nlayers) doc_select(layers[kdsl - 1].ds);
        ch = changed;
        if (kin_analyse(&ks, &kr, kerr)) { kin_ds = active; kin_show = kshow; }
        changed = ch;
        doc_select(keep);
    }
    unc_have = 0; show_unc = 0;
    if (uhave && n) {                                    /* the readings' error, redone on its dataset (after the kinematic
                                                            analysis: its percentages are drawn again too) */
        static unc_result ur;
        char uerr[120];
        int keep = active;
        if (udsl >= 1 && udsl <= nlayers) doc_select(layers[udsl - 1].ds);
        if (unc_run(&us, &ur, uerr)) { unc_ds = active; show_unc = uclouds; }
        doc_select(keep);
    }
    if (!n) { sprintf(msg, "%s holds no data", path); return 0; }
    strncpy(ssd_path, path, sizeof ssd_path - 1); ssd_path[sizeof ssd_path - 1] = 0;
    sprintf(msg, "%s: %d dataset%s", path, n, n == 1 ? "" : "s");
    return 1;
}
