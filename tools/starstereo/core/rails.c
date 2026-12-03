/* RAILS.C -- @gcu/rails's layout model in C (RAILS.H). Each function follows its JS counterpart: state.js (tidy,
   cleanup, placeStack, avgFlex, removeTabFromStack, fixActive) and api.js (insertAtTarget, addTab, closeTab, moveTab,
   floatTab, the float operations, toggleCollapsed) -- the oracle test compares them on random sequences */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rails.h"

#define ONE16 (1L << 16)
#define FLEX(n) ((n)->flex == RL_UNSET ? ONE16 : (n)->flex)   /* (rails: flex ?? 1) */

void rl_init(rl_state *s) { memset(s, 0, sizeof *s); s->root = -1; s->next_id = 1; }

static int new_node(rl_state *s, int kind)
{
    int i;
    for (i = 0; i < RL_MAXN && s->node[i].kind != RL_FREE; i++) ;
    if (i == RL_MAXN) return -1;
    memset(&s->node[i], 0, sizeof s->node[i]);
    s->node[i].kind = kind; s->node[i].id = s->next_id++;
    s->node[i].flex = RL_UNSET; s->node[i].size = RL_UNSET;
    return i;
}
static void free_node(rl_state *s, int i) { s->node[i].kind = RL_FREE; }

int rl_find_node(const rl_state *s, int id)
{
    int i;
    for (i = 0; i < RL_MAXN; i++) if (s->node[i].kind != RL_FREE && s->node[i].id == id) return i;
    return -1;
}
/* is node i docked (reachable from the root), and its parent's index and its place there */
static int parent_of(const rl_state *s, int i, int *at)
{
    int p, k;
    for (p = 0; p < RL_MAXN; p++) if (s->node[p].kind == RL_SPLIT)
        for (k = 0; k < s->node[p].nchild; k++) if (s->node[p].child[k] == i) { if (at) *at = k; return p; }
    return -1;
}
/* the docked stacks in tree order (rails's dockStacks) */
static void dock_stacks(const rl_state *s, int i, int *out, int *n)
{
    int k;
    if (i < 0) return;
    if (s->node[i].kind == RL_STACK) { out[(*n)++] = i; return; }
    for (k = 0; k < s->node[i].nchild; k++) dock_stacks(s, s->node[i].child[k], out, n);
}
static int tab_index(const rl_node *st, int tab) { int k; for (k = 0; k < st->ntab; k++) if (st->tab[k] == tab) return k; return -1; }
int rl_find_tab(const rl_state *s, int tab, int *fid)
{
    int list[RL_MAXN], n = 0, k;
    dock_stacks(s, s->root, list, &n);
    if (fid) *fid = -1;
    for (k = 0; k < n; k++) if (tab_index(&s->node[list[k]], tab) >= 0) return list[k];
    for (k = 0; k < s->nfl; k++) if (tab_index(&s->node[s->fl[k].stack], tab) >= 0) { if (fid) *fid = k; return s->fl[k].stack; }
    return -1;
}
static int float_index(const rl_state *s, int fid) { int k; for (k = 0; k < s->nfl; k++) if (s->fl[k].id == fid) return k; return -1; }
/* a stack by id: docked, or a float's (rails's findStack) */
static int stack_by_id(const rl_state *s, int id)
{
    int i = rl_find_node(s, id);
    if (i < 0 || s->node[i].kind != RL_STACK) return -1;
    return i;
}

/* the tab out of its stack; the active one falls back to the tab before it (rails: max(0, idx - 1)) */
static void take_tab(rl_state *s, int st, int tab)
{
    rl_node *n = &s->node[st];
    int k = tab_index(n, tab);
    if (k < 0) return;
    memmove(&n->tab[k], &n->tab[k + 1], (size_t)(n->ntab - k - 1) * sizeof n->tab[0]);
    n->ntab--;
    if (n->active == tab && n->ntab) n->active = n->tab[k - 1 < 0 ? 0 : k - 1];
}
static void fix_active(rl_node *n) { if (n->ntab && tab_index(n, n->active) < 0) n->active = n->tab[0]; }

