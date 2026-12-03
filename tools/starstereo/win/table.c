/*
 * TABLE.C -- the table: the active dataset's rows, edited in place.
 *
 * A grid drawn here (Windows 3.1 has no grid control to lend): a header, the
 * row numbers frozen at the left, the cells, and a last line for a new row.
 * A cell is edited in an EDIT control laid over it. Every change goes through
 * core/edit.c, so it can be undone; an attitude is read by core/entry.c, so
 * "N45E 30SE" and "30->045" go in as they are written in a notebook.
 *
 * Columns: the type, dip direction (or trend), dip (or plunge), the label, then
 * the dataset's own (station, depth, date...).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "data.h"
#include "net.h"
#include "edit.h"
#include "entry.h"
#include "resource.h"

HWND tablewin = 0;
static HWND editor = 0;                  /* the EDIT over the cell being edited */
static WNDPROC editor_old;
static long crow = 0, top = 0;           /* the current row, the first one shown */
static int ccol = 0, left = 0;           /* the current column, the first data column shown */
static long erow;                        /* the cell being edited */
static int ecol, committing;
static long arow = -1;                   /* a range of cells: from this corner (the anchor) to the current cell; -1: none */
static int acol, dragging;

/* the cells a copy, a paste or Del acts on: the range, or the current cell alone. 1 if it is more than one cell */
static int range(long *r0, int *c0, long *r1, int *c1)
{
    if (arow < 0) { *r0 = *r1 = crow; *c0 = *c1 = ccol; return 0; }
    *r0 = arow < crow ? arow : crow; *r1 = arow < crow ? crow : arow;
    *c0 = acol < ccol ? acol : ccol; *c1 = acol < ccol ? ccol : acol;
    return *r0 != *r1 || *c0 != *c1;
}
static int in_range(long r, int c)
{
    long r0, r1;
    int c0, c1;
    return range(&r0, &c0, &r1, &c1) && r >= r0 && r <= r1 && c >= c0 && c <= c1;
}
static HFONT font, bold;
static int fh = 14;                      /* the font's height */

#define ROW_H  (fh + 5)
#define HDR_H  (fh + 8)
#define NUM_W  DPX(48)                   /* the row numbers */
#define FIXED  4                         /* type, dip direction, dip, label */

static int ncol(void) { return FIXED + ncols; }
static long nline(void) { return nrows + 1; }          /* the rows, and the line for a new one */
static int col_w(int c)
{
    if (c == 0) return DPX(52);
    if (c == 1) return DPX(78);
    if (c == 2) return DPX(64);
    if (c == 3) return DPX(110);
    switch (cols[c - FIXED].type) { case CT_NUM: return DPX(84); case CT_DATE: return DPX(92); default: return DPX(120); }
}
static const char *col_name(int c)
{
    static const char *const P[FIXED] = { "Type", "Dip dir", "Dip", "Label" }, *const L[FIXED] = { "Type", "Trend", "Plunge", "Label" };
    if (c < FIXED) return (akind ? L : P)[c];
    return ui_copy(cols[c - FIXED].name);                /* (a name in UTF-8: the screen's code page) */
}
static int col_right(int c) { return c == 1 || c == 2 || (c >= FIXED && cols[c - FIXED].type != CT_TEXT); }   /* numbers right-aligned */

/* what a cell shows (and an edit starts from) */
static void cell_show(char *s, int size, long r, int c)
{
    s[0] = 0;
    if (r < 0 || r >= nrows) return;
    switch (c) {
    case 0: strcpy(s, rows[r].kind ? "line" : "plane"); break;
    case 1: if (rows[r].a1 != NOVAL) fval(s, rows[r].a1); break;
    case 2: if (rows[r].a2 != NOVAL) fval(s, rows[r].a2); break;
    case 3: strncpy(s, rows[r].label, size - 1); s[size - 1] = 0; break;
    default: cell_text(s, size, &rows[r], c - FIXED); break;
    }
}

/* ---- where things are ---- */
static int rows_shown(void)
{
    RECT rc;
    int k;
    GetClientRect(tablewin, &rc);
    k = (rc.bottom - HDR_H) / ROW_H;
    return k > 0 ? k : 1;
}
static int col_x(int c)                  /* a data column's left edge, or -1 if scrolled away to the left */
{
    int x = NUM_W, k;
    if (c < left) return -1;
    for (k = left; k < c; k++) x += col_w(k);
    return x;
}
static void cell_rect(long r, int c, RECT *b)
{
    b->left = col_x(c); b->right = b->left + col_w(c);
    b->top = HDR_H + (int)(r - top) * ROW_H; b->bottom = b->top + ROW_H;
}
/* the scroll bars: each only when there is something to scroll (a range of 0 hides it) */
static void scrollbars(void)
{
    RECT rc;
    long last = nline() - rows_shown();
    int c, w = NUM_W;
    GetClientRect(tablewin, &rc);
    for (c = 0; c < ncol(); c++) w += col_w(c);
    if (w <= rc.right) left = 0;
    if (last <= 0) top = 0;
    SetScrollRange(tablewin, SB_VERT, 0, (int)(last > 0 ? (last < 32000 ? last : 32000) : 0), FALSE);
    SetScrollPos(tablewin, SB_VERT, (int)(top < 32000 ? top : 32000), TRUE);
    SetScrollRange(tablewin, SB_HORZ, 0, w <= rc.right ? 0 : ncol() - 1, FALSE);
    SetScrollPos(tablewin, SB_HORZ, left, TRUE);
}
/* the current cell into view */
static void reveal(void)
{
    RECT rc;
    int shown = rows_shown();
    if (crow >= nline()) crow = nline() - 1;
    if (crow < 0) crow = 0;
    if (ccol >= ncol()) ccol = ncol() - 1;
    if (ccol < 0) ccol = 0;
    if (crow < top) top = crow;
    if (crow >= top + shown) top = crow - shown + 1;
    if (ccol < left) left = ccol;
    GetClientRect(tablewin, &rc);
    while (left < ccol && col_x(ccol) + col_w(ccol) > rc.right) left++;
    scrollbars();
    InvalidateRect(tablewin, NULL, FALSE);
}

