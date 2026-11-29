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