/* rails's tidy: the subtree normalized; its index, or -1 (gone) */
static int tidy(rl_state *s, int i)
{
    rl_node *n = &s->node[i];
    int out[RL_MAXN], no = 0, k, j, c;
    if (n->kind == RL_STACK) {
        if (!n->ntab) { free_node(s, i); return -1; }
        fix_active(n);
        return i;
    }
    {   int kids[RL_MAXC], nk = n->nchild;
        memcpy(kids, n->child, sizeof kids);
        for (k = 0; k < nk; k++) kids[k] = tidy(s, kids[k]);     /* (rails: children.map(tidy), first) */
        for (k = 0; k < nk; k++) {
            if ((c = kids[k]) < 0) continue;
            if (s->node[c].kind == RL_SPLIT && s->node[c].dir == n->dir && s->node[c].size == RL_UNSET && !s->node[c].collapsed) {
                s32 sum = 0, cf = FLEX(&s->node[c]);
                for (j = 0; j < s->node[c].nchild; j++) sum += FLEX(&s->node[s->node[c].child[j]]);
                if (!sum) sum = ONE16;
                for (j = 0; j < s->node[c].nchild; j++) {   /* (merged: each keeps its share -- flex x c.flex / sum) */
                    rl_node *g = &s->node[s->node[c].child[j]];
                    g->flex = divsh(mulsh(FLEX(g), cf, 16), sum, 16);
                    out[no++] = s->node[c].child[j];
                }
                free_node(s, c);
            } else out[no++] = c;
        }
    }
    if (!no) { free_node(s, i); return -1; }
    if (no == 1) {
        rl_node *only = &s->node[out[0]];
        only->flex = n->flex;                            /* (rails: the parent's flex, or none) */
        only->size = n->size;
        if (n->collapsible) only->collapsible = 1;
        if (n->collapsed) only->collapsed = 1;
        free_node(s, i);
        return out[0];
    }
    if (no > RL_MAXC) no = RL_MAXC;                      /* (more children than a split holds: the rest lost -- see RL_MAXC) */
    memcpy(n->child, out, (size_t)no * sizeof out[0]); n->nchild = no;
    return i;
}
void rl_cleanup(rl_state *s)
{
    int k, j;
    s->root = s->root >= 0 ? tidy(s, s->root) : -1;
    for (k = j = 0; k < s->nfl; k++) {                   /* a float whose stack emptied goes */
        rl_node *st = &s->node[s->fl[k].stack];
        if (!st->ntab) { free_node(s, s->fl[k].stack); continue; }
        fix_active(st);
        s->fl[j++] = s->fl[k];
    }
    s->nfl = j;
}

