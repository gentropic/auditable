/*
 * DOC.C -- the document: datasets taking turns as the active one, and their
 * layers drawn bottom to top.
 */
#include <stdlib.h>
#include <string.h>
#include "result.h"
#include "doc.h"

int ndocs = 0, active = -1, nlayers = 0, ngroups = 0;
layer layers[MAXDS];
lgroup groups[MAXGRP];
char ds_name[MAXDS][32];
static data_state ds[MAXDS];

/* the layer colours, in turn (C_L1..C_L8): the first free one */
static int next_colour(void)
{
    int used[8], k, i;
    memset(used, 0, sizeof used);
    for (i = 0; i < nlayers; i++) if (layers[i].pcol >= C_L1 && layers[i].pcol <= C_L8) used[layers[i].pcol - C_L1] = 1;
    for (k = 0; k < 8; k++) if (!used[k]) return C_L1 + k;
    return C_L1 + nlayers % 8;
}

/* the active dataset back into its value, its contour counts kept while they are good */
static void stash(void)
{
    if (active < 0) return;
    if (!cdirty) data_keep_counts(&ds[active], cnt_method, cnt_proj); else ds[active].cvalid = 0;
    data_take(&ds[active]);
}

void doc_select(int i)
{
    if (i == active || i < 0 || i >= ndocs) return;
    stash();
    data_give(&ds[i]);
    active = i;
}

static void adopt(const char *name);
int doc_add(const char *path, int want, char *msg) { return doc_add_map(path, want, 0, msg); }
int doc_add_map(const char *path, int want, const int *map, char *msg)
{
    const char *b;
    if (ndocs >= MAXDS) { strcpy(msg, "a document holds " MAXDS_SAY " datasets at most"); return 0; }
    stash();                                             /* the globals left empty: the file reads into fresh rows */
    if (!data_load_map(path, want, map, msg)) {                   /* whatever the failed read left: dropped; the active one back */
        data_state junk;
        memset(&junk, 0, sizeof junk); data_take(&junk); data_free(&junk);
        if (active >= 0) data_give(&ds[active]);
        return 0;
    }
    b = strrchr(path, '\\'); if (!b) b = strrchr(path, '/');
    adopt(b ? b + 1 : path);
    return 1;
}
/* the globals (just read, or just made) become a new dataset, with a layer on top */
static void adopt(const char *name)
{
    int k = ndocs++;
    layer L;
    memset(&ds[k], 0, sizeof ds[k]);
    active = k;
    text_copy(ds_name[k], name, sizeof ds_name[k]);
    memset(&L, 0, sizeof L);
    L.ds = k; L.visible = 1; L.points = 1; L.circles = -1; L.contour = 0; L.stats = nlayers == 0; L.faults = 1;
    L.pcol = next_colour(); L.gcol = nlayers == 0 ? C_GC : L.pcol;
    L.group = -1; L.intext = 1;
    {   static int seq = 0; L.uid = ++seq; }
    layers[nlayers++] = L;
}
int doc_layer_by_uid(int uid) { int i; for (i = 0; i < nlayers; i++) if (uid && layers[i].uid == uid) return i; return -1; }
#ifndef FIELD_EDITION
/* how dataset d was made from its source (a rotated layer's steps), or "" */
const char *doc_history(int d)
{
    if (d < 0 || d >= ndocs) return "";
    return d == active ? data_hist : ds[d].hist;
}
#endif
/* anything not saved: the active dataset's edits, or another's */
int doc_changed(void)
{
    int i;
    if (changed) return 1;
    for (i = 0; i < ndocs; i++) if (i != active && ds[i].changed) return 1;
    return 0;
}
/* an empty dataset (with a layer on top), active, to be filled */
int doc_new(const char *name)
{
    if (ndocs >= MAXDS) return 0;
    stash();
    data_new();
    adopt(name);
    return 1;
}

