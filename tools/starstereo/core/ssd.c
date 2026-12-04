/*
 * SSD.C -- the StarStereo document (see SSD.H).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fileio.h"
#include "doc.h"
#include "ssd.h"
#include "fault.h"
#include "kin.h"
#include "rose.h"
#include "unc.h"
#include "result.h"
#include "statdata.h"
#include "lattice.h"

char ssd_path[260] = "";
const char *(*ssd_layout_out)(void) = 0;
void (*ssd_layout_in)(const char *text) = 0;

static const char *const CIRC[3] = { "auto", "off", "on" };          /* layer.circles -1 0 1 */
static const char *const CONT[7] = { "off", "kamb", "1%", "dihedra", "modified kamb", "kernel", "kalsbeek" };
static const char *const TEND[3] = { "off", "slip", "dilation" };   /* show_tend */
static const char *const KSHOW[4] = { "off", "planar", "wedge", "toppling" };   /* kin_show */
static const char *const RWHAT[3] = { "strike", "dip direction", "trend" };
static const char *const HWHAT[3] = { "dip", "plunge", "rake" };
static const char *const FILLS[3] = { "solid", "hatched", "outline" };
static const char *const RKIND[5] = { "text", "kinematic", "rose", "histogram", "uncertainty" };   /* RK_ */
/* a multi-line value: a key= line each (CR LF or LF in the text: one line each) */
static void put_lines(FILE *f, const char *key, const char *t)
{
    while (*t) {
        size_t k = strcspn(t, "\r\n");
        fprintf(f, "%s=%.*s\n", key, (int)k, t);
        t += k;
        if (*t == '\r') t++;
        if (*t == '\n') t++;
    }
}
static void att2(char *s, const dvec *d) { s32 tr, pl; char a[16], b[16]; st_to_line(d, &tr, &pl); fdec(a, tr, 16, 2); fdec(b, pl, 16, 2); sprintf(s, "%s/%s", a, b); }