/* ---- the picture ---- */
static void bevel(HDC dc, RECT *b)
{
    int hc = app_high_contrast();                        /* (high contrast: the system's edges, not 1993's greys) */
    HPEN lt = CreatePen(PS_SOLID, 0, hc ? GetSysColor(COLOR_BTNHIGHLIGHT) : RGB(255, 255, 255));
    HPEN dk = CreatePen(PS_SOLID, 0, hc ? GetSysColor(COLOR_BTNSHADOW) : RGB(128, 128, 128)), old;
    old = (HPEN)SelectObject(dc, lt);
    MoveToEx(dc, b->left, b->bottom - 1, NULL); LineTo(dc, b->left, b->top); LineTo(dc, b->right - 1, b->top);
    SelectObject(dc, dk);
    LineTo(dc, b->right - 1, b->bottom - 1); LineTo(dc, b->left, b->bottom - 1);
    SelectObject(dc, old); DeleteObject(lt); DeleteObject(dk);
}
static void paint(HDC dc, const RECT *all)
{
    const COLORREF *pal = app_palette(dc);
    int hc = app_high_contrast();                        /* high contrast: every colour the system's (a selected row and
                                                            a range as the highlight, which its text is set against) */
    COLORREF ink = hc ? GetSysColor(COLOR_WINDOWTEXT) : RGB(0, 0, 0), hink = hc ? GetSysColor(COLOR_BTNTEXT) : RGB(0, 0, 0);
    HBRUSH white = CreateSolidBrush(hc ? GetSysColor(COLOR_WINDOW) : RGB(255, 255, 255));
    HBRUSH face = CreateSolidBrush(hc ? GetSysColor(COLOR_BTNFACE) : RGB(192, 192, 192));
    int vga16 = GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES) <= 4;   /* (a pale yellow would dither there) */
    HBRUSH selb = CreateSolidBrush(hc ? GetSysColor(COLOR_HIGHLIGHT) : vga16 ? RGB(255, 255, 0) : RGB(255, 248, 200));
    HBRUSH hi = CreateSolidBrush(GetSysColor(COLOR_HIGHLIGHT));
    HBRUSH rng = CreateSolidBrush(hc ? GetSysColor(COLOR_HIGHLIGHT) : vga16 ? RGB(0, 255, 255) : RGB(204, 226, 255));   /* (a range of cells: pale blue) */
    HPEN grid = CreatePen(PS_SOLID, 0, hc ? GetSysColor(COLOR_GRAYTEXT) : RGB(192, 192, 192)), oldp;
    HFONT oldf;
    RECT b;
    char t[256];
    long r;
    int c, x, shown = rows_shown() + 1;
    FillRect(dc, all, white);
    oldf = (HFONT)SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    /* the header */
    b.left = 0; b.top = 0; b.right = all->right; b.bottom = HDR_H;
    FillRect(dc, &b, face);
    SelectObject(dc, bold);
    for (c = left, x = NUM_W; c < ncol() && x < all->right; x += col_w(c), c++) {
        b.left = x; b.right = x + col_w(c); b.top = 0; b.bottom = HDR_H;
        bevel(dc, &b);
        b.left += 4; b.right -= 4;
        SetTextColor(dc, hink);
        DrawText(dc, col_name(c), -1, &b, (col_right(c) ? DT_RIGHT : DT_LEFT) | DT_VCENTER | DT_SINGLELINE);
    }
    b.left = 0; b.right = NUM_W; b.top = 0; b.bottom = HDR_H; bevel(dc, &b);
    /* the rows */
    oldp = (HPEN)SelectObject(dc, grid);
    for (r = top; r < top + shown && r < nline(); r++) {
        int y = HDR_H + (int)(r - top) * ROW_H, valid = r < nrows && data_valid(&rows[r]);
        /* the row number, frozen at the left */
        b.left = 0; b.right = NUM_W; b.top = y; b.bottom = y + ROW_H;
        FillRect(dc, &b, face); bevel(dc, &b);
        SelectObject(dc, font);
        if (r < nrows) sprintf(t, "%ld", r + 1); else strcpy(t, "*");
        b.right -= 5;
        SetTextColor(dc, r < nrows && !valid ? pal[C_POLE] : hink);
        DrawText(dc, t, -1, &b, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        for (c = left, x = NUM_W; c < ncol() && x < all->right; x += col_w(c), c++) {
            b.left = x; b.right = x + col_w(c); b.top = y; b.bottom = y + ROW_H;
            if (r < nrows && (rows[r].flags & ROW_SEL)) FillRect(dc, &b, selb);
            if (in_range(r, c)) FillRect(dc, &b, rng);
            if (r == crow && c == ccol && GetFocus() == tablewin) FillRect(dc, &b, hi);
            MoveToEx(dc, b.right - 1, b.top, NULL); LineTo(dc, b.right - 1, b.bottom - 1); LineTo(dc, b.left - 1, b.bottom - 1);
            cell_show(t, sizeof t, r, c);
            if (!t[0]) continue;
            ui_text(t);
            SetTextColor(dc, (r == crow && c == ccol && GetFocus() == tablewin) || (hc && ((r < nrows && (rows[r].flags & ROW_SEL)) || in_range(r, c)))
                           ? GetSysColor(COLOR_HIGHLIGHTTEXT) : c == 0 ? pal[rows[r].kind ? C_LINE : C_POLE] : ink);
            b.left += 4; b.right -= 5;
            DrawText(dc, t, -1, &b, (col_right(c) ? DT_RIGHT : DT_LEFT) | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        if (r == crow && GetFocus() != tablewin && !editor) {          /* the current cell, unfocused: a frame */
            cell_rect(r, ccol, &b);
            if (b.left >= 0) { HBRUSH fr = CreateSolidBrush(ink); FrameRect(dc, &b, fr); DeleteObject(fr); }
        }
    }
    SelectObject(dc, oldp); SelectObject(dc, oldf);
    DeleteObject(white); DeleteObject(face); DeleteObject(selb); DeleteObject(hi); DeleteObject(rng); DeleteObject(grid);
}

/* ---- typing into a cell ---- */
/* what was typed, into row r, column c (r == nrows: a new row). 0: it didn't fit (the edit stays open). put_quiet:
   no beep, no status -- why kept in put_why (a paste says it once, for all of them) */
static int put_quiet;
static char put_why[80];
static int put(long r, int c, const char *text)
{
    int kind = r < nrows ? rows[r].kind : akind, k;
    s32 a, b;
    char why[80];
    while (*text == ' ') text++;
    if (r >= nrows) {                                    /* the new-row line: a row only when something is typed */
        if (!*text) return 1;
        ed_begin("new row");
        r = ed_insert(nrows - 1, kind);
        if (r < 0) { ed_end(); app_status("out of memory"); return 0; }
        if (!put(r, c, text)) { ed_end(); ed_undo(0); return 0; }
        ed_end();
        return 1;
    }
    why[0] = 0;
    switch (c) {
    case 0:
        if (lower_eq(text, "p") || lower_eq(text, "plane")) k = 0;
        else if (lower_eq(text, "l") || lower_eq(text, "line")) k = 1;
        else { strcpy(why, "the type is plane or line (p, l)"); break; }
        if (k != kind) ed_attitude(r, k, rows[r].a1, rows[r].a2);
        return 1;
    case 1: case 2:
        if (!*text) { ed_attitude(r, kind, c == 1 ? NOVAL : rows[r].a1, c == 2 ? NOVAL : rows[r].a2); return 1; }
        if (att_parse(text, CONV_DIPDIR, kind, &k, &a, &b)) { ed_attitude(r, k, a, b); return 1; }    /* a whole attitude */
        if (!st_parse_deg(text, &a) || text[st_parse_deg(text, &a)] || a < 0 || a > (c == 1 ? (360L << 16) : (90L << 16))) {
            strcpy(why, c == 1 ? "a direction is 0 to 360 (or type a whole attitude: 135/30SW, N45E 30SE, 30->045)" : "a dip is 0 to 90");
            break;
        }
        ed_attitude(r, kind, c == 1 ? a : rows[r].a1, c == 2 ? a : rows[r].a2);
        return 1;
    case 3: ed_label(r, text); return 1;
    default:
        if (ed_cell(r, c - FIXED, text)) return 1;
        strcpy(why, cols[c - FIXED].type == CT_DATE ? "not a date (2007-03-14, 14/03/2007)" : "not a number in this column");
        break;
    }
    if (put_quiet) { strcpy(put_why, why); return 0; }
    MessageBeep(0);
    app_status(why);
    return 0;
}
static void edit_end(int keep)
{
    char t[256];
    HWND e = editor;
    if (!e || committing) return;
    committing = 1;
    if (keep) {
        GetWindowText(e, t, sizeof t);
        if (!put(erow, ecol, t)) { committing = 0; SetFocus(e); return; }
        sprintf(t, "%s: %ld planes, %ld lines", app_dataset_name(), nplanes, nlines);   /* (the complaint, if any, gone) */
        app_status(t);
    }
    editor = 0;
    DestroyWindow(e);
    committing = 0;
    SetFocus(tablewin);
    app_refresh();
}
static void move(long dr, int dc);
static LRESULT CALLBACK EditProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_KEYDOWN) {
        int shift = GetKeyState(VK_SHIFT) < 0;
        switch (wp) {
        case VK_RETURN: edit_end(1); if (!editor) move(1, 0); return 0;
        case VK_ESCAPE: edit_end(0); return 0;
        case VK_TAB: edit_end(1); if (!editor) move(0, shift ? -1 : 1); return 0;
        case VK_UP: case VK_DOWN: edit_end(1); if (!editor) move(wp == VK_UP ? -1 : 1, 0); return 0;
        }
    }
    if (m == WM_CHAR && (wp == '\r' || wp == '\t' || wp == 27)) return 0;          /* (no beep) */
    if (m == WM_KILLFOCUS && !committing) { LRESULT r = CallWindowProc(editor_old, w, m, wp, lp); edit_end(1); return r; }
    return CallWindowProc(editor_old, w, m, wp, lp);
}
static unsigned hi_half;                                 /* (NT: a surrogate pair's first half, typed: the second to come) */
/* start editing the current cell, from its text or (typed over) from one character */
static void edit_begin(int ch)
{
    RECT b;
    char t[256];
    if (editor) return;
    reveal();
    UpdateWindow(tablewin);
    cell_rect(crow, ccol, &b);
    if (b.left < 0) return;
    if (ch && wide_on()) {                               /* (NT: a UTF-16 unit, a pair's second half after its first) */
        wchar_t w[2];
        int k = 0;
        if (ch >= 0xDC00 && ch < 0xE000 && hi_half) w[k++] = (wchar_t)hi_half;
        w[k++] = (wchar_t)ch;
        uni_from_w(w, k, t, sizeof t);
    } else if (ch) { t[0] = (char)ch; t[1] = 0; } else cell_show(t, sizeof t, crow, ccol);
    hi_half = 0;
    erow = crow; ecol = ccol;
    editor = CreateWindow("EDIT", t, WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL | (col_right(ccol) && !ch ? ES_RIGHT : 0),
                          b.left, b.top, b.right - b.left, b.bottom - b.top + 1, tablewin, (HMENU)1, hinst, NULL);
    if (!editor) return;
    SendMessage(editor, WM_SETFONT, (WPARAM)font, 0);
    editor_old = (WNDPROC)SetWindowLong(editor, GWL_WNDPROC, (LONG)EditProc);
    SetFocus(editor);
    {   int u = ch ? uni_units(t, -1) : 0;                /* (after the character typed: its units, NT counting) */
        SendMessage(editor, EM_SETSEL, (WPARAM)u, ch ? (LPARAM)u : -1); }
}
HWND table_editor(void) { return editor; }

