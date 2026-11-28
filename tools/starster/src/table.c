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

void table_reset(void) { cur = top = 0; col = 1; editing = 0; }

static int cols_x(const layout *L, int k)               /* where a column starts */
{
    static const int big[5] = { 0, 7, 13, 23, 32 }, small[5] = { 0, 4, 6, 12, 17 };
    return 4 + 8 * (L->small ? small[k] : big[k]);
}
static int rows_shown(const layout *L) { return (L->bottom - L->top - 3 * L->lh) / L->lh; }

void table_draw(gfx *g, const layout *L)
{
    int i, k, y, yh = L->top + 4, rs = rows_shown(L), right = L->px - 12, x;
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
    for (i = 0; i < rs; i++) {
        r = top + i;
        y = yh + (i + 1) * L->lh;
        if (r >= nrows) break;
        if (r == cur) g_fill(g, 0, y, right, y + L->lh - 1, C_GRID);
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
    g_line(g, right, L->top, right, L->bottom - 1, C_GRID);
    y = L->bottom - L->lh - 2;
    if (!nrows) g_text(g, 8, yh + L->lh, "No measurements. Ins adds one.", C_DIM, L->tall);
    else { sprintf(s, "row %ld of %ld", cur + 1, nrows); g_text(g, 8, y, s, C_DIM, 0); }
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

int table_key(gfx *g, int c)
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
        r = data_insert(nrows ? cur : -1, nrows ? rows[cur].kind : akind);
        if (r < 0) { strcpy(msg, "out of memory"); return 1; }
        cur = r; col = 1; begin_edit(1, 0);
        data_refresh();
        return 1;
    case K_DEL:
        if (!nrows) return 1;
        data_delete(cur);
        data_refresh();
        if (cur >= nrows && cur > 0) cur--;
        return 1;
    }
    if (!nrows) return 0;
    if (col == 0 && (c == ' ' || c == K_ENTER || c == 'p' || c == 'P' || c == 'l' || c == 'L')) {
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
