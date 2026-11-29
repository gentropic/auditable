/*
 * EDIT.C -- undo and redo (see EDIT.H). The history is a list of steps, each a
 * list of operations that know how to go both ways. Undo runs a step's
 * operations backwards; redo forwards. Positions are row and column indices:
 * the steps run in exactly the order they were made, so the indices hold.
 *
 * A cell is kept as its text and put back through cell_put -- lossless, since
 * a number is written in its column's decimals and read back in them, and a
 * date goes through ISO -- so one path serves every column type.
 */
#include <stdlib.h>
#include <string.h>
#include "edit.h"

enum { O_INS, O_DEL, O_ATT, O_LABEL, O_CELL, O_COLADD, O_COLDEL, O_COLNAME };

typedef struct {
    char type;
    long r;
    int c;
    char k0, k1;                         /* kinds: before, after (a deleted row: k0, flags in k1) */
    s32 a0, b0, a1, b1;                  /* attitudes: before, after */
    char *t0, *t1;                       /* text before, after: labels, cells, column names */
    coldef def;                          /* a column added or deleted */
    char **cells; long ncells;           /* a deleted row's cells (ncols of them), or a deleted column's (one per row) */
} op;

typedef struct { char name[40]; op *ops; int n, cap; } step;
typedef struct { step *s; int n, at, open, depth; } history;   /* s[0..at) done, s[at..n) can be redone; open: 1 a group, 2 a lone change */

static char *dup(const char *s) { char *d; if (!s) return 0; d = (char *)malloc(strlen(s) + 1); if (d) strcpy(d, s); return d; }
static char *cell_dup(const row *w, int c)                          /* a cell as text (0 when empty) */
{
    char t[24];
    if (!w->x) return 0;
    if (cols[c].type == CT_TEXT) return dup(w->x[c].s);
    cell_text(t, sizeof t, w, c);
    return t[0] ? dup(t) : 0;
}
static void cell_from(row *w, int c, const char *t) { cell_put(w, c, t ? t : ""); }

static void op_free(op *o)
{
    long i;
    free(o->t0); free(o->t1);
    if (o->cells) { for (i = 0; i < o->ncells; i++) free(o->cells[i]); free(o->cells); }
}
static void step_free(step *s) { int i; for (i = 0; i < s->n; i++) op_free(&s->ops[i]); free(s->ops); memset(s, 0, sizeof *s); }
static void hist_free(void *p)
{
    history *h = (history *)p;
    int i;
    for (i = 0; i <= h->n && i < ED_STEPS; i++) step_free(&h->s[i]);   /* (s[n] may hold an open step) */
    free(h->s); free(h);
}
static history *hist(void)
{
    history *h = (history *)data_undo;
    data_undo_free = hist_free;
    if (!h && (h = (history *)calloc(1, sizeof *h)) != 0) {
        if (!(h->s = (step *)calloc(ED_STEPS, sizeof(step)))) { free(h); return 0; }
        data_undo = h;
    }
    return h;
}
void ed_forget(void) { if (data_undo) { hist_free(data_undo); data_undo = 0; } }