/* ---- moving, and what the keys do ---- */
static void move(long dr, int dc)
{
    crow += dr; ccol += dc;
    if (ccol >= ncol()) { if (crow < nline() - 1) { ccol = 0; crow++; } else ccol = ncol() - 1; }
    if (ccol < 0) { if (crow > 0) { ccol = ncol() - 1; crow--; } else ccol = 0; }
    reveal();
}
static long n_selected(void);
/* a move: with Shift, the range grown from where it started (or from here) to the new cell; without, no range */
static void go(long dr, int dc, int extend)
{
    if (!extend) { if (arow >= 0) { arow = -1; InvalidateRect(tablewin, NULL, FALSE); } move(dr, dc); return; }
    if (arow < 0) { arow = crow; acol = ccol; }
    crow += dr; ccol += dc;                              /* (no wrapping round the ends of a row, as Tab does) */
    if (crow > nrows - 1) crow = nrows - 1;
    if (crow < 0) crow = 0;
    if (ccol > ncol() - 1) ccol = ncol() - 1;
    if (ccol < 0) ccol = 0;
    reveal();
}

/* ---- the clipboard: tab-separated text, a line a row -- what a spreadsheet puts there and takes. Numbers with the
   decimal mark Windows uses ([intl] sDecimal: 3.1 on), both ways; text as Unicode where Windows has it (NT on), and
   in the code page for everyone ---- */
