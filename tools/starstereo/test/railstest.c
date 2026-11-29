/* RAILSTEST.C -- for test/railstest.mjs: operations on a layout (core/rails.c) read a line each from stdin, the layout
   printed after each as canonical JSON (tab ids only -- node ids differ from rails's, so nodes are named by what they
   hold). A node is named "T:k": the k-th ancestor of the stack holding tab T (k 0: that stack).
     add TAB TARGET | move TAB TARGET | close TAB | activate TAB | float TAB X Y W H | bounds T X Y W H (the float
     holding T) | raise T | min T | max T | collapse T:k | splitat T:k IDX F
   TARGET: default | stack T AT | insert T:k AT | split T:k|root SIDE (0 left 1 right 2 top 3 bottom) | float T AT |
           newfloat X Y W H
   Also: "write" (the layout's text) and "reread" (written and read back: must print the same). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rails.h"

static rl_state S;

static int ancestor(int tab, int k)                    /* the node: k-th ancestor of tab's stack -> its id, or -1 */
{
    int i = rl_find_tab(&S, tab, 0), p, n;
    while (k-- > 0 && i >= 0) {
        for (p = 0; p < RL_MAXN; p++) if (S.node[p].kind == RL_SPLIT) { for (n = 0; n < S.node[p].nchild; n++) if (S.node[p].child[n] == i) break; if (n < S.node[p].nchild) break; }
        i = p < RL_MAXN ? p : -1;
    }
    return i < 0 ? -1 : S.node[i].id;
}
static int node_ref(char **p)                          /* "T:k" or "root" -> a node id (-1 the root for split) */
{
    char *w = strtok(*p ? *p : 0, " \r\n");
    int t, k;
    *p = 0;
    if (!w) return -2;
    if (!strcmp(w, "root")) return -1;
    if (sscanf(w, "%d:%d", &t, &k) != 2) return -2;
    return ancestor(t, k);
}
static int float_of(int tab) { int f; rl_find_tab(&S, tab, &f); return f < 0 ? -1 : S.fl[f].id; }
static long num(void) { char *w = strtok(0, " \r\n"); return w ? atol(w) : 0; }
static int target(rl_target *t)
{
    char *w = strtok(0, " \r\n"), *none = 0;
    memset(t, 0, sizeof *t); t->at = -1;
    if (!w) return 0;
    if (!strcmp(w, "default")) { t->to = RL_TO_DEFAULT; return 1; }
    if (!strcmp(w, "stack")) { int tab = (int)num(); t->to = RL_TO_STACK; t->id = S.node[rl_find_tab(&S, tab, 0)].id; t->at = (int)num(); return 1; }
    if (!strcmp(w, "float")) { int tab = (int)num(); t->to = RL_TO_FLOAT; t->id = float_of(tab); t->at = (int)num(); return 1; }
    if (!strcmp(w, "insert")) { t->to = RL_TO_INSERT; t->id = node_ref(&none); t->at = (int)num(); return 1; }
    if (!strcmp(w, "split")) { t->to = RL_TO_SPLIT; t->id = node_ref(&none); t->side = (int)num(); return 1; }
    if (!strcmp(w, "newfloat")) { t->to = RL_TO_NEWFLOAT; t->x = num(); t->y = num(); t->w = num(); t->h = num(); return 1; }
    return 0;
}

static void p_flex(s32 f) { if (f == RL_UNSET) printf("null"); else printf("%.6f", f / 65536.0); }
static void p_node(int i)
{
    const rl_node *n = &S.node[i];
    int k;
    if (n->kind == RL_SPLIT) {
        printf("{\"d\":\"%s\",\"f\":", n->dir == RL_ROW ? "row" : "col"); p_flex(n->flex);
        printf(",\"s\":"); if (n->size == RL_UNSET) printf("null"); else printf("%ld", n->size);
        printf(",\"x\":%d,\"c\":[", n->collapsed);
        for (k = 0; k < n->nchild; k++) { if (k) printf(","); p_node(n->child[k]); }
        printf("]}");
        return;
    }
    printf("{\"t\":[");
    for (k = 0; k < n->ntab; k++) printf("%s%d", k ? "," : "", n->tab[k]);
    printf("],\"a\":%d,\"f\":", n->active); p_flex(n->flex);
    printf(",\"s\":"); if (n->size == RL_UNSET) printf("null"); else printf("%ld", n->size);
    printf(",\"x\":%d}", n->collapsed);
}
static void p_state(void)
{
    int k;
    printf("{\"root\":");
    if (S.root < 0) printf("null"); else p_node(S.root);
    printf(",\"floats\":[");
    for (k = 0; k < S.nfl; k++) {
        const rl_float *f = &S.fl[k];
        printf("%s{\"x\":%ld,\"y\":%ld,\"w\":%ld,\"h\":%ld,\"z\":%ld,\"min\":%d,\"max\":%d,\"st\":", k ? "," : "", f->x, f->y, f->w, f->h, f->z, f->minimized, f->maximized);
        p_node(f->stack);
        printf("}");
    }
    printf("]}\n");
}