static s32 avg_flex(const rl_state *s, const rl_node *p)
{
    long sum = 0;
    int k, m = 0;
    for (k = 0; k < p->nchild; k++) if (s->node[p->child[k]].size == RL_UNSET) { sum += FLEX(&s->node[p->child[k]]); m++; }
    return m ? (s32)(sum / m) : ONE16;
}
static int insert_child(rl_node *p, int at, int c)
{
    if (p->nchild >= RL_MAXC) return 0;
    if (at < 0) at = 0;
    if (at > p->nchild) at = p->nchild;
    memmove(&p->child[at + 1], &p->child[at], (size_t)(p->nchild - at) * sizeof p->child[0]);
    p->child[at] = c; p->nchild++;
    return 1;
}
/* rails's placeStack: a new stack (index st) into the docked tree */
static int place_stack(rl_state *s, const rl_target *t, int st)
{
    int dir, before, i, p, at = 0;
    if (t->to == RL_TO_INSERT) {
        i = rl_find_node(s, t->id);
        if (i < 0 || s->node[i].kind != RL_SPLIT) return 0;
        s->node[st].flex = avg_flex(s, &s->node[i]);
        return insert_child(&s->node[i], t->at < 0 ? s->node[i].nchild : t->at, st);
    }
    dir = t->side == RL_LEFT || t->side == RL_RIGHT ? RL_ROW : RL_COL;
    before = t->side == RL_LEFT || t->side == RL_TOP;
    if (s->root < 0) { s->root = st; return 1; }
    i = t->id < 0 ? s->root : rl_find_node(s, t->id);
    if (i < 0) return 0;
    p = i == s->root ? -1 : parent_of(s, i, &at);
    if (p >= 0 && s->node[p].dir == dir) {               /* the parent's axis: half the target's share */
        if (s->node[i].size != RL_UNSET) s->node[st].flex = avg_flex(s, &s->node[p]);
        else { s32 half = FLEX(&s->node[i]) / 2; s->node[i].flex = half; s->node[st].flex = half; }
        return insert_child(&s->node[p], before ? at : at + 1, st);
    }
    if (s->node[i].kind == RL_SPLIT && s->node[i].dir == dir) {   /* the split's own axis: a new end child */
        s->node[st].flex = avg_flex(s, &s->node[i]);
        return insert_child(&s->node[i], before ? 0 : s->node[i].nchild, st);
    }
    {   int w = new_node(s, RL_SPLIT);                   /* another axis: a new split wraps the target */
        if (w < 0) return 0;
        s->node[w].dir = dir;
        s->node[w].child[0] = before ? st : i; s->node[w].child[1] = before ? i : st; s->node[w].nchild = 2;
        if (s->node[i].flex != RL_UNSET) s->node[w].flex = s->node[i].flex;
        if (s->node[i].size != RL_UNSET) s->node[w].size = s->node[i].size;
        s->node[i].size = RL_UNSET;
        s->node[i].flex = ONE16;
        s->node[st].flex = s->node[i].kind == RL_SPLIT ? ONE16 / 2 : ONE16;   /* (a group gives the newcomer a third) */
        if (p >= 0) s->node[p].child[at] = w; else s->root = w;
    }
    return 1;
}
static long max_z(const rl_state *s) { long z = 0; int k; for (k = 0; k < s->nfl; k++) if (s->fl[k].z > z) z = s->fl[k].z; return z; }
static int new_float(rl_state *s, int tab, long x, long y, long w, long h)
{
    int st;
    rl_float *f;
    if (s->nfl == RL_MAXF || (st = new_node(s, RL_STACK)) < 0) return 0;
    s->node[st].flex = ONE16; s->node[st].tab[0] = tab; s->node[st].ntab = 1; s->node[st].active = tab;
    f = &s->fl[s->nfl];
    memset(f, 0, sizeof *f);
    f->id = s->next_id++; f->stack = st;
    f->x = x < 0 ? 80 : x; f->y = y < 0 ? 80 : y; f->w = w <= 0 ? 400 : w; f->h = h <= 0 ? 300 : h;
    f->z = max_z(s) + 1;
    s->nfl++;
    return 1;
}
/* rails's insertAtTarget */
static int insert_at(rl_state *s, int tab, const rl_target *t)
{
    int st, k;
    switch (t->to) {
    case RL_TO_DEFAULT: {                                /* (rails's defaultAddTarget: the first docked stack, else a new one) */
        int list[RL_MAXN], n = 0;
        dock_stacks(s, s->root, list, &n);
        if (n) { rl_target u; u.to = RL_TO_STACK; u.id = s->node[list[0]].id; u.at = -1; return insert_at(s, tab, &u); }
        if ((st = new_node(s, RL_STACK)) < 0) return 0;
        s->node[st].tab[0] = tab; s->node[st].ntab = 1; s->node[st].active = tab;
        if (s->root >= 0) { rl_target u; u.to = RL_TO_SPLIT; u.id = s->node[s->root].id; u.side = RL_RIGHT; return place_stack(s, &u, st); }
        s->root = st;
        return 1;
    }
    case RL_TO_STACK: case RL_TO_FLOAT: {
        rl_node *n;
        if (t->to == RL_TO_FLOAT) { k = float_index(s, t->id); if (k < 0) return 0; st = s->fl[k].stack; }
        else if ((st = stack_by_id(s, t->id)) < 0) return 0;
        n = &s->node[st];
        if (n->ntab >= RL_MAXT) return 0;
        k = t->at < 0 || t->at > n->ntab ? n->ntab : t->at;
        memmove(&n->tab[k + 1], &n->tab[k], (size_t)(n->ntab - k) * sizeof n->tab[0]);
        n->tab[k] = tab; n->ntab++; n->active = tab;
        return 1;
    }
    case RL_TO_INSERT: case RL_TO_SPLIT:
        if ((st = new_node(s, RL_STACK)) < 0) return 0;
        s->node[st].tab[0] = tab; s->node[st].ntab = 1; s->node[st].active = tab;
        if (!place_stack(s, t, st)) { free_node(s, st); return 0; }
        return 1;
    case RL_TO_NEWFLOAT:
        return new_float(s, tab, t->x, t->y, t->w, t->h);
    }
    return 0;
}