int ssd_save(const char *path, char *msg)
{
    FILE *f = file_open(path, "w");
    int i, was = active, L;
    if (!f) { sprintf(msg, "can't write %s", path); return 0; }
    fprintf(f, "; StarStereo 93 document\n[StarStereo]\nversion=1\nprojection=%s\n", proj == ST_EQUAL_ANGLE ? "wulff" : "schmidt");
    if (cnt_custom) {                                    /* (the contour levels typed; written only when they were) */
        char a[16], b[16], c[16], d[16];
        fval(a, cnt_lv[0]); fval(b, cnt_lv[1]); fval(c, cnt_lv[2]); fval(d, cnt_lv[3]);
        fprintf(f, "contour levels=%s %s %s %s\n", a, b, c, d);
    }
    if (cnt_fill) fprintf(f, "filled contours=1\n");
    if (cnt_lattice) fprintf(f, "contour grid=lattice %d\n", cnt_lattice); else fprintf(f, "contour grid=square\n");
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
    {   /* the results (RESULT.H): the drawn ones by their settings -- computed again on opening -- the accounts as they
           were given, each with the fingerprint it was computed on (so a document opened on changed data says so) */
        int i, dsl;
        for (i = 0; i < nres; i++) {
            const result *r = &results[i];
            char a[16], b[16], c[16], d[16];
            dsl = 0;
            for (L = 0; L < nlayers; L++) if (layers[L].ds == r->ds) dsl = L + 1;
            fprintf(f, "\n[result %d]\nkind=%s\ntitle=%s\nname=%s\nshown=%d\nfingerprint=%08lX\nrows=%ld\n", i + 1, RKIND[r->kind], r->title, r->name, r->shown, r->fp, r->rows);
            if (r->omit) fprintf(f, "report=0\n");
            if (dsl) fprintf(f, "dataset=%d\n", dsl);
            if (r->kind == RK_KIN) {
                fdec(a, r->spec.kin.dd, 16, 2); fdec(b, r->spec.kin.dip, 16, 2); fdec(c, r->spec.kin.phi, 16, 2); fdec(d, r->spec.kin.lat, 16, 2);
                fprintf(f, "face=%s/%s\nfriction=%s\nlateral=%s\nno lateral limits=%d\nmode=%s\n", a, b, c, d, r->spec.kin.nolim, KSHOW[r->mode]);
                fdec(d, r->spec.kin.tlat > 0 ? r->spec.kin.tlat : 30L << 16, 16, 2);
                fprintf(f, "toppling lateral=%s\n", d);       /* (flexural toppling's own limits; 30 if a document hasn't them) */
            } else if (r->kind == RK_ROSE || r->kind == RK_HIST) {
                const rose_spec *q = &r->spec.rose;
                fdec(a, q->width, 16, 2); fdec(b, q->offset, 16, 2); fdec(c, q->kernel, 16, 2);
                fprintf(f, "of=%s\nbins=%s\nfrom=%s\nboth ways=%d\nequal area=%d\nweighted=%d\nsmoothed=%s\nfill=%s\n", r->kind == RK_ROSE ? RWHAT[q->what] : HWHAT[q->what],
                        a, b, q->bidir, q->area, q->weighted, c, FILLS[q->fill]);
            } else if (r->kind == RK_UNC) {
                fdec(a, r->spec.unc.saz, 16, 2); fdec(b, r->spec.unc.sdip, 16, 2);
                fprintf(f, "azimuth error=%s\ndip error=%s\ndraws=%d\nclouds=%d\n", a, b, r->spec.unc.draws, r->mode);
            }
            if (r->notes) put_lines(f, "notes", r->notes);
            if (r->script[0]) fprintf(f, "script=%s\n", r->script);
            if (r->kind == RK_TEXT && r->text) put_lines(f, "text", r->text);
        }
    }
    if (ssd_layout_out) {                                /* the workspace (a line or several: the reader's lines are 1 KB) */
        const char *t = ssd_layout_out();
        if (t && *t) {
            size_t k = strlen(t), at;
            fprintf(f, "\n[workspace]\n");
            for (at = 0; at < k; at += 200) fprintf(f, "layout=%.*s\n", (int)(k - at < 200 ? k - at : 200), t + at);
        }
    }
    for (L = 0; L < nlayers; L++) {
        const layer *y = &layers[L];
        doc_select(y->ds);                               /* (its rows become the active ones, to be written) */
        fprintf(f, "\n[dataset %d]\nname=%s\nsource=%s\nconvention=%s\nstatistics=%s\n", L + 1, ds_name[y->ds], fname,
                data_conv ? "strike" : "dipdir", akind ? "lines" : "planes");
        if (data_hist[0]) fprintf(f, "history=%s\n", data_hist);
        if (data_wcol >= 0 && data_wcol < ncols) fprintf(f, "weights=%s\n", cols[data_wcol].name);
        if (y->group >= 0) fprintf(f, "group=%d\n", y->group + 1);
        if (!y->intext) fprintf(f, "net text=0\n");     /* (left out of the net's text; written only when it is) */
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

typedef struct { result r; int dsl, made; } saved;     /* a result as read, before it is done again */
static void add_line(char **t, const char *v)            /* a multi-line value, a line at a time */
{
    size_t k = *t ? strlen(*t) : 0;
    char *n = (char *)realloc(*t, k + strlen(v) + 3);
    if (!n) return;
    if (k) { n[k++] = '\r'; n[k++] = '\n'; }
    strcpy(n + k, v);
    *t = n;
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
    FILE *f = file_open(path, "r");
    char line[1024], name[32] = "", source[260] = "", t[120], hist[HIST] = "", wname[CNAME] = "";
    const char *v;
    int in_set = 0, conv = 0, of = -1, k, n = 0, sect = 0, g = -1, axes = 0;   /* sect: 0 [StarStereo], 1 a dataset, 2 a group,
                                                                                    3 not known, 4 the stress, 8 a result */
    layer props;
    static saved sav[MAXRES];                            /* sect 8: the results (RESULT.H), kept aside till the datasets are in */
    static char lay[6000];                               /* sect 9: the workspace's layout, given back at the end */
    int nsav = 0;
    lay[0] = 0;
    if (!f) { sprintf(msg, "can't open %s", path); return 0; }
    if (!fgets(line, sizeof line, f) || !strstr(line, "StarStereo")) { fclose(f); sprintf(msg, "%s isn't a StarStereo document", path); return 0; }
    doc_clear();
    fault_have = fault_mags = 0; show_tend = 0; show_mohr = 0;
    cnt_lattice = 0;                                     /* (a document without its counting said: written before the lattice) */   /* (no other document's stress lingers) */
    memset(&fault_last, 0, sizeof fault_last);
    memset(&props, 0, sizeof props);
    line[0] = 0;
    for (;;) {
        if (!line[0] && !fgets(line, sizeof line, f)) break;
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "[dataset", 8)) {             /* a dataset's layer: what it shows */
            in_set = 1; sect = 1; conv = 0; of = -1; name[0] = source[0] = hist[0] = wname[0] = 0;
            memset(&props, 0, sizeof props);
            props.visible = 1; props.points = 1; props.circles = -1; props.pcol = C_L1; props.gcol = C_GC; props.faults = 1; props.group = -1; props.intext = 1;
        } else if (!strncmp(line, "[group ", 7)) {        /* a group of the layer list: [group N], N from 1 */
            k = atoi(line + 7) - 1;
            in_set = 0; sect = 2; g = -1;
            if (k >= 0 && k < MAXGRP) {
                while (ngroups <= k) { memset(&groups[ngroups], 0, sizeof groups[ngroups]); groups[ngroups].parent = -1; groups[ngroups].open = 1; ngroups++; }
                g = k;
            }
        } else if (!strncmp(line, "[stress]", 8)) {
            in_set = 0; sect = 4;
        } else if (!strncmp(line, "[workspace]", 11)) {
            in_set = 0; sect = 9;
        } else if (!strncmp(line, "[result ", 8)) {         /* a result: kept aside, redone below */
            in_set = 0; sect = 8;
            if (nsav < MAXRES) { memset(&sav[nsav], 0, sizeof sav[nsav]); sav[nsav].r.ds = -1; sav[nsav].r.spec.kin.phi = 30L << 16; sav[nsav].r.spec.kin.lat = 20L << 16; sav[nsav].r.spec.kin.tlat = 30L << 16;
                                 sav[nsav].r.spec.rose.width = 10L << 16; sav[nsav].r.spec.unc.draws = 300; nsav++; }
        } else if (line[0] == '[' && strncmp(line, "[data ", 6)) {   /* [StarStereo] -- or a section this program doesn't know
                                                                         (another's, wuffle's): its keys skipped, all of them */
            in_set = 0; sect = !strncmp(line, "[StarStereo]", 12) ? 0 : 3;
        } else if (!strncmp(line, "[data ", 6) && in_set) {   /* its rows, to the next section */
            if (!doc_new(name[0] ? name : "data")) { sprintf(msg, "%s: more than " MAXDS_SAY " datasets", path); break; }
            data_read(f, -1, 0, line, t);
            text_copy(fname, source, sizeof fname);
            data_conv = conv;
            strcpy(data_hist, hist);
            if (wname[0]) { for (k = 0; k < ncols; k++) if (lower_eq(cols[k].name, wname)) { data_wcol = k; data_refresh(); break; } }
            if (of >= 0 && ((of == 0 && nplanes) || (of == 1 && nlines))) { akind = of; data_refresh(); }
            props.ds = active; props.uid = layers[nlayers - 1].uid;   /* (the look read; the uid the layer was made with) */
            layers[nlayers - 1] = props;
            changed = 0;
            in_set = 0; sect = 3; n++;                   /* (keys after the rows, before a heading: nobody's) */
            continue;                                    /* (line now holds the next section, or nothing) */
        } else if (in_set) {
            if ((v = val(line, "name"))) { text_copy(name, v, sizeof name); }
            else if ((v = val(line, "history"))) { strncpy(hist, v, HIST - 1); hist[HIST - 1] = 0; }
            else if ((v = val(line, "weights"))) { text_copy(wname, v, CNAME); }
            else if ((v = val(line, "source"))) { strncpy(source, v, sizeof source - 1); source[sizeof source - 1] = 0; }
            else if ((v = val(line, "convention"))) conv = lower_eq(v, "strike");
            else if ((v = val(line, "statistics"))) of = lower_eq(v, "lines");
            else if ((v = val(line, "shown"))) props.visible = atoi(v) != 0;
            else if ((v = val(line, "points"))) props.points = atoi(v) != 0;
            else if ((v = val(line, "circles"))) { if ((k = which(v, CIRC, 3)) >= 0) props.circles = k - 1; }
            else if ((v = val(line, "contours"))) { if ((k = which(v, CONT, 7)) >= 0) props.contour = k; }
            else if ((v = val(line, "eigenvectors"))) props.stats = atoi(v) != 0;
            else if ((v = val(line, "slip arrows"))) props.faults = (props.faults & ~1) | (atoi(v) != 0);
            else if ((v = val(line, "pt axes"))) props.faults = (props.faults & ~2) | (atoi(v) != 0 ? 2 : 0);
            else if ((v = val(line, "colour"))) { k = atoi(v); if (k >= 1 && k <= 8) props.pcol = C_L1 + k - 1; }
            else if ((v = val(line, "circle colour"))) props.gcol = lower_eq(v, "own") ? -1 : C_GC;
            else if ((v = val(line, "group"))) props.group = atoi(v) - 1;
            else if ((v = val(line, "net text"))) props.intext = atoi(v) != 0;   /* (checked by doc_tidy, at the end) */
            if (props.gcol == -1) props.gcol = props.pcol;
        } else if (sect == 2 && g >= 0) {
            if ((v = val(line, "name"))) { text_copy(groups[g].name, v, sizeof groups[g].name); }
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
        } else if (sect == 9) {                           /* the layout, its pieces joined */
            if ((v = val(line, "layout")) && strlen(lay) + strlen(v) < sizeof lay) strcat(lay, v);
        } else if (sect == 8 && nsav) {                    /* a result's keys */
            saved *q = &sav[nsav - 1];
            s32 x;
            char *sl;
            if ((v = val(line, "kind"))) { if ((k = which(v, RKIND, 5)) >= 0) q->r.kind = k; }
            else if ((v = val(line, "title"))) { strncpy(q->r.title, v, sizeof q->r.title - 1); }
            else if ((v = val(line, "name"))) { strncpy(q->r.name, v, sizeof q->r.name - 1); }
            else if ((v = val(line, "shown"))) q->r.shown = atoi(v) != 0;
            else if ((v = val(line, "report"))) q->r.omit = atoi(v) == 0;
            else if ((v = val(line, "fingerprint"))) q->r.fp = strtoul(v, 0, 16);
            else if ((v = val(line, "rows"))) q->r.rows = atol(v);
            else if ((v = val(line, "dataset"))) q->dsl = atoi(v);
            else if ((v = val(line, "face")) && (sl = strchr(v, '/')) != 0) { *sl = 0; if (st_parse_deg(v, &x)) q->r.spec.kin.dd = x; if (st_parse_deg(sl + 1, &x)) q->r.spec.kin.dip = x; }
            else if ((v = val(line, "friction"))) { if (st_parse_deg(v, &x)) q->r.spec.kin.phi = x; }
            else if ((v = val(line, "lateral"))) { if (st_parse_deg(v, &x)) q->r.spec.kin.lat = x; }
            else if ((v = val(line, "toppling lateral"))) { if (st_parse_deg(v, &x)) q->r.spec.kin.tlat = x; }
            else if ((v = val(line, "no lateral limits"))) q->r.spec.kin.nolim = atoi(v) != 0;
            else if ((v = val(line, "mode"))) { if ((k = which(v, KSHOW, 4)) >= 0) q->r.mode = k; }
            else if ((v = val(line, "of"))) { if ((k = which(v, RWHAT, 3)) >= 0 || (k = which(v, HWHAT, 3)) >= 0) q->r.spec.rose.what = k; }
            else if ((v = val(line, "bins"))) { if (st_parse_deg(v, &x)) q->r.spec.rose.width = x; }
            else if ((v = val(line, "from"))) { if (st_parse_deg(v, &x)) q->r.spec.rose.offset = x; }
            else if ((v = val(line, "both ways"))) q->r.spec.rose.bidir = atoi(v) != 0;
            else if ((v = val(line, "equal area"))) q->r.spec.rose.area = atoi(v) != 0;
            else if ((v = val(line, "weighted"))) q->r.spec.rose.weighted = atoi(v) != 0;
            else if ((v = val(line, "smoothed"))) { if (st_parse_deg(v, &x)) q->r.spec.rose.kernel = x; }
            else if ((v = val(line, "fill"))) { if ((k = which(v, FILLS, 3)) >= 0) q->r.spec.rose.fill = k; }
            else if ((v = val(line, "azimuth error"))) { if (st_parse_deg(v, &x)) q->r.spec.unc.saz = x; }
            else if ((v = val(line, "dip error"))) { if (st_parse_deg(v, &x)) q->r.spec.unc.sdip = x; }
            else if ((v = val(line, "draws"))) q->r.spec.unc.draws = atoi(v);
            else if ((v = val(line, "clouds"))) q->r.mode = atoi(v);
            else if ((v = val(line, "notes"))) add_line(&q->r.notes, v);
            else if ((v = val(line, "script"))) { strncpy(q->r.script, v, sizeof q->r.script - 1); q->r.script[sizeof q->r.script - 1] = 0; }
            else if ((v = val(line, "text"))) add_line(&q->r.text, v);
        } else if (sect == 0 && (v = val(line, "projection"))) { proj = lower_eq(v, "wulff") ? ST_EQUAL_ANGLE : ST_EQUAL_AREA; cdirty = 1; }
        else if (sect == 0 && (v = val(line, "filled contours"))) cnt_fill = atoi(v) != 0;
        else if (sect == 0 && (v = val(line, "contour grid"))) {   /* (absent: an older document's, the square grid) */
            int k2 = lower_eq(v, "square") ? 0 : !strncmp(v, "lattice", 7) ? (v[7] ? atoi(v + 7) : LAT_DEFAULT) : -1;
            if (k2 == 0 || (k2 >= LAT_MIN && k2 <= LAT_MAX)) cnt_lattice = k2;
        }
        else if (sect == 0 && (v = val(line, "contour levels"))) {
            s32 lv[4];
            int k2, used, at = 0;
            for (k2 = 0; k2 < 4; k2++) { while (v[at] == ' ') at++; if (!(used = st_parse_deg(v + at, &lv[k2]))) break; at += used; }
            if (k2 == 4) { for (k2 = 0; k2 < 4; k2++) cnt_lv[k2] = lv[k2]; cnt_custom = 1; }
        }
        line[0] = 0;
    }
    fclose(f);
    fault_have = axes == 7;                              /* (all three axes, or no stress) */
    fault_mags = fault_mags == 3 && fault_s1mag > fault_s3mag;
    if (!fault_have) show_tend = show_mohr = 0;
    doc_tidy();                                          /* (groups: bad parents and loops to the top, empty ones gone; the
                                                            layers in the tree's order) */
    {   /* the results, in their order: the drawn ones computed again on their dataset (a slope before the uncertainty
           that reads it), the accounts as they were -- each with its notes, and shown as it was */
        static char buf[2400];
        int i, keep = active, ch = changed, made;
        for (i = 0; i < nsav; i++) {
            saved *q = &sav[i];
            if (q->dsl >= 1 && q->dsl <= nlayers) doc_select(layers[q->dsl - 1].ds);
            made = -1;
            if (q->r.kind == RK_KIN && stat_kinematic(buf, "\r\n", &q->r.spec.kin, q->r.mode ? q->r.mode : KM_PLANAR)) made = res_made;
            else if ((q->r.kind == RK_ROSE || q->r.kind == RK_HIST) && stat_rose(buf, "\r\n", &q->r.spec.rose, q->r.kind == RK_HIST)) made = res_made;
            else if (q->r.kind == RK_UNC && stat_uncertainty(buf, "\r\n", &q->r.spec.unc, q->r.mode ? q->r.mode : 1)) made = res_made;
            else if (q->r.kind == RK_TEXT && q->r.text && (made = res_new(RK_TEXT, q->r.title)) >= 0) {
                res_text(made, q->r.text);
                results[made].fp = q->r.fp; results[made].rows = q->r.rows;   /* (as it was computed: stale if the data differ) */
            }
            if (made >= 0) {
                if (q->r.name[0]) strcpy(results[made].name, q->r.name);
                res_notes(made, q->r.notes);
                strcpy(results[made].script, q->r.script);
                results[made].mode = q->r.mode;
                results[made].omit = q->r.omit;
                q->made = made;
            } else q->made = -1;
            free(q->r.notes); free(q->r.text);
        }
        for (i = 0; i < nsav; i++) if (sav[i].made >= 0) results[sav[i].made].shown = sav[i].r.shown;   /* (after all: the redo showed each) */
        if (nlayers && keep >= 0) doc_select(keep);
        changed = ch;
    }
    if (lay[0] && ssd_layout_in && n) ssd_layout_in(lay);   /* (after the results: the accounts' tabs name them) */
    if (!n) { sprintf(msg, "%s holds no data", path); return 0; }
    strncpy(ssd_path, path, sizeof ssd_path - 1); ssd_path[sizeof ssd_path - 1] = 0;
    sprintf(msg, "%s: %d dataset%s", path, n, n == 1 ? "" : "s");
    return 1;
}