static void open_step(history *h, const char *what, int how)
{
    int i;
    for (i = h->at; i < h->n; i++) step_free(&h->s[i]);            /* a new change: what could be redone is gone */
    h->n = h->at;
    if (h->n == ED_STEPS) {                                        /* full: the oldest falls off */
        step_free(&h->s[0]);
        memmove(h->s, h->s + 1, (ED_STEPS - 1) * sizeof(step));
        memset(&h->s[ED_STEPS - 1], 0, sizeof(step));
        h->n--; h->at--;
    }
    memset(&h->s[h->n], 0, sizeof(step));
    strncpy(h->s[h->n].name, what ? what : "", sizeof h->s[h->n].name - 1);
    h->open = how;
}
static void close_step(history *h)
{
    h->open = 0;
    if (h->s[h->n].n) { h->n++; h->at = h->n; }                    /* an empty step isn't one */
    data_refresh();
}
void ed_begin(const char *what)
{
    history *h = hist();
    if (!h) return;
    if (!h->depth++) open_step(h, what, 1);
}
void ed_end(void)
{
    history *h = (history *)data_undo;
    if (!h || !h->depth) return;
    if (!--h->depth) close_step(h);
}
static op *add(int type, const char *what)                         /* a new operation: in the open group, or a step of its own */
{
    history *h = hist();
    step *s;
    op *o;
    if (!h) return 0;
    if (!h->open) open_step(h, what, 2);
    s = &h->s[h->n];
    if (s->n == s->cap) {
        op *g = (op *)realloc(s->ops, (s->cap ? s->cap * 2 : 4) * sizeof(op));
        if (!g) return 0;
        s->ops = g; s->cap = s->cap ? s->cap * 2 : 4;
    }
    o = &s->ops[s->n++];
    memset(o, 0, sizeof *o);
    o->type = (char)type;
    return o;
}
static void done(void)                                             /* a lone change: its step closes now */
{
    history *h = (history *)data_undo;
    if (h && h->open == 2) close_step(h);
    changed = 1;
}

/* ---- the changes ---- */
long ed_insert(long at, int kind)
{
    long r = data_insert(at, kind);
    op *o;
    if (r < 0) return r;
    if ((o = add(O_INS, "insert row")) != 0) { o->r = r; o->k1 = (char)kind; }
    done();
    return r;
}
void ed_delete(long r)
{
    op *o;
    int c;
    if (r < 0 || r >= nrows) return;
    if ((o = add(O_DEL, "delete row")) != 0) {
        o->r = r; o->k0 = rows[r].kind; o->k1 = (char)rows[r].flags; o->a0 = rows[r].a1; o->b0 = rows[r].a2; o->t0 = dup(rows[r].label);
        if (ncols && (o->cells = (char **)calloc((size_t)ncols, sizeof(char *))) != 0) {
            o->ncells = ncols;
            for (c = 0; c < ncols; c++) o->cells[c] = cell_dup(&rows[r], c);
        }
    }
    data_delete(r);
    done();
}
void ed_attitude(long r, int kind, s32 a1, s32 a2)
{
    op *o;
    if (r < 0 || r >= nrows) return;
    if ((o = add(O_ATT, "edit attitude")) != 0) {
        o->r = r; o->k0 = rows[r].kind; o->a0 = rows[r].a1; o->b0 = rows[r].a2; o->k1 = (char)kind; o->a1 = a1; o->b1 = a2;
    }
    rows[r].kind = (char)kind;
    data_set(r, a1, a2);
    done();
}
void ed_label(long r, const char *s)
{
    op *o;
    if (r < 0 || r >= nrows) return;
    if ((o = add(O_LABEL, "edit label")) != 0) { o->r = r; o->t0 = dup(rows[r].label); o->t1 = dup(s); }
    strncpy(rows[r].label, s, LBL - 1); rows[r].label[LBL - 1] = 0;
    done();
}
int ed_cell(long r, int c, const char *text)
{
    op *o;
    char *t0;
    if (r < 0 || r >= nrows || c < 0 || c >= ncols) return 0;
    t0 = cell_dup(&rows[r], c);
    if (!cell_put(&rows[r], c, text)) { free(t0); return 0; }
    if ((o = add(O_CELL, "edit cell")) != 0) { o->r = r; o->c = c; o->t0 = t0; o->t1 = cell_dup(&rows[r], c); }
    else free(t0);
    done();
    return 1;
}
int ed_col_add(int at, const char *name, int type, int dec)
{
    op *o;
    if (at < 0 || at > ncols) at = ncols;
    if (!col_add(at, name, type, dec)) return 0;
    if ((o = add(O_COLADD, "add column")) != 0) { o->c = at; o->def = cols[at]; }
    done();
    return 1;
}
void ed_col_delete(int c)
{
    op *o;
    long i;
    if (c < 0 || c >= ncols) return;
    if ((o = add(O_COLDEL, "delete column")) != 0) {
        o->c = c; o->def = cols[c];
        if (nrows && (o->cells = (char **)calloc((size_t)nrows, sizeof(char *))) != 0) {
            o->ncells = nrows;
            for (i = 0; i < nrows; i++) o->cells[i] = cell_dup(&rows[i], c);
        }
    }
    col_delete(c);
    done();
}
void ed_col_rename(int c, const char *name)
{
    op *o;
    if (c < 0 || c >= ncols) return;
    if ((o = add(O_COLNAME, "rename column")) != 0) { o->c = c; o->t0 = dup(cols[c].name); o->t1 = dup(name); }
    strncpy(cols[c].name, name, CNAME - 1); cols[c].name[CNAME - 1] = 0;
    done();
}