int rl_add(rl_state *s, int tab, const rl_target *t)
{
    if (rl_find_tab(s, tab, 0) >= 0) return 0;           /* (a duplicate) */
    return insert_at(s, tab, t);                         /* (rails's addTab: no cleanup) */
}
int rl_close(rl_state *s, int tab)
{
    int st = rl_find_tab(s, tab, 0);
    if (st < 0) return 0;
    take_tab(s, st, tab);
    rl_cleanup(s);
    return 1;
}
int rl_move(rl_state *s, int tab, const rl_target *t)
{
    int st = rl_find_tab(s, tab, 0), ok;
    if (st < 0) return 0;
    take_tab(s, st, tab);
    ok = insert_at(s, tab, t);
    rl_cleanup(s);
    return ok;
}
void rl_rename_tab(rl_state *s, int from, int to)
{
    int i, k;
    for (i = 0; i < RL_MAXN; i++) if (s->node[i].kind == RL_STACK) {
        for (k = 0; k < s->node[i].ntab; k++) if (s->node[i].tab[k] == from) s->node[i].tab[k] = to;
        if (s->node[i].active == from) s->node[i].active = to;
    }
}
int rl_activate(rl_state *s, int tab)
{
    int st = rl_find_tab(s, tab, 0);
    if (st < 0) return 0;
    s->node[st].active = tab;
    return 1;
}
int rl_float_tab(rl_state *s, int tab, long x, long y, long w, long h)
{
    int st = rl_find_tab(s, tab, 0), ok;
    if (st < 0) return 0;
    take_tab(s, st, tab);
    ok = new_float(s, tab, x, y, w, h);
    rl_cleanup(s);
    return ok;
}
int rl_float_bounds(rl_state *s, int fid, long x, long y, long w, long h)
{
    int k = float_index(s, fid);
    if (k < 0) return 0;
    s->fl[k].x = x; s->fl[k].y = y; s->fl[k].w = w; s->fl[k].h = h;
    return 1;
}
int rl_raise(rl_state *s, int fid)
{
    int k = float_index(s, fid);
    long z;
    if (k < 0) return 0;
    z = max_z(s);
    if (s->fl[k].z >= z) return 1;
    s->fl[k].z = z + 1;
    return 1;
}
int rl_toggle_min(rl_state *s, int fid) { int k = float_index(s, fid); if (k < 0) return 0; s->fl[k].minimized = !s->fl[k].minimized; return 1; }
int rl_toggle_max(rl_state *s, int fid, long ww, long wh)
{
    int k = float_index(s, fid);
    rl_float *f;
    if (k < 0) return 0;
    f = &s->fl[k];
    if (!f->maximized) {
        f->px = f->x; f->py = f->y; f->pw = f->w; f->ph = f->h;
        f->maximized = 1;
        f->x = 0; f->y = 0; f->w = ww; f->h = wh;
    } else {
        f->maximized = 0;
        if (f->pw > 0) { f->x = f->px; f->y = f->py; f->w = f->pw; f->h = f->ph; }
        else { f->x = 80; f->y = 80; f->w = 400; f->h = 300; }
    }
    return 1;
}
int rl_toggle_collapsed(rl_state *s, int nid)
{
    int i = rl_find_node(s, nid);
    if (i < 0 || i == s->root || parent_of(s, i, 0) < 0) return 0;   /* (the root has nothing to fold into) */
    s->node[i].collapsed = !s->node[i].collapsed;
    return 1;
}
int rl_split_at(rl_state *s, int nid, int idx, s32 f)
{
    int i = rl_find_node(s, nid);
    rl_node *a, *b;
    s32 total;
    if (i < 0 || s->node[i].kind != RL_SPLIT || idx < 0 || idx + 1 >= s->node[i].nchild) return 0;
    a = &s->node[s->node[i].child[idx]]; b = &s->node[s->node[i].child[idx + 1]];
    total = FLEX(a) + FLEX(b);
    if (f < 0) f = 0;
    if (f > ONE16) f = ONE16;
    a->flex = mulsh(f, total, 16);
    b->flex = total - a->flex;
    return 1;
}

