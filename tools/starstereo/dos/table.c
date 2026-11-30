/*
 * TABLE.C -- the data as a table: walk it with the arrows, Enter to edit a
 * cell, Ins for a new row, Del to delete one. TYPE is plane or line (Space
 * turns it); a row with an attitude still empty is kept, but not plotted.
 *
 * Beside the attitude and the label, the dataset's own columns (station,
 * depth, date...), scrolled sideways when they don't all fit; the first four
 * stay where they are. Every change goes through core/edit.c, so Ctrl+Z undoes
 * it; an attitude is read by core/entry.c, so "N45E 30SE", "135/30SW" and
 * "30->045" go in as a field book has them.
 */
#include <string.h>
#include "app.h"
#include "ui.h"
#include "edit.h"
#include "entry.h"

#define FIXED 4                                          /* type, dip direction / trend, dip / plunge, label */
static long cur = 0, top = 0;
static int col = 1;                                      /* 0 type, 1 dip direction / trend, 2 dip / plunge, 3 label, 4.. the dataset's own */
static int hfirst = 1;                                   /* the first column shown after TYPE (they scroll sideways) */
static int editing = 0;
static char buf[64];
static int touched = 0;                                  /* the data changed: the panel and the plot follow -- a full redraw */

void table_reset(void) { cur = top = 0; col = 1; hfirst = 1; editing = 0; }
int table_editing(void) { return editing; }

static int ncol(void) { return FIXED + ncols; }
static int cols_x(const layout *L, int k)               /* where a fixed column starts (0 the row number, 1..4 type..label) */
{
    static const int big[5] = { 0, 7, 13, 23, 32 }, small[5] = { 0, 4, 6, 12, 17 };
    return 4 + 8 * (L->small ? small[k] : big[k]);
}
static int own_w(const layout *L, int c)                 /* a column of the dataset's own: its width, characters */
{
    int t = cols[c].type;
    return L->small ? (t == CT_TEXT ? 8 : 7) : (t == CT_TEXT ? 12 : t == CT_DATE ? 10 : 9);
}
/* a column's width and the gap after it (characters): the attitude, the label, the dataset's own */
static int col_w(const layout *L, int k)
{
    if (k >= FIXED) return own_w(L, k - FIXED);
    return k == 1 ? (L->small ? 5 : 8) : k == 2 ? (L->small ? 4 : 7) : k == 3 ? (L->small ? 8 : LBL) : (L->small ? 1 : 5);
}
static int col_gap(const layout *L, int k) { return (k == 1 || k == 2) && !L->small ? 2 : 1; }
/* where column k starts: TYPE stays; the rest scroll sideways from hfirst. -1: scrolled away, or past the edge */
static int col_x(const layout *L, int k)
{
    int x = cols_x(L, 2), c;
    if (k == 0) return cols_x(L, 1);
    if (k < hfirst) return -1;
    for (c = hfirst; c < k; c++) x += 8 * (col_w(L, c) + col_gap(L, c));
    return x + 8 * col_w(L, k) <= L->px - 14 ? x : -1;
}
static int rows_shown(const layout *L) { return (L->bottom - L->top - 3 * L->lh) / L->lh; }

/* what cell (r, k) shows, right-aligned in its width when it's a number */
static void cell_show(char *s, const layout *L, long r, int k)
{
    char v[64];
    int w;
    s[0] = 0;
    if (k == 0) strcpy(s, L->small ? (rows[r].kind ? "L" : "P") : (rows[r].kind ? "line" : "plane"));
    else if ((k == 1 || k == 2) && (k == 1 ? rows[r].a1 : rows[r].a2) != NOVAL) {
        if (L->small) fdec(v, k == 1 ? rows[r].a1 : rows[r].a2, 16, 1); else fval(v, k == 1 ? rows[r].a1 : rows[r].a2);
        sprintf(s, "%*s", L->small ? (k == 1 ? 5 : 4) : (k == 1 ? 8 : 7), v);
    }
    else if (k == 3) { strncpy(s, rows[r].label, L->small ? 8 : LBL); s[L->small ? 8 : LBL] = 0; }
    else if (k >= FIXED) {
        w = own_w(L, k - FIXED);
        cell_text(v, sizeof v, &rows[r], k - FIXED);
        if (cols[k - FIXED].type != CT_TEXT) sprintf(s, "%*s", w, v);
        else { strncpy(s, v, w); s[w] = 0; }
    }
}
#define cell_w col_w
#define cell_x col_x

