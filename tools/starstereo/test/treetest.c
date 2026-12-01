/* TREETEST.C -- for test/treetest.mjs: the layer tree (DOC.H groups) driven by commands on stdin, a line each, layers
   named by their dataset's name, groups by their own:
     new NAME | group LAYER GNAME (a new group holding it) | into LAYER GNAME | out LAYER | ungroup GNAME
     step layer|group NAME up|down | show GNAME 0|1 | hide LAYER | shut GNAME | remove LAYER
     save PATH | load PATH | tree | stack | state GNAME
   tree: "  " per depth, then "[G] name (state)" for a group (+ shut) or "name" (- hidden) for a layer, top first.
   stack: the layers bottom to top, each "name@group" (the group's name, or "-"). */
#include <stdio.h>
#include <string.h>
#include "doc.h"
#include "ssd.h"
#include "statdata.h"
#include "fault.h"
#include "rose.h"
#include "unc.h"
#include "result.h"

static int layer_named(const char *s) { int i; for (i = 0; i < nlayers; i++) if (!strcmp(ds_name[layers[i].ds], s)) return i; return -1; }
static int group_named(const char *s) { int i; for (i = 0; i < ngroups; i++) if (!strcmp(groups[i].name, s)) return i; return -1; }
int main(void)
{
    char line[300], a[100], b[100], c[100], msg[300];
    tree_row t[64];
    int i, k, nt;
    data_new();
    while (fgets(line, sizeof line, stdin)) {
        a[0] = b[0] = c[0] = 0;
        if (sscanf(line, "%99s %99s %99s", a, b, c) < 1) continue;
        if (!strcmp(a, "new")) doc_new(b);
        else if (!strcmp(a, "group")) { if (doc_group_new(layer_named(b), c) < 0) printf("group refused\n"); }
        else if (!strcmp(a, "into")) doc_group_join(layer_named(b), group_named(c));
        else if (!strcmp(a, "out")) doc_group_join(layer_named(b), -1);
        else if (!strcmp(a, "ungroup")) doc_ungroup(group_named(b));
        else if (!strcmp(a, "step")) printf("step %s\n", doc_step(!strcmp(b, "group"), !strcmp(b, "group") ? group_named(c) : layer_named(c), strstr(line, " up") != 0) ? "moved" : "stayed");
        else if (!strcmp(a, "show")) doc_group_show(group_named(b), c[0] == '1');
        else if (!strcmp(a, "hide")) layers[layer_named(b)].visible = 0;
        else if (!strcmp(a, "shut")) groups[group_named(b)].open = 0;
        else if (!strcmp(a, "remove")) doc_remove(layer_named(b));
        else if (!strcmp(a, "save")) { if (!ssd_save(b, msg)) printf("save: %s\n", msg); }
        else if (!strcmp(a, "load")) { if (!ssd_load(b, msg)) printf("load: %s\n", msg); }
        else if (!strcmp(a, "state")) printf("state %d\n", doc_group_state(group_named(b)));
        else if (!strcmp(a, "proj")) printf("proj %s\n", proj == ST_EQUAL_ANGLE ? "wulff" : "schmidt");
        else if (!strcmp(a, "csv")) { if (!doc_add(b, -1, msg)) printf("csv: %s\n", msg); }
        else if (!strcmp(a, "split")) { if (stat_split_by(b, msg) < 0) printf("split: %s\n", msg); }
        else if (!strcmp(a, "invert")) { fault_stress S; if (!fault_invert(&S, 0, msg)) printf("invert: %s\n", msg); }
        else if (!strcmp(a, "mags")) { double x = 0, y = 0, z = 0; sscanf(line, "%*s %lf %lf %lf", &x, &y, &z); fault_s1mag = (s32)(x * 65536); fault_s3mag = (s32)(y * 65536); fault_pf = (s32)(z * 65536); fault_mags = 1; }
        else if (!strcmp(a, "tend")) show_tend = b[0] - '0';
        else if (!strcmp(a, "kin")) {                    /* kin DD/DIP PHI LAT SHOW: the active dataset against a slope (KIN.H) */
            static char out[1400];
            kin_spec s;
            double dd = 0, dip = 0, ph = 30, la = 20;
            int show = 1;
            sscanf(line, "%*s %lf/%lf %lf %lf %d", &dd, &dip, &ph, &la, &show);
            s.dd = (s32)(dd * 65536); s.dip = (s32)(dip * 65536); s.phi = (s32)(ph * 65536); s.lat = (s32)(la * 65536); s.tlat = 0; s.nolim = 0;   /* (tlat 0: toppling's default 30) */
            if (!stat_kinematic(out, "\n", &s, show)) printf("kin: %s\n", out);
        }
        else if (!strcmp(a, "kinheld")) {                /* the analysis held: the slope, the mode drawn, the counts, its dataset */
            int lk = res_latest(RK_KIN);
            const kin_result *K;
            if (lk < 0 || !results[lk].pay) { printf("kinheld none\n"); continue; }
            K = (const kin_result *)results[lk].pay;
            printf("kinheld %.2f/%.2f %.2f %.2f show %d planes %ld planar %ld topple %ld pairs %ld wedge %ld %ld of %s changed %d\n",
                   K->s.dd / 65536.0, K->s.dip / 65536.0, K->s.phi / 65536.0, K->s.lat / 65536.0, results[lk].mode, K->planes,
                   K->planar, K->topple, K->pairs, K->wedge1, K->wedge2, results[lk].ds >= 0 ? ds_name[results[lk].ds] : "-", changed);
        }
        else if (!strcmp(a, "rose") || !strcmp(a, "hist")) {   /* rose WHAT WIDTH SMOOTH | hist WHAT WIDTH: a chart of the active dataset */
            static char out[1800];
            rose_spec s = rose_spec_of[a[0] == 'h'];
            int what = 0, w = 10, sm = 0;
            sscanf(line, "%*s %d %d %d", &what, &w, &sm);
            s.what = what; s.width = (s32)w << 16; s.kernel = (s32)sm << 16;
            if (!stat_rose(out, "\n", &s, a[0] == 'h')) printf("rose: %s\n", out);
        }
        else if (!strcmp(a, "chart")) {                  /* the chart shown: what, of which dataset, its numbers */
            int ch = res_chart();
            const rose_result *Q;
            if (ch < 0) { printf("chart none\n"); continue; }
            Q = (const rose_result *)results[ch].pay;
            printf("chart %d what %d width %.1f smooth %.1f n %ld mean %.3f rbar %.5f of %s\n", results[ch].kind == RK_ROSE ? 1 : 2, Q->s.what, Q->s.width / 65536.0,
                   Q->s.kernel / 65536.0, Q->n, (results[ch].kind == RK_ROSE ? Q->mean : Q->hmean) / 65536.0, Q->rbar / 1073741824.0,
                   results[ch].ds >= 0 ? ds_name[results[ch].ds] : "-");
        }
        else if (!strcmp(a, "unc")) {                    /* unc AZ DIP DRAWS CLOUDS: the readings' error, on the active dataset */
            static char out[1600];
            unc_spec s;
            int az = 2, dp = 3, dr = 100, cl = 1;
            sscanf(line, "%*s %d %d %d %d", &az, &dp, &dr, &cl);
            s.saz = (s32)az << 16; s.sdip = (s32)dp << 16; s.draws = dr;
            if (!stat_uncertainty(out, "\n", &s, cl)) printf("unc: %s\n", out);
        }
        else if (!strcmp(a, "uncheld")) {
            int lu = res_latest(RK_UNC);
            const unc_result *U;
            if (lu < 0 || !results[lu].pay) { printf("uncheld none\n"); continue; }
            U = (const unc_result *)results[lu].pay;
            printf("uncheld %.2f %.2f %d clouds %d n %ld cone %.4f %.4f of %s\n", U->s.saz / 65536.0, U->s.sdip / 65536.0, U->s.draws, results[lu].shown ? results[lu].mode : 0,
                   U->n, U->c_mean / 65536.0, U->c_e1 / 65536.0, results[lu].ds >= 0 ? ds_name[results[lu].ds] : "-");
        }
        else if (!strcmp(a, "rnote")) {                  /* rnote N TEXT: a result's notes */
            int i = atoi(b) - 1;
            const char *t = strstr(line, b) + strlen(b);
            char nb[100];
            while (*t == ' ') t++;
            strncpy(nb, t, sizeof nb - 1); nb[sizeof nb - 1] = 0; nb[strcspn(nb, "\r\n")] = 0;
            if (i >= 0 && i < nres) res_notes(i, nb);
        }
        else if (!strcmp(a, "reslist")) {                /* the results: a line each, then their count */
            int i;
            printf("reslist\n");
            for (i = 0; i < nres; i++) printf("res %s of %s notes %s\n", results[i].name, results[i].ds >= 0 && results[i].ds < ndocs ? ds_name[results[i].ds] : "-", results[i].notes ? results[i].notes : "-");
            printf("count %d\n", nres);
        }
        else if (!strcmp(a, "activate")) { int L = layer_named(b); if (L >= 0) doc_select(layers[L].ds); }
        else if (!strcmp(a, "omit")) { int i = atoi(b) - 1; if (i >= 0 && i < nres) results[i].omit = c[0] != '0'; }
        else if (!strcmp(a, "order")) {                  /* the report's results, in its order (RESULT.H) */
            int ord[MAXRES], k, n = res_report_order(ord);
            printf("order");
            for (k = 0; k < n; k++) printf(" | %s of %s", results[ord[k]].name, results[ord[k]].ds >= 0 && results[ord[k]].ds < ndocs ? ds_name[results[ord[k]].ds] : "-");
            printf("\n");
        }
        else if (!strcmp(a, "held")) {                   /* the stress held: s1 s3 as trend/plunge, phi, the magnitudes, the contours */
            s32 t1, p1, t3, p3;
            if (!fault_have) { printf("held none\n"); continue; }
            st_to_line(&fault_last.s1, &t1, &p1); st_to_line(&fault_last.s3, &t3, &p3);
            printf("held %.2f/%.2f %.2f/%.2f phi %.4f n %ld mags %d %.3f %.3f %.3f tend %d\n", t1 / 65536.0, p1 / 65536.0, t3 / 65536.0, p3 / 65536.0,
                   fault_last.phi / 65536.0, fault_last.n, fault_mags, fault_s1mag / 65536.0, fault_s3mag / 65536.0, fault_pf / 65536.0, show_tend);
        }
        else if (!strcmp(a, "tree")) {
            nt = doc_tree(t, 64);
            printf("tree\n");
            for (i = 0; i < nt; i++) {
                for (k = 0; k < t[i].depth; k++) printf("  ");
                if (t[i].isgroup) printf("[G] %s (%d)%s\n", groups[t[i].index].name, doc_group_state(t[i].index), groups[t[i].index].open ? "" : " +");
                else printf("%s%s\n", ds_name[layers[t[i].index].ds], layers[t[i].index].visible ? "" : " -");
            }
            printf("end\n");
        } else if (!strcmp(a, "stack")) {
            printf("stack");
            for (i = 0; i < nlayers; i++) printf("%s%s@%s", i ? " | " : " ", ds_name[layers[i].ds], layers[i].group >= 0 ? groups[layers[i].group].name : "-");
            printf("\n");
        }
    }
    return 0;
}