/* ---- text: "E" (empty) or the tree, prefix -- S id dir flex size flags n children... | K id flex size flags active n
   tabs... -- then "F" floats: F id x y w h z min max px py pw ph K... ---- */
static int put(char **o, char *end, const char *t) { size_t k = strlen(t); if (*o + k + 1 >= end) return 0; memcpy(*o, t, k); *o += k; **o = 0; return 1; }
static int w_node(const rl_state *s, int i, char **o, char *end)
{
    const rl_node *n = &s->node[i];
    char t[64];
    int k;
    if (n->kind == RL_SPLIT) {
        sprintf(t, "S %d %d %ld %ld %d %d ", n->id, n->dir, (long)n->flex, n->size, n->collapsible, n->collapsed);
        if (!put(o, end, t)) return 0;
        sprintf(t, "%d ", n->nchild); if (!put(o, end, t)) return 0;
        for (k = 0; k < n->nchild; k++) if (!w_node(s, n->child[k], o, end)) return 0;
        return 1;
    }
    sprintf(t, "K %d %ld %ld %d %d %d %d ", n->id, (long)n->flex, n->size, n->collapsible, n->collapsed, n->active, n->ntab);
    if (!put(o, end, t)) return 0;
    for (k = 0; k < n->ntab; k++) { sprintf(t, "%d ", n->tab[k]); if (!put(o, end, t)) return 0; }
    return 1;
}
int rl_write(const rl_state *s, char *out, int size)
{
    char *o = out, *end = out + size, t[120];
    int k;
    *o = 0;
    if (s->root < 0) { if (!put(&o, end, "E ")) return 0; }
    else if (!w_node(s, s->root, &o, end)) return 0;
    sprintf(t, "F %d ", s->nfl); if (!put(&o, end, t)) return 0;
    for (k = 0; k < s->nfl; k++) {
        const rl_float *f = &s->fl[k];
        sprintf(t, "%d %ld %ld %ld %ld %ld %d %d %ld %ld %ld %ld ", f->id, f->x, f->y, f->w, f->h, f->z, f->minimized, f->maximized, f->px, f->py, f->pw, f->ph);
        if (!put(&o, end, t) || !w_node(s, f->stack, &o, end)) return 0;
    }
    return 1;
}
static int rd_int(const char **p, long *v) { char *e; *v = strtol(*p, &e, 10); if (e == *p) return 0; *p = e; return 1; }
static int rd_node(rl_state *s, const char **p, int *idx)
{
    char c;
    long v[8];
    int i, k;
    while (**p == ' ') (*p)++;
    c = **p; (*p)++;
    if (c != 'S' && c != 'K') return 0;
    if ((i = new_node(s, c == 'S' ? RL_SPLIT : RL_STACK)) < 0) return 0;
    if (c == 'S') {
        for (k = 0; k < 7; k++) if (!rd_int(p, &v[k])) return 0;
        s->node[i].id = (int)v[0]; s->node[i].dir = (int)v[1]; s->node[i].flex = (s32)v[2]; s->node[i].size = v[3];
        s->node[i].collapsible = (int)v[4]; s->node[i].collapsed = (int)v[5];
        if (v[6] < 2 || v[6] > RL_MAXC) return 0;
        for (k = 0; k < v[6]; k++) { if (!rd_node(s, p, &s->node[i].child[k])) return 0; }
        s->node[i].nchild = (int)v[6];
    } else {
        for (k = 0; k < 7; k++) if (!rd_int(p, &v[k])) return 0;
        s->node[i].id = (int)v[0]; s->node[i].flex = (s32)v[1]; s->node[i].size = v[2];
        s->node[i].collapsible = (int)v[3]; s->node[i].collapsed = (int)v[4]; s->node[i].active = (int)v[5];
        if (v[6] < 1 || v[6] > RL_MAXT) return 0;
        for (k = 0; k < v[6]; k++) { long t; if (!rd_int(p, &t)) return 0; s->node[i].tab[k] = (int)t; }
        s->node[i].ntab = (int)v[6];
    }
    if (s->node[i].id >= s->next_id) s->next_id = s->node[i].id + 1;
    *idx = i;
    return 1;
}
int rl_read(rl_state *s, const char *in)
{
    const char *p = in;
    long nf, v[12];
    int k, j;
    rl_init(s);
    while (*p == ' ') p++;
    if (*p == 'E') p++;
    else if (!rd_node(s, &p, &s->root)) { rl_init(s); return 0; }
    while (*p == ' ') p++;
    if (*p++ != 'F' || !rd_int(&p, &nf) || nf < 0 || nf > RL_MAXF) { rl_init(s); return 0; }
    for (k = 0; k < nf; k++) {
        rl_float *f = &s->fl[k];
        for (j = 0; j < 12; j++) if (!rd_int(&p, &v[j])) { rl_init(s); return 0; }
        f->id = (int)v[0]; f->x = v[1]; f->y = v[2]; f->w = v[3]; f->h = v[4]; f->z = v[5]; f->minimized = (int)v[6]; f->maximized = (int)v[7];
        f->px = v[8]; f->py = v[9]; f->pw = v[10]; f->ph = v[11];
        if (f->id >= s->next_id) s->next_id = f->id + 1;
        if (!rd_node(s, &p, &f->stack) || s->node[f->stack].kind != RL_STACK) { rl_init(s); return 0; }
        s->nfl++;
    }
    return 1;
}

