/*
 * SSD.C -- the StarStereo document (see SSD.H).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doc.h"
#include "ssd.h"

char ssd_path[260] = "";

static const char *const CIRC[3] = { "auto", "off", "on" };          /* layer.circles -1 0 1 */
static const char *const CONT[4] = { "off", "kamb", "1%", "dihedra" };

int ssd_save(const char *path, char *msg)
{
    FILE *f = fopen(path, "w");
    int i, was = active, L;
    if (!f) { sprintf(msg, "can't write %s", path); return 0; }
    fprintf(f, "; StarStereo 93 document\n[StarStereo]\nversion=1\nprojection=%s\n", proj == ST_EQUAL_ANGLE ? "wulff" : "schmidt");
    for (i = 0; i < ngroups; i++)                         /* the layer list's groups (DOC.H): parent 0 is the top */
        fprintf(f, "\n[group %d]\nname=%s\nparent=%d\nopen=%d\n", i + 1, groups[i].name, groups[i].parent + 1, groups[i].open);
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
    int in_set = 0, conv = 0, of = -1, k, n = 0, sect = 0, g = -1;   /* sect: 0 [StarStereo], 1 a dataset, 2 a group, 3 not known */
    layer props;
    if (!f) { sprintf(msg, "can't open %s", path); return 0; }
    if (!fgets(line, sizeof line, f) || !strstr(line, "StarStereo")) { fclose(f); sprintf(msg, "%s isn't a StarStereo document", path); return 0; }
    doc_clear();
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
        } else if (sect == 0 && (v = val(line, "projection"))) { proj = lower_eq(v, "wulff") ? ST_EQUAL_ANGLE : ST_EQUAL_AREA; cdirty = 1; }
        line[0] = 0;
    }
    fclose(f);
    doc_tidy();                                          /* (groups: bad parents and loops to the top, empty ones gone; the
                                                            layers in the tree's order) */
    if (!n) { sprintf(msg, "%s holds no data", path); return 0; }
    strncpy(ssd_path, path, sizeof ssd_path - 1); ssd_path[sizeof ssd_path - 1] = 0;
    sprintf(msg, "%s: %d dataset%s", path, n, n == 1 ? "" : "s");
    return 1;
}