static char dec_mark(void)
{
    char d[4];
    if (GetEnvironmentVariable("STAR93_DECIMAL", d, sizeof d) > 0 && d[0]) return d[0];   /* (STAR93_DECIMAL=,: a test's
                                                                                       Brazilian Windows, this one untouched) */
    GetProfileString("intl", "sDecimal", ".", d, sizeof d);
    return d[0] ? d[0] : '.';
}
static int col_number(int c) { return c == 1 || c == 2 || (c >= FIXED && cols[c - FIXED].type == CT_NUM); }
/* the clipboard opened -- one program has it at a time, so another may hold it a moment: tried for half a second */
static int clip_open(HWND w)
{
    int k;
    for (k = 0; k < 25; k++) { if (OpenClipboard(w)) return 1; Sleep(20); }
    return 0;
}
static void clip_put(const char *text)                    /* text (LF ends a line) on the clipboard */
{
    size_t n = strlen(text), i, k;
    HGLOBAL g, gw = 0;
    char *p;
    if (!(g = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, (DWORD)(2 * n + 1)))) { app_status("couldn't copy: no room"); return; }
    p = (char *)GlobalLock(g);
    for (i = k = 0; i < n; i++) { if (text[i] == '\n') p[k++] = '\r'; p[k++] = text[i]; }   /* (the clipboard's lines end CR LF) */
    p[k] = 0;
    if (wide_on() && (gw = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, (DWORD)((k + 1) * sizeof(wchar_t)))) != 0) {
        wchar_t *w = (wchar_t *)GlobalLock(gw);
        ui_to_wide(p, w, (int)k + 1);
        GlobalUnlock(gw);
    }
    ui_codepage(p);                                      /* (the code page's, for the plain text: CF_TEXT is 8-bit on NT too) */
    GlobalUnlock(g);
    if (!clip_open(tablewin)) { GlobalFree(g); if (gw) GlobalFree(gw); app_status("couldn't copy: another program has the clipboard"); return; }
    EmptyClipboard();
    SetClipboardData(CF_TEXT, g);
    if (gw) SetClipboardData(CF_UNICODETEXT, gw);
    CloseClipboard();
}
char *clip_text(void)
{
    char *out = 0, *o;
    const char *q;
    HGLOBAL g;
    if (!clip_open(tablewin ? tablewin : frame)) return 0;
    if (wide_on() && (g = GetClipboardData(CF_UNICODETEXT)) != 0) {
        const wchar_t *w = (const wchar_t *)GlobalLock(g);
        size_t n = 0;
        if (w) { while (w[n]) n++; if ((out = (char *)malloc(4 * n + 1)) != 0) ui_from_wide(w, out, (int)(4 * n + 1)); GlobalUnlock(g); }
    } else if ((g = GetClipboardData(CF_TEXT)) != 0) {
        const char *t = (const char *)GlobalLock(g);
        if (t) { if ((out = (char *)malloc(strlen(t) + 1)) != 0) strcpy(out, t); GlobalUnlock(g); }
    }
    CloseClipboard();
    if (out) { for (q = o = out; *q; q++) if (*q != '\r') *o++ = *q; *o = 0; }
    return out;
}
void table_copy(int whole)
{
    long r0, r1, r, n = 0, size = 4096;
    int c0, c1, c;
    char t[256], *buf, mark = dec_mark();
    FILE *f;
    if (whole || (arow < 0 && n_selected())) {           /* rows, with the header: the table as a spreadsheet wants it */
        long k = 0, w;
        if (!(f = tmpfile())) { app_status("couldn't copy: no room"); return; }
        w = data_write_as(f, '\t', mark, !whole && n_selected() > 0);
        size = ftell(f); rewind(f);
        if ((buf = (char *)malloc((size_t)size + 1)) != 0) { k = (long)fread(buf, 1, (size_t)size, f); buf[k] = 0; clip_put(buf); free(buf); }
        fclose(f);
        sprintf(t, "%ld %s on the clipboard, tab-separated: they paste into a spreadsheet", w, whole || !n_selected() ? (w == 1 ? "row" : "rows") : (w == 1 ? "selected row" : "selected rows"));
        app_status(t);
        return;
    }
    range(&r0, &c0, &r1, &c1);                           /* the range, or the current cell: just those cells */
    if (r1 > nrows - 1) r1 = nrows - 1;
    if (r1 < r0) { app_status("nothing to copy: the line for a new row is empty"); return; }
    size = (r1 - r0 + 1) * (long)(c1 - c0 + 1) * 64 + 16;
    if (!(buf = (char *)malloc((size_t)size))) { app_status("couldn't copy: no room"); return; }
    buf[0] = 0;
    for (r = r0; r <= r1; r++) {
        char *e = buf + strlen(buf);
        for (c = c0; c <= c1; c++) {
            char *d;
            cell_show(t, 60, r, c);
            if (col_number(c) && mark != '.' && (d = strchr(t, '.')) != 0) *d = mark;
            e += sprintf(e, "%s%s", c > c0 ? "\t" : "", t);
            n++;
        }
        strcat(e, "\n");
    }
    clip_put(buf);
    free(buf);
    sprintf(t, n == 1 ? "the cell on the clipboard" : "%ld cells (%ld by %d) on the clipboard, tab-separated", n, r1 - r0 + 1, c1 - c0 + 1);
    app_status(t);
}
/* the clipboard's text into the cells from the range's corner (or the current cell) down and across, rows added as it
   needs them; one value and a range: the range filled with it. One step to undo */