/* one row, its band cleared first -- so a moved highlight is two rows redrawn, not the screen */
static void draw_row(gfx *g, const layout *L, long r)
{
    int k, x, y, right = L->px - 12, wd;
    char s[64];
    y = L->top + 4 + (int)(r - top + 1) * L->lh;
    g_fill(g, 0, y, right - 1, y + L->lh - 1, r == cur ? C_GRID : C_BG);
    if (r >= nrows) return;
    sprintf(s, L->small ? "%s%2ld" : "%s%4ld", rows[r].flags & ROW_SEL ? "*" : " ", r + 1);   /* (* selected) */
    g_text(g, cols_x(L, 0), y, s, data_valid(&rows[r]) ? C_DIM : C_POLE, L->tall);
    for (k = 0; k < ncol(); k++) {
        if ((x = cell_x(L, k)) < 0) continue;
        cell_show(s, L, r, k);
        if (r == cur && k == col) {
            wd = cell_w(L, k) * 8 + 4;
            if (editing) {
                int sh = (int)strlen(buf) > cell_w(L, k) ? (int)strlen(buf) - cell_w(L, k) : 0;   /* a long entry: its end shown */
                g_fill(g, x - 4, y, x + wd, y + L->lh - 1, C_BG);
                g_rect(g, x - 4, y, x + wd, y + L->lh - 1, C_BAR);
                g_text(g, x, y, buf + sh, C_INK, L->tall);
                g_fill(g, x + 8 * (int)strlen(buf + sh), y + L->lh - 3, x + 8 * (int)strlen(buf + sh) + 7, y + L->lh - 2, C_INK);
                continue;
            }
            g_fill(g, x - 4, y, x + wd, y + L->lh - 1, C_BAR);
            g_text(g, x, y, s, C_BARTXT, L->tall);
        } else g_text(g, x, y, s, k == 0 ? (rows[r].kind ? C_LINE : C_POLE) : C_INK, L->tall);
    }
}
static int foot_y(const layout *L) { return L->bottom - L->lh - 2; }
static void draw_foot(gfx *g, const layout *L)
{
    char s[60];
    int y = foot_y(L);
    g_fill(g, 0, y, L->px - 13, y + 9, C_BG);
    if (!nrows) return;
    if (hfirst > 1 || col_x(L, ncol() - 1) < 0) sprintf(s, "row %ld of %ld   (more columns: the arrows)", cur + 1, nrows);
    else sprintf(s, "row %ld of %ld", cur + 1, nrows);
    g_text(g, 8, y, s, C_DIM, 0);
}

/* the current column into view: the dataset's own scroll sideways */
static void reveal_col(const layout *L)
{
    if (col < 1) return;
    if (col < hfirst) hfirst = col;
    while (hfirst < col && col_x(L, col) < 0) hfirst++;
}

