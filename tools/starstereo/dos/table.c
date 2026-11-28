/*
 * TABLE.C -- the data as a table: walk it with the arrows, Enter to edit a
 * cell, Ins for a new row, Del to delete one. TYPE is plane or line (Space
 * turns it); a row with an attitude still empty is kept, but not plotted.
 */
#include <string.h>
#include "app.h"
#include "ui.h"

static long cur = 0, top = 0;
static int col = 1;                                      /* 0 type, 1 dip direction / trend, 2 dip / plunge, 3 label */
static int editing = 0;
static char buf[LBL + 8];
static int touched = 0;                                  /* the data changed: the panel and the plot follow -- a full redraw */

void table_reset(void) { cur = top = 0; col = 1; editing = 0; }

static int cols_x(const layout *L, int k)               /* where a column starts */
{
    static const int big[5] = { 0, 7, 13, 23, 32 }, small[5] = { 0, 4, 6, 12, 17 };
    return 4 + 8 * (L->small ? small[k] : big[k]);
}
static int rows_shown(const layout *L) { return (L->bottom - L->top - 3 * L->lh) / L->lh; }

/* one row, its band cleared first -- so a moved highlight is two rows redrawn, not the screen */
static void draw_row(gfx *g, const layout *L, long r)
{
    int k, x, y, right = L->px - 12;
    char s[40];
    y = L->top + 4 + (int)(r - top + 1) * L->lh;
    g_fill(g, 0, y, right - 1, y + L->lh - 1, r == cur ? C_GRID : C_BG);
    if (r >= nrows) return;
    sprintf(s, L->small ? "%3ld" : "%5ld", r + 1);
    g_text(g, cols_x(L, 0), y, s, data_valid(&rows[r]) ? C_DIM : C_POLE, L->tall);
    for (k = 0; k < 4; k++) {
        s[0] = 0;
        if (k == 0) strcpy(s, L->small ? (rows[r].kind ? "L" : "P") : (rows[r].kind ? "line" : "plane"));
        else if ((k == 1 || k == 2) && (k == 1 ? rows[r].a1 : rows[r].a2) != NOVAL) {     /* numbers, right-aligned */
            char v[16];
            if (L->small) fdec(v, k == 1 ? rows[r].a1 : rows[r].a2, 16, 1); else fval(v, k == 1 ? rows[r].a1 : rows[r].a2);
            sprintf(s, "%*s", L->small ? (k == 1 ? 5 : 4) : (k == 1 ? 8 : 7), v);
        }
        else if (k == 3) { strncpy(s, rows[r].label, L->small ? 8 : LBL); s[L->small ? 8 : LBL] = 0; }
        x = cols_x(L, k + 1);
        if (r == cur && k == col) {
            int wd = (k == 3 ? (L->small ? 8 : LBL) : k == 0 ? (L->small ? 1 : 5) : (L->small ? 5 : 8)) * 8 + 4;
            if (editing) {
                g_fill(g, x - 4, y, x + wd, y + L->lh - 1, C_BG);
                g_rect(g, x - 4, y, x + wd, y + L->lh - 1, C_BAR);
                g_text(g, x, y, buf, C_INK, L->tall);
                g_fill(g, x + 8 * (int)strlen(buf), y + L->lh - 3, x + 8 * (int)strlen(buf) + 7, y + L->lh - 2, C_INK);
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
    char s[40];
    int y = foot_y(L);
    g_fill(g, 0, y, L->px - 13, y + 9, C_BG);
    if (nrows) { sprintf(s, "row %ld of %ld", cur + 1, nrows); g_text(g, 8, y, s, C_DIM, 0); }
}

void table_draw(gfx *g, const layout *L)
{
    int i, yh = L->top + 4, rs = rows_shown(L), right = L->px - 12;
    long r;
    char s[40];
    long np = 0, nl = 0;
    const char *h1, *h2;
    if (cur >= nrows) cur = nrows ? nrows - 1 : 0;
    if (cur < top) top = cur;
    if (cur >= top + rs) top = cur - rs + 1;
    /* the headings say what the rows are: planes, lines, or both */
    for (r = 0; r < nrows; r++) if (rows[r].kind) nl++; else np++;
    h1 = nl && np ? "DD/TR" : nl ? (L->small ? "TREND" : " TREND") : (L->small ? "DIPDR" : "DIPDIR");
    h2 = nl && np ? (L->small ? "D/PL" : "DIP/PL") : nl ? (L->small ? "PLNG" : "PLUNGE") : (L->small ? " DIP" : "   DIP");
    g_fill(g, 0, yh, right, yh + L->lh - 1, C_GRID);
    g_text(g, cols_x(L, 0), yh, L->small ? "  #" : "    #", C_INK, L->tall);
    g_text(g, cols_x(L, 1), yh, L->small ? "T" : "TYPE", C_INK, L->tall);
    sprintf(s, L->small ? "%5s" : "%8s", h1); g_text(g, cols_x(L, 2), yh, s, C_INK, L->tall);
    sprintf(s, L->small ? "%4s" : "%7s", h2); g_text(g, cols_x(L, 3), yh, s, C_INK, L->tall);
    g_text(g, cols_x(L, 4), yh, "LABEL", C_INK, L->tall);
    for (i = 0; i < rs && top + i < nrows; i++) draw_row(g, L, top + i);
    g_line(g, right, L->top, right, L->bottom - 1, C_GRID);
    if (!nrows) g_text(g, 8, yh + L->lh, "No measurements. Ins adds one.", C_DIM, L->tall);
    draw_foot(g, L);
}

/* the quick redraw after table_key() said 2: the row the highlight left, the row it reached, the counter.
   Drawn into g (the base frame); their bands (y0..y1) returned, for the caller to send only those */
static long was_cur = 0, was_top = 0;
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
    }
    if (c) { int k = (int)strlen(buf); buf[k] = (char)c; buf[k + 1] = 0; }
}
/* the cell's new value; 0 (and a message) if it isn't one */
static int commit(void)
{
    row *w = &rows[cur];
    s32 v;
    int k;
    editing = 0;
    touched = 1;
    if (col == 3) { strncpy(w->label, buf, LBL - 1); w->label[LBL - 1] = 0; changed = 1; return 1; }
    if (!buf[0]) { if (col == 1) data_set(cur, NOVAL, w->a2); else data_set(cur, w->a1, NOVAL); data_refresh(); changed = 1; return 1; }
    k = st_parse_deg(buf, &v);
    if (!k || buf[k] || v < 0 || v > (col == 1 ? 360L << 16 : 90L << 16)) {
        sprintf(msg, "\"%s\" isn't a%s: %s", buf, col == 1 ? (w->kind ? " trend" : " dip direction") : (w->kind ? " plunge" : " dip"), col == 1 ? "0 to 360" : "0 to 90");
        return 0;
    }
    if (col == 1) data_set(cur, v, w->a2); else data_set(cur, w->a1, v);
    changed = 1;
    data_refresh();
    return 1;
}

static int table_key_(gfx *g, int c);
int table_key(gfx *g, int c)
{
    int used;
    was_cur = cur; was_top = top; touched = 0;
    used = table_key_(g, c);
    if (!used) return 0;
    if (touched || nrows == 0) return 1;
    {   layout L = lay_of(g);                            /* scrolled: by one row (3), or further (4) */
        int rs = rows_shown(&L);
        if (cur < top) top = cur;
        if (cur >= top + rs) top = cur - rs + 1;
        return top == was_top ? 2 : (top - was_top == 1 || was_top - top == 1) && (cur - was_cur == 1 || was_cur - cur == 1) ? 3 : 4;
    }
}
static int table_key_(gfx *g, int c)
{
    layout L = lay_of(g);
    int rs = rows_shown(&L), k;
    long r;
    if (editing) {
        k = (int)strlen(buf);
        if (c == K_ESC) editing = 0;
        else if (c == K_BKSP) { if (k) buf[k - 1] = 0; }
        else if (c == K_ENTER) { if (commit() && cur < nrows - 1) cur++; }
        else if (c == K_TAB || c == K_RIGHT) { if (commit() && col < 3) col++; }
        else if (c == K_UP || c == K_DOWN) { if (commit()) { if (c == K_UP && cur > 0) cur--; if (c == K_DOWN && cur < nrows - 1) cur++; } }
        else if (c >= 32 && c < 127 && c != ',' && k < (col == 3 ? LBL - 1 : 8)) { buf[k] = (char)c; buf[k + 1] = 0; }
        return 1;
    }
    switch (c) {
    case K_UP: if (cur > 0) cur--; return 1;
    case K_DOWN: if (cur < nrows - 1) cur++; return 1;
    case K_LEFT: if (col > 0) col--; return 1;
    case K_RIGHT: if (col < 3) col++; return 1;
    case K_PGUP: cur -= rs; if (cur < 0) cur = 0; return 1;
    case K_PGDN: cur += rs; if (cur > nrows - 1) cur = nrows ? nrows - 1 : 0; return 1;
    case K_HOME: col = 0; return 1;
    case K_END: col = 3; return 1;
    case K_CHOME: cur = 0; return 1;
    case K_CEND: cur = nrows ? nrows - 1 : 0; return 1;
    case K_INS:
        touched = 1;
        r = data_insert(nrows ? cur : -1, nrows ? rows[cur].kind : akind);
        if (r < 0) { strcpy(msg, "out of memory"); return 1; }
        cur = r; col = 1; begin_edit(1, 0);
        data_refresh();
        return 1;
    case K_DEL:
        touched = 1;
        if (!nrows) return 1;
        data_delete(cur);
        data_refresh();
        if (cur >= nrows && cur > 0) cur--;
        return 1;
    }
    if (!nrows) return 0;
    if (col == 0 && (c == ' ' || c == K_ENTER || c == 'p' || c == 'P' || c == 'l' || c == 'L')) {
        touched = 1;
        rows[cur].kind = (char)(c == 'p' || c == 'P' ? 0 : c == 'l' || c == 'L' ? 1 : !rows[cur].kind);
        data_set(cur, rows[cur].a1, rows[cur].a2);
        changed = 1; data_refresh();
        return 1;
    }
    if (c == K_ENTER && col > 0) { begin_edit(0, 0); return 1; }
    if (col > 0 && col < 3 && ((c >= '0' && c <= '9') || c == '.')) { begin_edit(1, c); return 1; }
    if (col == 3 && c >= 32 && c < 127 && c != ',') { begin_edit(1, c); return 1; }
    return 0;
}