int main(void)
{
    char line[300], buf[8192];
    rl_init(&S);
    while (fgets(line, sizeof line, stdin)) {
        char *op = strtok(line, " \r\n");
        rl_target t;
        int ok = 1, tab;
        if (!op) continue;
        if (!strcmp(op, "add")) { tab = (int)num(); ok = target(&t) && rl_add(&S, tab, &t); }
        else if (!strcmp(op, "move")) { tab = (int)num(); ok = target(&t) && rl_move(&S, tab, &t); }
        else if (!strcmp(op, "close")) ok = rl_close(&S, (int)num());
        else if (!strcmp(op, "activate")) ok = rl_activate(&S, (int)num());
        else if (!strcmp(op, "float")) { long a, b, c, d; tab = (int)num(); a = num(); b = num(); c = num(); d = num(); ok = rl_float_tab(&S, tab, a, b, c, d); }
        else if (!strcmp(op, "bounds")) { long a, b, c, d; int f = float_of((int)num()); a = num(); b = num(); c = num(); d = num(); ok = rl_float_bounds(&S, f, a, b, c, d); }
        else if (!strcmp(op, "raise")) ok = rl_raise(&S, float_of((int)num()));
        else if (!strcmp(op, "min")) ok = rl_toggle_min(&S, float_of((int)num()));
        else if (!strcmp(op, "max")) ok = rl_toggle_max(&S, float_of((int)num()), 1000, 700);
        else if (!strcmp(op, "collapse")) { char *none = 0; ok = rl_toggle_collapsed(&S, node_ref(&none)); }
        else if (!strcmp(op, "splitat")) { char *none = 0; int nid = node_ref(&none), idx = (int)num(); long f = num(); ok = rl_split_at(&S, nid, idx, (s32)(f * 65536L / 1000)); }
        else if (!strcmp(op, "layout")) {              /* layout W H GAP: each node's rectangle, and the node's shape (for the checks) */
            rl_rect r[RL_MAXRECT];
            int n, k;
            long w = num(), h = num(), g = num();
            rl_layout(&S, 0, 0, w, h, g, r, &n);
            printf("[");
            for (k = 0; k < n; k++) {
                const rl_node *nd = &S.node[r[k].node];
                int c;
                printf("%s{\"i\":%d,\"x\":%ld,\"y\":%ld,\"w\":%ld,\"h\":%ld,\"split\":%d,\"dir\":%d,\"f\":%.6f,\"x0\":%d,\"kids\":[", k ? "," : "", r[k].node, r[k].x, r[k].y, r[k].w, r[k].h,
                       nd->kind == RL_SPLIT, nd->dir, nd->flex == RL_UNSET ? 1.0 : nd->flex / 65536.0, nd->collapsed);
                for (c = 0; nd->kind == RL_SPLIT && c < nd->nchild; c++) printf("%s%d", c ? "," : "", nd->child[c]);
                printf("]}");
            }
            printf("]\n");
            continue;
        }
        else if (!strcmp(op, "write")) { rl_write(&S, buf, sizeof buf); printf("%s\n", buf); continue; }
        else if (!strcmp(op, "reread")) { rl_state T; rl_write(&S, buf, sizeof buf); if (!rl_read(&T, buf)) { printf("reread failed\n"); continue; } S = T; }
        else { printf("? %s\n", op); continue; }
        if (!ok) printf("refused\n");
        p_state();
    }
    return 0;
}