/* ---- geometry ---- */
static void lay(const rl_state *s, int i, long x, long y, long w, long h, long gap, rl_rect *out, int *n)
{
    const rl_node *nd = &s->node[i];
    long span, room, pos, fixed = 0;
    s32 fsum = 0;
    int k, row, m;
    if (*n < RL_MAXRECT) { out[*n].node = i; out[*n].x = x; out[*n].y = y; out[*n].w = w; out[*n].h = h; (*n)++; }
    if (nd->kind != RL_SPLIT) return;
    row = nd->dir == RL_ROW;
    span = row ? w : h;
    m = nd->nchild;
    for (k = 0; k < m; k++) {                            /* fixed sizes and folded children first; the flexed share the rest */
        const rl_node *c = &s->node[nd->child[k]];
        if (c->collapsed) fixed += gap;
        else if (c->size != RL_UNSET) fixed += c->size;
        else fsum += FLEX(c);
    }
    room = span - fixed - gap * (m - 1);
    if (room < 0) room = 0;
    pos = row ? x : y;
    {   s32 acc = 0;                                     /* the flexed children's edges from the running sum of their weights:
                                                            rounding never piles up on one child */
        long used = 0;
    for (k = 0; k < m; k++) {
        const rl_node *c = &s->node[nd->child[k]];
        long len;
        if (c->collapsed) len = gap;
        else if (c->size != RL_UNSET) len = c->size;
        else {
            long edge;
            acc += FLEX(c);
            edge = fsum ? (long)mulsh((s32)room, divsh(acc, fsum, 16), 16) : 0;
            if (acc >= fsum) edge = room;                /* (the last flexed child ends exactly at the room's end) */
            len = edge - used; used = edge;
        }
        if (len < 0) len = 0;
        if (row) lay(s, nd->child[k], pos, y, len, h, gap, out, n); else lay(s, nd->child[k], x, pos, w, len, gap, out, n);
        pos += len + gap;
    }
    }
}
void rl_layout(const rl_state *s, long x, long y, long w, long h, long gap, rl_rect *out, int *n)
{
    *n = 0;
    if (s->root >= 0) lay(s, s->root, x, y, w, h, gap, out, n);
}

void rl_scale(rl_state *s, long num, long den)
{
    int i;
    if (den <= 0 || num == den) return;
    for (i = 0; i < RL_MAXN; i++) if (s->node[i].kind != RL_FREE && s->node[i].size != RL_UNSET) s->node[i].size = s->node[i].size * num / den;
    for (i = 0; i < s->nfl; i++) {
        rl_float *f = &s->fl[i];
        f->x = f->x * num / den; f->y = f->y * num / den; f->w = f->w * num / den; f->h = f->h * num / den;
        f->px = f->px * num / den; f->py = f->py * num / den; f->pw = f->pw * num / den; f->ph = f->ph * num / den;
    }
}