void table_paste(void)
{
    char *text = clip_text(), *line, *nl, val[100], msg[320], first[90], mark = dec_mark();
    long r0, r1, r, nput = 0, bad = 0, wide = 0, nl_count = 0;
    int c0, c1, c, cmax = 0, single, last = 0;
    if (!text || !*text) { free(text); app_status("the clipboard has no text to paste"); return; }
    if (editor) edit_end(1);
    range(&r0, &c0, &r1, &c1);
    nl = strchr(text, '\n');
    single = !strchr(text, '\t') && (!nl || !nl[1]);     /* one value: it fills the range (or the cell) */
    if (nl && !nl[1]) *nl = 0;                           /* (a last line's end: not a row of its own) */
    first[0] = 0;
    ed_begin("paste");
    put_quiet = 1;
    for (line = text, r = r0; !last; r++) {
        char *v, *tab;
        if (single) { if (r > r1) break; }
        else {
            if (r > r0) { if (!line) break; }
            nl = strchr(line, '\n');
            if (nl) *nl = 0; else last = 1;
        }
        while (r >= nrows) if (ed_insert(nrows - 1, akind) < 0) break;   /* (rows added as the paste needs them) */
        if (r >= nrows) break;
        for (v = line, c = c0; ; c++) {
            tab = single ? 0 : strchr(v, '\t');
            if (tab) *tab = 0;
            if (c >= ncol()) wide++;
            else {
                char *d;
                strncpy(val, v, sizeof val - 1); val[sizeof val - 1] = 0;
                if (col_number(c) && mark != '.' && (d = strchr(val, mark)) != 0 && !strchr(val, '.')) *d = '.';   /* (35,5 -> 35.5) */
                if (put(r, c, val)) nput++;
                else if (!bad++) sprintf(first, "row %ld, %s: %.50s", r + 1, col_name(c), put_why);
            }
            if (single) { if (c >= c1) break; continue; }
            if (!tab) break;
            v = tab + 1;
        }
        if (c > cmax) cmax = c;
        nl_count++;
        if (!single) line = nl ? nl + 1 : 0;
    }
    put_quiet = 0;
    ed_end();
    free(text);
    if (!single && nl_count > 0) { arow = r0; acol = c0; crow = r0 + nl_count - 1; ccol = cmax < ncol() ? cmax : ncol() - 1; }   /* (what was pasted: the range now) */
    app_refresh();
    sprintf(msg, "%ld value%s pasted", nput, nput == 1 ? "" : "s");
    if (wide) sprintf(msg + strlen(msg), "; %ld past the last column, left out", wide);
    if (bad) { sprintf(msg + strlen(msg), "; %ld refused (%s)", bad, first); MessageBeep(0); }
    app_status(msg);
}

/* the rows the next row command acts on: the selected ones, or else the current one */
static long n_selected(void) { long i, k = 0; for (i = 0; i < nrows; i++) if (rows[i].flags & ROW_SEL) k++; return k; }
static void delete_rows(void)
{
    long i, k = n_selected();
    char what[40];
    if (!nrows || (!k && crow >= nrows)) return;
    if (k > 1) {
        sprintf(what, "delete %ld rows", k);
        ed_begin(what);
        for (i = nrows - 1; i >= 0; i--) if (rows[i].flags & ROW_SEL) ed_delete(i);
        ed_end();
    } else if (k == 1) { for (i = 0; i < nrows; i++) if (rows[i].flags & ROW_SEL) { ed_delete(i); break; } }
    else ed_delete(crow);
    app_refresh();
}
static void insert_row(void)
{
    long r = ed_insert(crow < nrows ? crow - 1 : nrows - 1, crow < nrows ? rows[crow].kind : akind);
    if (r >= 0) crow = r;
    app_refresh();
}
static void toggle_sel(long r)
{
    if (r < 0 || r >= nrows) return;
    rows[r].flags ^= ROW_SEL;
    InvalidateRect(tablewin, NULL, FALSE);
}