void table_draw(gfx *g, const layout *L)
{
    int i, k, x, yh = L->top + 4, rs = rows_shown(L), right = L->px - 12;
    long r;
    char s[40];
    long np = 0, nl = 0;
    const char *h1, *h2;
    if (cur >= nrows) cur = nrows ? nrows - 1 : 0;
    if (cur < top) top = cur;
    if (cur >= top + rs) top = cur - rs + 1;
    if (col >= ncol()) col = ncol() - 1;
    reveal_col(L);
    /* the headings say what the rows are: planes, lines, or both */
    for (r = 0; r < nrows; r++) if (rows[r].kind) nl++; else np++;
    h1 = nl && np ? "DD/TR" : nl ? (L->small ? "TREND" : " TREND") : (L->small ? "DIPDR" : "DIPDIR");
    h2 = nl && np ? (L->small ? "D/PL" : "DIP/PL") : nl ? (L->small ? "PLNG" : "PLUNGE") : (L->small ? " DIP" : "   DIP");
    g_fill(g, 0, yh, right, yh + L->lh - 1, C_GRID);
    g_text(g, cols_x(L, 0), yh, L->small ? "  #" : "    #", C_INK, L->tall);
    g_text(g, cols_x(L, 1), yh, L->small ? "T" : "TYPE", C_INK, L->tall);
    if ((x = col_x(L, 1)) >= 0) { sprintf(s, L->small ? "%5s" : "%8s", h1); g_text(g, x, yh, s, C_INK, L->tall); }
    if ((x = col_x(L, 2)) >= 0) { sprintf(s, L->small ? "%4s" : "%7s", h2); g_text(g, x, yh, s, C_INK, L->tall); }
    if ((x = col_x(L, 3)) >= 0) g_text(g, x, yh, "LABEL", C_INK, L->tall);
    for (k = FIXED; k < ncol(); k++) {                   /* the dataset's own, in capitals as the rest */
        int w = own_w(L, k - FIXED), j;
        if ((x = col_x(L, k)) < 0) continue;
        for (j = 0; j < w && cols[k - FIXED].name[j]; j++) { char ch = cols[k - FIXED].name[j]; s[j] = (char)(ch >= 'a' && ch <= 'z' ? ch - 32 : ch); }
        s[j] = 0;
        if (cols[k - FIXED].type != CT_TEXT) { char t[40]; strcpy(t, s); sprintf(s, "%*s", w, t); }
        g_text(g, x, yh, s, C_INK, L->tall);
    }
    for (i = 0; i < rs && top + i < nrows; i++) draw_row(g, L, top + i);
    g_line(g, right, L->top, right, L->bottom - 1, C_GRID);
    if (!nrows) g_text(g, 8, yh + L->lh, "No measurements. Ins adds one.", C_DIM, L->tall);
    draw_foot(g, L);
}

/* the quick redraw after table_key() said 2: the row the highlight left, the row it reached, the counter.
   Drawn into g (the base frame); their bands (y0..y1) returned, for the caller to send only those */
static long was_cur = 0, was_top = 0;
static int was_hfirst = 1;
int table_quick(gfx *g, int *y0, int *y1)
{
    layout L = lay_of(g);
    int n = 0;
    long r[2];
    int k;
    r[0] = was_cur; r[1] = cur;
    for (k = 0; k < 2; k++) {
        if (k == 1 && r[1] == r[0]) break;
        if (r[k] < top || r[k] >= top + rows_shown(&L)) continue;
        draw_row(g, &L, r[k]);
        y0[n] = L.top + 4 + (int)(r[k] - top + 1) * L.lh; y1[n] = y0[n] + L.lh - 1; n++;
    }
    draw_foot(g, &L);
    y0[n] = foot_y(&L); y1[n] = y0[n] + 9; n++;
    return n;
}

/* the rows region: its first and last pixel rows, and its right edge (whole 8-pixel groups, short of the panel) */
static void region(const layout *L, int *y0, int *y1, int *x1)
{
    *y0 = L->top + 4 + L->lh;
    *y1 = *y0 + rows_shown(L) * L->lh - 1;
    *x1 = ((L->px - 12) & ~7) - 1 + 8;                  /* through the group holding the separator */
}
/* scrolled further (4): the rows region alone, redrawn into g; returned, to send just that */
void table_area(gfx *g, int *x0, int *y0, int *x1, int *y1)
{
    layout L = lay_of(g);
    int i, rs = rows_shown(&L);
    region(&L, y0, y1, x1);
    *x0 = 0;
    g_fill(g, 0, *y0, L.px - 13, *y1, C_BG);
    for (i = 0; i < rs && top + i < nrows; i++) draw_row(g, &L, top + i);
    g_line(g, L.px - 12, *y0, L.px - 12, *y1, C_GRID);
    draw_foot(g, &L);
    if (foot_y(&L) + 9 > *y1) *y1 = foot_y(&L) + 9;
}
/* scrolled by one row (3): the region of g moved by a row (dy, pixels: < 0 up), the row that came into view drawn,
   the highlight's old and new rows and the counter redrawn. Returns the bands to send after the screen moves */