/* ---- going back and forth ---- */
static void run(const op *o, int back)
{
    long i, r;
    int c;
    const char *t = back ? o->t0 : o->t1;
    switch (o->type) {
    case O_INS:
        if (back) data_delete(o->r); else data_insert(o->r - 1, o->k1);
        break;
    case O_DEL:
        if (!back) { data_delete(o->r); break; }
        if ((r = data_insert(o->r - 1, o->k0)) < 0) break;
        rows[r].flags = (unsigned char)o->k1;
        strncpy(rows[r].label, o->t0 ? o->t0 : "", LBL - 1); rows[r].label[LBL - 1] = 0;
        data_set(r, o->a0, o->b0);
        for (c = 0; c < o->ncells && c < ncols; c++) cell_from(&rows[r], c, o->cells[c]);
        break;
    case O_ATT:
        rows[o->r].kind = back ? o->k0 : o->k1;
        data_set(o->r, back ? o->a0 : o->a1, back ? o->b0 : o->b1);
        break;
    case O_LABEL:
        strncpy(rows[o->r].label, t ? t : "", LBL - 1); rows[o->r].label[LBL - 1] = 0;
        break;
    case O_CELL:
        cell_from(&rows[o->r], o->c, t);
        break;
    case O_COLADD:
        if (back) col_delete(o->c); else col_add(o->c, o->def.name, o->def.type, o->def.dec);
        break;
    case O_COLDEL:
        if (!back) { col_delete(o->c); break; }
        if (!col_add(o->c, o->def.name, o->def.type, o->def.dec)) break;
        for (i = 0; i < nrows && i < o->ncells; i++) cell_from(&rows[i], o->c, o->cells[i]);
        break;
    case O_COLNAME:
        strncpy(cols[o->c].name, t ? t : "", CNAME - 1); cols[o->c].name[CNAME - 1] = 0;
        break;
    }
}
int ed_undo(char *what)
{
    history *h = (history *)data_undo;
    step *s;
    int i;
    if (!h || h->open || !h->at) return 0;
    s = &h->s[--h->at];
    for (i = s->n - 1; i >= 0; i--) run(&s->ops[i], 1);
    if (what) strcpy(what, s->name);
    changed = 1;
    data_refresh();
    return 1;
}
int ed_redo(char *what)
{
    history *h = (history *)data_undo;
    step *s;
    int i;
    if (!h || h->open || h->at >= h->n) return 0;
    s = &h->s[h->at++];
    for (i = 0; i < s->n; i++) run(&s->ops[i], 0);
    if (what) strcpy(what, s->name);
    changed = 1;
    data_refresh();
    return 1;
}
const char *ed_undo_name(void) { history *h = (history *)data_undo; return h && h->at ? h->s[h->at - 1].name : ""; }
const char *ed_redo_name(void) { history *h = (history *)data_undo; return h && h->at < h->n ? h->s[h->at].name : ""; }