/* ---- the column dialog: add one, or rename one ---- */
static int dlg_rename = -1;
static BOOL CALLBACK ColDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char name[CNAME], t[8];
    int type, dec;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        SendDlgItemMessage(d, IDC_CTYPE, CB_ADDSTRING, 0, (LPARAM)"Text");
        SendDlgItemMessage(d, IDC_CTYPE, CB_ADDSTRING, 0, (LPARAM)"Number");
        SendDlgItemMessage(d, IDC_CTYPE, CB_ADDSTRING, 0, (LPARAM)"Date");
        SendDlgItemMessage(d, IDC_CNAME, EM_LIMITTEXT, CNAME - 1, 0);
        if (dlg_rename >= 0) {
            SetWindowText(d, "Rename Column");
            SetDlgItemText(d, IDC_CNAME, cols[dlg_rename].name);
            SendDlgItemMessage(d, IDC_CTYPE, CB_SETCURSEL, (WPARAM)cols[dlg_rename].type, 0);
            sprintf(t, "%d", cols[dlg_rename].dec); SetDlgItemText(d, IDC_CDEC, t);
            EnableWindow(GetDlgItem(d, IDC_CTYPE), FALSE); EnableWindow(GetDlgItem(d, IDC_CDEC), FALSE);
        } else { SendDlgItemMessage(d, IDC_CTYPE, CB_SETCURSEL, 0, 0); SetDlgItemText(d, IDC_CDEC, "2"); }
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            GetDlgItemText(d, IDC_CNAME, name, sizeof name);
            if (!name[0]) { MessageBeep(0); SetFocus(GetDlgItem(d, IDC_CNAME)); return TRUE; }
            if (dlg_rename >= 0) ed_col_rename(dlg_rename, name);
            else {
                type = (int)SendDlgItemMessage(d, IDC_CTYPE, CB_GETCURSEL, 0, 0);
                GetDlgItemText(d, IDC_CDEC, t, sizeof t);
                dec = t[0] >= '0' && t[0] <= '4' && !t[1] ? t[0] - '0' : 2;
                if (!ed_col_add(ccol >= FIXED ? ccol - FIXED + 1 : ncols, name, type < 0 ? CT_TEXT : type, type == CT_NUM ? dec : 0))
                    app_status("a dataset holds 32 columns of its own at most");
            }
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
static void column_dialog(int rename)
{
    dlg_rename = rename;
    if (app_dialog(IDD_COLUMN, (DLGPROC)ColDlg) == 1) {
        if (rename < 0 && ccol >= FIXED - 1) ccol++;
        app_refresh();
    }
}
static void table_menu(int x, int y)
{
    HMENU m = CreatePopupMenu();
    POINT pt;
    long k = n_selected();
    char t[40];
    int own = ccol >= FIXED;
    if (!m) return;
    AppendMenu(m, MF_STRING, IDM_TINSERT, "&Insert a row\tIns");
    if (k > 1) sprintf(t, "&Delete %ld rows\tCtrl+Del", k); else strcpy(t, "&Delete the row\tCtrl+Del");
    AppendMenu(m, MF_STRING | (nrows && (k || crow < nrows) ? 0 : MF_GRAYED), IDM_TDELETE, t);
    AppendMenu(m, MF_STRING | (crow < nrows ? 0 : MF_GRAYED), IDM_TSELECT, "&Select the row\tShift+Space");
    {   long r0, r1;
        int c0, c1;
        AppendMenu(m, MF_STRING | (nrows ? 0 : MF_GRAYED), IDM_COPY,
                   arow < 0 && k ? "&Copy the selected rows\tCtrl+C" : range(&r0, &c0, &r1, &c1) ? "&Copy the cells\tCtrl+C" : "&Copy the cell\tCtrl+C"); }
    AppendMenu(m, MF_STRING | (nrows ? 0 : MF_GRAYED), IDM_TCOPYALL, "Copy the &whole table");
    AppendMenu(m, MF_STRING | (IsClipboardFormatAvailable(CF_TEXT) ? 0 : MF_GRAYED), IDM_PASTE, "&Paste\tCtrl+V");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(m, MF_STRING | (ncols < MAXCOL ? 0 : MF_GRAYED), IDM_TADDCOL, "&Add a column...");
    AppendMenu(m, MF_STRING | (own ? 0 : MF_GRAYED), IDM_TRENAME, "&Rename the column...");
    AppendMenu(m, MF_STRING | (own ? 0 : MF_GRAYED), IDM_TDELCOL, "Delete the &column");
    pt.x = x; pt.y = y;
    ClientToScreen(tablewin, &pt);
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, tablewin, NULL);
    DestroyMenu(m);
}
static void table_command(int id)
{
    switch (id) {
    case IDM_TINSERT: insert_row(); break;
    case IDM_TDELETE: delete_rows(); break;
    case IDM_TSELECT: toggle_sel(crow); break;
    case IDM_COPY: SetFocus(tablewin); table_copy(0); break;
    case IDM_TCOPYALL: SetFocus(tablewin); table_copy(1); break;
    case IDM_PASTE: SetFocus(tablewin); table_paste(); break;
    case IDM_TADDCOL: column_dialog(-1); break;
    case IDM_TRENAME: if (ccol >= FIXED) column_dialog(ccol - FIXED); break;
    case IDM_TDELCOL:
        if (ccol >= FIXED) {
            char q[100];
            sprintf(q, "Delete the column \"%s\"? (Edit > Undo brings it back.)", cols[ccol - FIXED].name);
            if (app_msgbox(frame, q, "Table", MB_OKCANCEL | MB_ICONQUESTION) == IDOK) { ed_col_delete(ccol - FIXED); app_refresh(); }
        }
        break;
    }
}