int table_scroll(gfx *g, int *ry0, int *ry1, int *rx1, int *dy, int *y0, int *y1)
{
    layout L = lay_of(g);
    int y, n = 0, rs = rows_shown(&L);
    long r, k[3];
    int i;
    region(&L, ry0, ry1, rx1);
    *dy = top > was_top ? -L.lh : L.lh;
    if (*dy < 0) for (y = *ry0; y <= *ry1 + *dy; y++) memcpy(g->px + (long)y * g->w, g->px + (long)(y - *dy) * g->w, (size_t)(*rx1 + 1));
    else for (y = *ry1; y >= *ry0 + *dy; y--) memcpy(g->px + (long)y * g->w, g->px + (long)(y - *dy) * g->w, (size_t)(*rx1 + 1));
    k[0] = *dy < 0 ? top + rs - 1 : top;                 /* the row now in view */
    k[1] = was_cur; k[2] = cur;
    for (i = 0; i < 3; i++) {
        r = k[i];
        if (r < top || r >= top + rs || (i && r == k[0]) || (i == 2 && r == k[1])) continue;
        draw_row(g, &L, r);
        y0[n] = L.top + 4 + (int)(r - top + 1) * L.lh; y1[n] = y0[n] + L.lh - 1; n++;
    }
    draw_foot(g, &L);
    y0[n] = foot_y(&L); y1[n] = y0[n] + 9; n++;
    return n;
}

static void begin_edit(int fresh, int c)
{
    row *w = &rows[cur];
    editing = 1;
    buf[0] = 0;
    if (!fresh) {
        if (col == 1 && w->a1 != NOVAL) fval(buf, w->a1);
        else if (col == 2 && w->a2 != NOVAL) fval(buf, w->a2);
        else if (col == 3) strcpy(buf, w->label);
        else if (col >= FIXED) cell_text(buf, sizeof buf, w, col - FIXED);
    }
    if (c) { int k = (int)strlen(buf); buf[k] = (char)c; buf[k + 1] = 0; }
}
/* the cell's new value; 0 (and a message) if it isn't one. The dip direction (or dip) cell takes a whole attitude
   too: "N45E 30SE", "135/30SW", "30->045" set both numbers, and the type when they say it */
static int commit(void)
{
    row *w = &rows[cur];
    s32 v, a, b;
    int k, kind;
    editing = 0;
    touched = 1;
    if (col == 3) { ed_label(cur, buf); return 1; }
    if (col >= FIXED) {
        if (ed_cell(cur, col - FIXED, buf)) return 1;
        sprintf(msg, "\"%s\" isn't %s", buf, cols[col - FIXED].type == CT_DATE ? "a date (2007-03-14, 14/03/2007)" : "a number");
        return 0;
    }
    if (!buf[0]) { ed_attitude(cur, w->kind, col == 1 ? NOVAL : w->a1, col == 2 ? NOVAL : w->a2); return 1; }
    if (att_parse(buf, CONV_DIPDIR, w->kind, &kind, &a, &b)) { ed_attitude(cur, kind, a, b); return 1; }
    k = st_parse_deg(buf, &v);
    if (!k || buf[k] || v < 0 || v > (col == 1 ? 360L << 16 : 90L << 16)) {
        sprintf(msg, "\"%s\" isn't a%s: %s", buf, col == 1 ? (w->kind ? " trend" : " dip direction") : (w->kind ? " plunge" : " dip"),
                col == 1 ? "0 to 360, or a whole attitude (N45E 30SE)" : "0 to 90");
        return 0;
    }
    ed_attitude(cur, w->kind, col == 1 ? v : w->a1, col == 2 ? v : w->a2);
    return 1;
}