int held_take(held_row *h, const row *w, int nc)
{
    char t[256];
    int c;
    h->kind = w->kind; h->a1 = w->a1; h->a2 = w->a2;
    memcpy(h->label, w->label, LBL);
    h->cells = 0;
    if (!nc) return 1;
    if (!(h->cells = (char **)calloc((size_t)nc, sizeof(char *)))) return 0;
    for (c = 0; c < nc; c++) { cell_text(t, sizeof t, w, c); if (t[0] && (h->cells[c] = (char *)malloc(strlen(t) + 1)) != 0) strcpy(h->cells[c], t); }
    return 1;
}
void held_free(held_row *h, long nh, int nc)
{
    long j;
    int c;
    for (j = 0; j < nh; j++) if (h[j].cells) { for (c = 0; c < nc; c++) free(h[j].cells[c]); free(h[j].cells); h[j].cells = 0; }
}
long doc_from_held(const char *name, const held_row *h, long nh, const coldef *cd, int nc)
{
    long made;
    int c;
    if (!doc_new(name)) return -1;
    for (c = 0; c < nc; c++) col_add(c, cd[c].name, cd[c].type, cd[c].dec);
    for (made = 0; made < nh; made++) {
        long r = data_insert(nrows - 1, h[made].kind);
        if (r < 0) break;
        memcpy(rows[r].label, h[made].label, LBL);
        data_set(r, h[made].a1, h[made].a2);
        if (h[made].cells) for (c = 0; c < nc; c++) if (h[made].cells[c]) cell_put(&rows[r], c, h[made].cells[c]);
    }
    changed = 1;
    data_refresh();
    return made;
}

long doc_count(int d, long *pl, long *ln)
{
    long a = d == active ? nplanes : ds[d].nplanes, b = d == active ? nlines : ds[d].nlines;
    if (pl) *pl = a;
    if (ln) *ln = b;
    return a + b;
}

int doc_layer_of(int d) { int i; for (i = 0; i < nlayers; i++) if (layers[i].ds == d) return i; return -1; }

void doc_remove(int li)
{
    int d, i;
    data_state gone;
    if (li < 0 || li >= nlayers) return;
    d = layers[li].ds;
    res_dataset_gone(d);                                 /* (its results go with it: RESULT.H) */
    if (d == active) { memset(&gone, 0, sizeof gone); data_take(&gone); gone.counts = ds[d].counts; data_free(&gone); ds[d].counts = 0; active = -1; }
    else data_free(&ds[d]);
    for (i = d; i + 1 < ndocs; i++) { ds[i] = ds[i + 1]; memcpy(ds_name[i], ds_name[i + 1], sizeof ds_name[i]); }
    ndocs--;
    memset(&ds[ndocs], 0, sizeof ds[ndocs]);
    for (i = li; i + 1 < nlayers; i++) layers[i] = layers[i + 1];
    nlayers--;
    for (i = 0; i < nlayers; i++) if (layers[i].ds > d) layers[i].ds--;
    if (active > d) active--;
    if (active < 0 && nlayers) { data_give(&ds[layers[nlayers - 1].ds]); active = layers[nlayers - 1].ds; }
    if (!nlayers) data_new();
    doc_tidy();                                          /* (a group left empty goes) */
}

void doc_clear(void)
{
    while (nlayers) doc_remove(nlayers - 1);
    ndocs = 0; active = -1; ngroups = 0;
    res_clear();
    data_new();
}

void doc_detach(void)
{
    int i;
    for (i = nlayers - 1; i >= 0; i--) if (layers[i].ds != active) doc_remove(i);   /* (the others freed) */
    res_detached(active);                                /* (its results stay: of the one dataset there is) */
    if (active >= 0) memset(&ds[active], 0, sizeof ds[active]);                      /* (its rows are the globals) */
    ndocs = 0; nlayers = 0; active = -1; ngroups = 0;
}

void doc_move(int li, int to)
{
    layer L;
    int i;
    if (li < 0 || li >= nlayers || to < 0 || to >= nlayers || to == li) return;
    L = layers[li];
    if (to > li) for (i = li; i < to; i++) layers[i] = layers[i + 1];
    else for (i = li; i > to; i--) layers[i] = layers[i - 1];
    layers[to] = L;
}