/* ---- the window ---- */
static void hit(int x, int y, long *r, int *c)       /* the cell under the mouse (-1: the row numbers / the header) */
{
    int k, cx = NUM_W;
    *r = y < HDR_H ? -1 : top + (y - HDR_H) / ROW_H;
    *c = -1;
    if (x < NUM_W) return;
    for (k = left; k < ncol(); k++) { if (x < cx + col_w(k)) { *c = k; return; } cx += col_w(k); }
    *c = ncol();
}
static LRESULT CALLBACK TableProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CREATE: {
        HDC dc = GetDC(w);
        TEXTMETRIC tm;
        font = CreateFont(-DPX(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face());
        bold = CreateFont(-DPX(12), 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face());
        SelectObject(dc, font); GetTextMetrics(dc, &tm); fh = tm.tmHeight;
        ReleaseDC(w, dc);
        crow = top = 0; ccol = left = 0;
        return 0;
    }
    case WM_PAINT:
        if (star_counting) { PAINTSTRUCT gp; BeginPaint(w, &gp); EndPaint(w, &gp); return 0; }   /* (mid-count: after it -- main.c) */
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps), mem;
        HBITMAP bm, old;
        RECT rc;
        GetClientRect(w, &rc);
        mem = CreateCompatibleDC(dc);
        bm = CreateCompatibleBitmap(dc, rc.right > 0 ? rc.right : 1, rc.bottom > 0 ? rc.bottom : 1);
        old = (HBITMAP)SelectObject(mem, bm);
        paint(mem, &rc);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteObject(bm); DeleteDC(mem);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: if (editor) edit_end(1); scrollbars(); InvalidateRect(w, NULL, FALSE); break;
    case WM_SETFOCUS: case WM_KILLFOCUS: InvalidateRect(w, NULL, FALSE); break;
    case WM_VSCROLL: {
        long t = top, page = rows_shown();
        switch (LOWORD(wp)) {
        case SB_LINEUP: t--; break; case SB_LINEDOWN: t++; break;
        case SB_PAGEUP: t -= page; break; case SB_PAGEDOWN: t += page; break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: t = (short)HIWORD(wp); break;
        }
        if (t > nline() - page) t = nline() - page;
        if (t < 0) t = 0;
        if (editor) edit_end(1);
        top = t; scrollbars(); InvalidateRect(w, NULL, FALSE);
        return 0;
    }
    case 0x020A: case 0x020E: {                          /* WM_MOUSEWHEEL, WM_MOUSEHWHEEL (Windows 98 / NT 4 on, the tilt
                                                            Vista on; Win32s never sends them): the rows -- Windows' own
                                                            lines a notch, or a page -- or, tilted or with Shift, the
                                                            columns. A smooth wheel or a touchpad sends less than a notch
                                                            at a time: kept until it adds up to one */
        static int acc_v, acc_h;
        int d = (short)HIWORD(wp), side = m == 0x020E || (LOWORD(wp) & MK_SHIFT), n;
        if (editor) edit_end(1);
        if (side) {
            int l;
            acc_h += m == 0x020E ? d : -d;                   /* (the tilt: right is more; Shift+wheel: down is right) */
            n = acc_h / 120; acc_h -= n * 120;
            l = left + n;
            if (l > ncol() - 1) l = ncol() - 1;
            if (l < 0) l = 0;
            if (l != left) { left = l; scrollbars(); InvalidateRect(w, NULL, FALSE); }
        } else {
            UINT lines = 3;
            long t, page = rows_shown();
            SystemParametersInfo(104 /* SPI_GETWHEELSCROLLLINES */, 0, &lines, 0);
            acc_v += d;
            n = acc_v / 120; acc_v -= n * 120;
            t = top - (lines == (UINT)-1 ? n * page : n * (long)lines);   /* (up the wheel: up the table) */
            if (t > nline() - page) t = nline() - page;
            if (t < 0) t = 0;
            if (t != top) { top = t; scrollbars(); InvalidateRect(w, NULL, FALSE); }
        }
        return 0;
    }
    case WM_HSCROLL: {
        int l = left;
        switch (LOWORD(wp)) {
        case SB_LINEUP: case SB_PAGEUP: l--; break; case SB_LINEDOWN: case SB_PAGEDOWN: l++; break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: l = (short)HIWORD(wp); break;
        }
        if (l > ncol() - 1) l = ncol() - 1;
        if (l < 0) l = 0;
        if (editor) edit_end(1);
        left = l; scrollbars(); InvalidateRect(w, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_RBUTTONDOWN: {
        long r;
        int c;
        if (editor) edit_end(1);
        if (editor) return 0;
        SetFocus(w);
        hit((short)LOWORD(lp), (short)HIWORD(lp), &r, &c);
        if (r < 0 || r >= nline()) return 0;
        if (c < 0) { if (m != WM_RBUTTONDOWN) toggle_sel(r); crow = r; reveal(); return 0; }   /* the row number: (de)select */
        if (c >= ncol()) return 0;
        if (m == WM_RBUTTONDOWN && in_range(r, c)) { table_menu((short)LOWORD(lp), (short)HIWORD(lp)); return 0; }   /* (the range kept) */
        if (m == WM_LBUTTONDOWN && GetKeyState(VK_SHIFT) < 0) { if (arow < 0) { arow = crow; acol = ccol; } }   /* Shift: the range to here */
        else if (m == WM_LBUTTONDOWN) { arow = r; acol = c; dragging = 1; SetCapture(w); }   /* a drag: a range */
        else arow = -1;
        crow = r; ccol = c;
        reveal();
        if (m == WM_LBUTTONDBLCLK) edit_begin(0);
        if (m == WM_RBUTTONDOWN) table_menu((short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    }
    case WM_MOUSEMOVE:
        if (dragging) {                                  /* the range follows the mouse */
            long r;
            int c;
            hit((short)LOWORD(lp), (short)HIWORD(lp), &r, &c);
            if (r < 0) r = top > 0 ? top - 1 : 0;        /* (above the rows, or past them: scrolled a row) */
            if (r >= nrows) r = nrows - 1;
            if (c < 0) c = left > 0 ? left - 1 : 0;
            if (c >= ncol()) c = ncol() - 1;
            if (r >= 0 && (r != crow || c != ccol)) { crow = r; ccol = c; reveal(); }
        }
        return 0;
    case WM_LBUTTONUP:
        if (dragging) { dragging = 0; ReleaseCapture(); if (arow == crow && acol == ccol) arow = -1; InvalidateRect(w, NULL, FALSE); }
        return 0;
    case WM_KEYDOWN: {
        int ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
        long page = rows_shown();
        switch (wp) {
        case VK_UP: go(-1, 0, shift); return 0;          /* (Shift: a range of cells, grown) */
        case VK_DOWN: go(1, 0, shift); return 0;
        case VK_LEFT: go(0, -1, shift); return 0;
        case VK_RIGHT: go(0, 1, shift); return 0;
        case VK_TAB: go(0, shift ? -1 : 1, 0); return 0;
        case VK_PRIOR: go(-page, 0, shift); return 0;
        case VK_NEXT: go(page, 0, shift); return 0;
        case VK_HOME: go(ctrl ? -crow : 0, -ccol, shift); return 0;
        case VK_END: go(ctrl ? nline() - 1 - crow : 0, ncol() - 1 - ccol, shift); return 0;
        case VK_RETURN: case VK_F2: edit_begin(0); return 0;
        case VK_INSERT: insert_row(); return 0;
        case VK_DELETE:
            if (ctrl) delete_rows();
            else {                                       /* the cell -- or the range's cells, one step to undo */
                long r0, r1, r;
                int c0, c1, c;
                range(&r0, &c0, &r1, &c1);
                ed_begin("clear");
                put_quiet = 1;
                for (r = r0; r <= r1 && r < nrows; r++) for (c = c0; c <= c1; c++) if (c != 0) put(r, c, "");   /* (the type: kept) */
                put_quiet = 0;
                ed_end();
                app_refresh();
            }
            return 0;
        case VK_SPACE: if (shift) { toggle_sel(crow); return 0; } break;
        case VK_APPS: { RECT b; cell_rect(crow, ccol, &b); table_menu(b.left > 0 ? b.left : NUM_W, b.bottom); return 0; }
        }
        break;
    }
    case WM_CHAR:
        if (wide_on() && wp >= 0xD800 && wp < 0xDC00) { hi_half = (unsigned)wp; return 0; }   /* (a pair's first half: the second follows) */
        if (wp >= 32 && wp != 127 && !(wp == ' ' && GetKeyState(VK_SHIFT) < 0)) { edit_begin((int)wp); return 0; }
        return 0;
    case WM_COMMAND:
        if ((LOWORD(wp) >= IDM_TINSERT && LOWORD(wp) <= IDM_TDELCOL) || LOWORD(wp) == IDM_COPY || LOWORD(wp) == IDM_TCOPYALL || LOWORD(wp) == IDM_PASTE) { table_command(LOWORD(wp)); return 0; }
        break;
    case WM_DESTROY:
        DeleteObject(font); DeleteObject(bold);
        tablewin = 0; editor = 0;
        break;
    }
    return DefWindowProc(w, m, wp, lp);
}

int table_register(HICON icon)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = TableProc; wc.hInstance = hinst; wc.hIcon = icon;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = "StarStereoTable";
    return RegisterClass(&wc) != 0;
}
static void title(void)
{
    char t[120];
    if (!tablewin) return;
    sprintf(t, "Table - %s", app_dataset_name());
    SetWindowText(tablewin, t);
    work_title(TAB_TABLE, "Table");
}
void table_make(void)                                    /* the panel made (a child of the workspace, for good), not shown */
{
    if (tablewin) return;
    tablewin = CreateWindow("StarStereoTable", "Table", WS_CHILD | WS_CLIPSIBLINGS | WS_BORDER | WS_VSCROLL | WS_HSCROLL, 0, 0, 0, 0, workwin, NULL, hinst, NULL);
    if (tablewin) work_panel(TAB_TABLE, tablewin, "Table", 0);
}
void table_open(void)
{
    table_make();
    if (!tablewin) return;
    work_show(TAB_TABLE);
    title();
    scrollbars(); SetFocus(tablewin);
}
void table_refresh(void)
{
    if (!tablewin) return;
    if (editor && !committing) edit_end(0);
    if (crow >= nline()) crow = nline() - 1;
    if (ccol >= ncol()) ccol = ncol() - 1;
    if (crow < 0) crow = 0;
    if (ccol < 0) ccol = 0;
    title();
    scrollbars();
    InvalidateRect(tablewin, NULL, FALSE);
}

/* another scale: the table's fonts and its rows' height again */
void table_rescale(void)
{
    HFONT n, b;
    HDC dc;
    TEXTMETRIC tm;
    if (!tablewin || !font) return;
    n = CreateFont(-DPX(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face());
    b = CreateFont(-DPX(12), 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), VARIABLE_PITCH | FF_SWISS, app_ui_face());
    if (editor) SendMessage(editor, WM_SETFONT, (WPARAM)n, TRUE);
    DeleteObject(font); DeleteObject(bold); font = n; bold = b;
    dc = GetDC(tablewin); SelectObject(dc, font); GetTextMetrics(dc, &tm); fh = tm.tmHeight; ReleaseDC(tablewin, dc);
    scrollbars(); InvalidateRect(tablewin, NULL, FALSE);
}