static int table_key_(gfx *g, int c);
int table_key(gfx *g, int c)
{
    int used;
    was_cur = cur; was_top = top; was_hfirst = hfirst; touched = 0;
    used = table_key_(g, c);
    if (!used) return 0;
    {   layout L = lay_of(g);
        int rs = rows_shown(&L);
        reveal_col(&L);
        if (touched || nrows == 0 || hfirst != was_hfirst) return 1;   /* (sideways: the whole table) */
        if (cur < top) top = cur;                        /* scrolled: by one row (3), or further (4) */
        if (cur >= top + rs) top = cur - rs + 1;
        return top == was_top ? 2 : (top - was_top == 1 || was_top - top == 1) && (cur - was_cur == 1 || was_cur - cur == 1) ? 3 : 4;
    }
}
static int table_key_(gfx *g, int c)
{
    layout L = lay_of(g);
    int rs = rows_shown(&L), k, last = ncol() - 1;
    long r;
    if (editing) {
        k = (int)strlen(buf);
        if (c == K_ESC) editing = 0;
        else if (c == K_BKSP) { if (k) buf[k - 1] = 0; }
        else if (c == K_ENTER) { if (commit() && cur < nrows - 1) cur++; }
        else if (c == K_TAB || c == K_RIGHT) { if (commit() && col < last) col++; }
        else if (c == K_UP || c == K_DOWN) { if (commit()) { if (c == K_UP && cur > 0) cur--; if (c == K_DOWN && cur < nrows - 1) cur++; } }
        else if (c >= 32 && c < 127 && k < (int)sizeof buf - 1 && (col != 3 || k < LBL - 1)) { buf[k] = (char)c; buf[k + 1] = 0; }
        return 1;
    }
    switch (c) {
    case K_UP: if (cur > 0) cur--; return 1;
    case K_DOWN: if (cur < nrows - 1) cur++; return 1;
    case K_LEFT: if (col > 0) col--; return 1;
    case K_RIGHT: if (col < last) col++; return 1;
    case K_PGUP: cur -= rs; if (cur < 0) cur = 0; return 1;
    case K_PGDN: cur += rs; if (cur > nrows - 1) cur = nrows ? nrows - 1 : 0; return 1;
    case K_HOME: col = 0; return 1;
    case K_END: col = last; return 1;
    case K_CHOME: cur = 0; return 1;
    case K_CEND: cur = nrows ? nrows - 1 : 0; return 1;
    case K_INS:
        touched = 1;
        r = ed_insert(nrows ? cur : -1, nrows ? rows[cur].kind : akind);
        if (r < 0) { strcpy(msg, "out of memory"); return 1; }
        cur = r; col = 1; begin_edit(1, 0);
        return 1;
    case K_DEL:
        touched = 1;
        if (!nrows) return 1;
        ed_delete(cur);
        if (cur >= nrows && cur > 0) cur--;
        return 1;
    }
    if (!nrows) return 0;
    if (col == 0 && (c == ' ' || c == K_ENTER || c == 'p' || c == 'P' || c == 'l' || c == 'L')) {
        touched = 1;
        ed_attitude(cur, c == 'p' || c == 'P' ? 0 : c == 'l' || c == 'L' ? 1 : !rows[cur].kind, rows[cur].a1, rows[cur].a2);
        return 1;
    }
    if (c == K_ENTER && col > 0) { begin_edit(0, 0); return 1; }
    if ((col == 1 || col == 2) && ((c >= '0' && c <= '9') || c == '.' || c == 'N' || c == 'S' || c == 'n' || c == 's')) { begin_edit(1, c); return 1; }
    if (col >= 3 && c >= 32 && c < 127) { begin_edit(1, c); return 1; }
    return 0;
}