void doc_counts_stale(void) { int i; for (i = 0; i < MAXDS; i++) ds[i].cvalid = 0; cdirty = 1; }
/* the view turned: the square grid's counts are of the view, and stale; the lattice's are of the world, and stand */
void doc_counts_view_stale(void) { int i; for (i = 0; i < MAXDS; i++) if (ds[i].cvalid && !ds[i].cgrid) ds[i].cvalid = 0; if (!cnt_grid) cdirty = 1; }

void doc_draw_layers(canvas *c)
{
    int keep = active, i, gc;
    for (i = 0; i < nlayers; i++) {
        const layer *L = &layers[i];
        int need, quick;
        if (!L->visible) continue;
        doc_select(L->ds);
        need = n && L->contour && (cdirty || cnt_method != L->contour || cnt_grid != CNT_WANT(L->contour) || (!cnt_grid && cnt_proj != proj));
        quick = net_quick || (net_turning && (need || !cnt_grid));   /* (turning: nothing counted; the lattice's contours
                                                    drawn as they are -- the world's, turned -- the square grid's not: its
                                                    counts are of the view as it was) */
        if (need && !quick) {
            data_count(L->contour, proj, 0, 0);
#ifndef FIELD_EDITION
            if (data_cancel && cdirty) layers[i].contour = 0;   /* (counting stopped: its contours off, not counted again) */
#endif
        }
        gc = L->circles > 0 || (L->circles < 0 && nplanes && nplanes <= 60);
        net_data(c, quick || cdirty ? 0 : L->contour, gc, L->gcol, L->points, L->pcol, L->pcol, L->stats);   /* (counts not made -- one already running -- not drawn) */
        net_faults(c, L->faults, C_INK);
    }
    doc_select(keep);
}

/* ---- groups: the tree (DOC.H) ---- */
int doc_in_group(int li, int g)
{
    int h = layers[li].group, k;
    for (k = 0; h >= 0 && k <= MAXGRP; k++) { if (h == g) return 1; h = groups[h].parent; }
    return 0;
}
static int top_of(int g) { int i, t = -1; for (i = 0; i < nlayers; i++) if (i > t && doc_in_group(i, g)) t = i; return t; }

/* a parent's children (a group, or -1: the top), top first by their topmost layer -- and, when doc_step asks, two
   of them swapped (keys: group * 100 + index, a layer's group 0) */
typedef struct { char isgroup; int index, top; } node;
static int swap_a = -1, swap_b = -1;
static int children(int p, node *c)
{
    int k = 0, i, j, a = -1, b = -1;
    node x;
    for (i = 0; i < nlayers; i++) if (layers[i].group == p) { c[k].isgroup = 0; c[k].index = i; c[k].top = i; k++; }
    for (i = 0; i < ngroups; i++) if (groups[i].parent == p) { c[k].isgroup = 1; c[k].index = i; c[k].top = top_of(i); k++; }
    for (i = 1; i < k; i++) { x = c[i]; for (j = i; j > 0 && c[j - 1].top < x.top; j--) c[j] = c[j - 1]; c[j] = x; }
    if (swap_a >= 0) {
        for (i = 0; i < k; i++) { int key = c[i].isgroup * 100 + c[i].index; if (key == swap_a) a = i; if (key == swap_b) b = i; }
        if (a >= 0 && b >= 0) { x = c[a]; c[a] = c[b]; c[b] = x; }
    }
    return k;
}
static void order_of(int p, int *ord, int *no)            /* every layer under p, top first */
{
    node c[MAXDS + MAXGRP];
    int k = children(p, c), i;
    for (i = 0; i < k; i++) if (c[i].isgroup) order_of(c[i].index, ord, no); else ord[(*no)++] = c[i].index;
}
static void rows_of(int p, int depth, tree_row *out, int *nr, int max)
{
    node c[MAXDS + MAXGRP];
    int k = children(p, c), i;
    for (i = 0; i < k && *nr < max; i++) {
        out[*nr].isgroup = c[i].isgroup; out[*nr].index = c[i].index; out[*nr].depth = depth; (*nr)++;
        if (c[i].isgroup && groups[c[i].index].open) rows_of(c[i].index, depth + 1, out, nr, max);
    }
}
int doc_tree(tree_row *out, int max) { int nr = 0; rows_of(-1, 0, out, &nr, max); return nr; }

