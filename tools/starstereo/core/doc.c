/*
 * DOC.C -- the document: datasets taking turns as the active one, and their
 * layers drawn bottom to top.
 */
#include <stdlib.h>
#include <string.h>
#include "doc.h"

int ndocs = 0, active = -1, nlayers = 0;
layer layers[MAXDS];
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
    if (ndocs >= MAXDS) { strcpy(msg, "a document holds 16 datasets at most"); return 0; }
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
    strncpy(ds_name[k], name, sizeof ds_name[k] - 1); ds_name[k][sizeof ds_name[k] - 1] = 0;
    memset(&L, 0, sizeof L);
    L.ds = k; L.visible = 1; L.points = 1; L.circles = -1; L.contour = 0; L.stats = nlayers == 0; L.faults = 1;
    L.pcol = next_colour(); L.gcol = nlayers == 0 ? C_GC : L.pcol;
    layers[nlayers++] = L;
}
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
}

void doc_clear(void)
{
    while (nlayers) doc_remove(nlayers - 1);
    ndocs = 0; active = -1;
    data_new();
}

void doc_detach(void)
{
    int i;
    for (i = nlayers - 1; i >= 0; i--) if (layers[i].ds != active) doc_remove(i);   /* (the others freed) */
    if (active >= 0) memset(&ds[active], 0, sizeof ds[active]);                      /* (its rows are the globals) */
    ndocs = 0; nlayers = 0; active = -1;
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

void doc_draw_layers(canvas *c)
{
    int keep = active, i, gc;
    for (i = 0; i < nlayers; i++) {
        const layer *L = &layers[i];
        if (!L->visible) continue;
        doc_select(L->ds);
        if (n && L->contour && (cdirty || cnt_method != L->contour || cnt_proj != proj)) data_count(L->contour, proj, 0, 0);
        gc = L->circles > 0 || (L->circles < 0 && nplanes && nplanes <= 60);
        net_data(c, L->contour, gc, L->gcol, L->points, L->pcol, L->pcol, L->stats);
        net_faults(c, L->faults, C_INK);
    }
    doc_select(keep);
}