/* the stack put back in the tree's order (so each group's layers are together), bottom to top */
static void restack(void)
{
    int ord[MAXDS], no = 0, k;
    layer L[MAXDS];
    order_of(-1, ord, &no);
    if (no != nlayers) return;                           /* (a group loop or a lost layer: leave the stack alone) */
    for (k = 0; k < no; k++) L[no - 1 - k] = layers[ord[k]];
    memcpy(layers, L, (size_t)no * sizeof *L);
}
static void drop_group(int g)                             /* g gone: its members to its parent, the indices after it closed up */
{
    int i, up = groups[g].parent;
    for (i = 0; i < nlayers; i++) { if (layers[i].group == g) layers[i].group = up; if (layers[i].group > g) layers[i].group--; }
    for (i = 0; i < ngroups; i++) { if (groups[i].parent == g) groups[i].parent = up; }
    for (i = g; i + 1 < ngroups; i++) groups[i] = groups[i + 1];
    ngroups--;
    for (i = 0; i < ngroups; i++) if (groups[i].parent > g) groups[i].parent--;
}
void doc_tidy(void)
{
    int g, i, k, bad;
    for (i = 0; i < nlayers; i++) if (layers[i].group < -1 || layers[i].group >= ngroups) layers[i].group = -1;
    for (g = 0; g < ngroups; g++) {                      /* (a parent that isn't one, or a loop: to the top) */
        int h = groups[g].parent;
        if (h < -1 || h >= ngroups || h == g) { groups[g].parent = -1; continue; }
        for (k = 0, bad = 0; h >= 0; k++, h = groups[h].parent) if (k > MAXGRP || h == g) { bad = 1; break; }
        if (bad) groups[g].parent = -1;
    }
    for (g = ngroups - 1; g >= 0; g--) if (top_of(g) < 0) drop_group(g);
    restack();
}
int doc_group_make(const char *name, int parent)
{
    int g;
    if (ngroups >= MAXGRP) return -1;
    g = ngroups++;
    memset(&groups[g], 0, sizeof groups[g]);
    strncpy(groups[g].name, name, sizeof groups[g].name - 1);
    groups[g].parent = parent >= -1 && parent < g ? parent : -1;
    groups[g].open = 1;
    return g;
}
int doc_group_new(int li, const char *name)
{
    int g;
    if (li < 0 || li >= nlayers || (g = doc_group_make(name, layers[li].group)) < 0) return -1;
    layers[li].group = g;
    restack();
    return g;
}
void doc_group_join(int li, int g)
{
    if (li < 0 || li >= nlayers || g < -1 || g >= ngroups) return;
    layers[li].group = g;
    doc_tidy();
}
void doc_ungroup(int g) { if (g >= 0 && g < ngroups) { drop_group(g); doc_tidy(); } }
int doc_group_state(int g)
{
    int i, on = 0, all = 0;
    for (i = 0; i < nlayers; i++) if (doc_in_group(i, g)) { all++; if (layers[i].visible) on++; }
    return !on ? 0 : on == all ? 2 : 1;
}
void doc_group_show(int g, int on) { int i; for (i = 0; i < nlayers; i++) if (doc_in_group(i, g)) layers[i].visible = on; }
int doc_step(int isgroup, int index, int up)
{
    node c[MAXDS + MAXGRP];
    int p = isgroup ? groups[index].parent : layers[index].group, k = children(p, c), i, at = -1, to;
    for (i = 0; i < k; i++) if (c[i].isgroup == isgroup && c[i].index == index) at = i;
    to = up ? at - 1 : at + 1;                           /* (top first: up is the one before) */
    if (at < 0 || to < 0 || to >= k) return 0;
    swap_a = isgroup * 100 + index; swap_b = c[to].isgroup * 100 + c[to].index;
    restack();
    swap_a = swap_b = -1;
    return 1;
}
