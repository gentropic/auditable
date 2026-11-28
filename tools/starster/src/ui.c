/*
 * UI.C -- the menus, the boxes, the status line (see UI.H). Grey, double
 * frames, shadows, hot letters in red: the look of a 1993 DOS program.
 */
#include <string.h>
#include "app.h"
#include "ui.h"

typedef struct mi { const char *label, *key; int cmd; const struct mi *sub; int radio; } mi;

static const mi m_screen[] = { { "~640x480 plot", "", CMD_SCR12, 0, 1 }, { "~320x240 preview", "", CMD_SCRX, 0, 1 }, { 0, 0, 0, 0, 0 } };
static const mi m_net[] = { { "~Schmidt (equal-area)", "", CMD_SCHMIDT, 0, 1 }, { "~Wulff (equal-angle)", "", CMD_WULFF, 0, 1 }, { 0, 0, 0, 0, 0 } };
static const mi m_cont[] = { { "~Off", "", CMD_COFF, 0, 1 }, { "~Kamb (3 sigma cone)", "", CMD_CKAMB, 0, 1 }, { "~1% counting", "", CMD_CPCT, 0, 1 }, { 0, 0, 0, 0, 0 } };
static const mi m_of[] = { { "~Planes (their poles)", "", CMD_OFPLANES, 0, 1 }, { "~Lines", "", CMD_OFLINES, 0, 1 }, { 0, 0, 0, 0, 0 } };
static const mi m_file[] = {
    { "~Open...", "F2", CMD_OPEN, 0, 0 }, { "~Save", "Ctrl-S", CMD_SAVE, 0, 0 }, { "Save ~as...", "", CMD_SAVEAS, 0, 0 },
    { "~New", "", CMD_NEW, 0, 0 }, { "-", 0, 0, 0, 0 }, { "~Export picture (PCX)...", "F8", CMD_PCX, 0, 0 },
    { "-", 0, 0, 0, 0 }, { "E~xit", "Alt-X", CMD_EXIT, 0, 0 }, { 0, 0, 0, 0, 0 } };
static const mi m_edit[] = {
    { "~Table", "Tab", CMD_TABLE, 0, 0 }, { "~Insert row", "Ins", CMD_INSROW, 0, 0 }, { "~Delete row", "Del", CMD_DELROW, 0, 0 },
    { "-", 0, 0, 0, 0 }, { "Cursor ~mode", "Space", CMD_CURMODE, 0, 0 }, { "~Add at the cursor", "Enter", CMD_CURADD, 0, 0 }, { 0, 0, 0, 0, 0 } };
static const mi m_view[] = {
    { "~Points", "F4", CMD_POINTS, 0, 0 }, { "~Great circles", "F5", CMD_CIRCLES, 0, 0 }, { "~Statistics", "F7", CMD_STATS, 0, 0 },
    { "-", 0, 0, 0, 0 }, { "S~creen", "F9", 0, m_screen, 0 }, { 0, 0, 0, 0, 0 } };
static const mi m_plot[] = { { "~Net", "F3", 0, m_net, 0 }, { "~Contours", "F6", 0, m_cont, 0 }, { 0, 0, 0, 0, 0 } };
static const mi m_anal[] = { { "Statistics ~of", "", 0, m_of, 0 }, { "~Report...", "", CMD_REPORT, 0, 0 }, { 0, 0, 0, 0, 0 } };
static const mi m_help[] = { { "~Keys...", "F1", CMD_KEYS, 0, 0 }, { "~About StarStereo...", "", CMD_ABOUT, 0, 0 }, { 0, 0, 0, 0, 0 } };
static const char *const tops[] = { "~File", "~Edit", "~View", "~Plot", "~Analysis", "~Help" };
static const mi *const menus[] = { m_file, m_edit, m_view, m_plot, m_anal, m_help };
#define NMENU 6

static int CH(const gfx *g) { return g->w >= 640 ? 16 : 9; }
static int TALL(const gfx *g) { return g->w >= 640; }

void ui_restore(gfx *g, const gfx *base) { memcpy(g->px, base->px, (size_t)g->w * g->h); }

static int hot_of(const char *s) { const char *t = strchr(s, '~'); return t && t[1] ? (t[1] >= 'A' && t[1] <= 'Z' ? t[1] + 32 : t[1]) : 0; }
static int len_of(const char *s) { return (int)strlen(s) - (strchr(s, '~') ? 1 : 0); }
/* a label with its ~hot letter in another colour; the x after it */
static int label(gfx *g, int x, int y, const char *s, int c, int hc)
{
    char one[2];
    one[1] = 0;
    for (; *s; s++) {
        if (*s == '~' && s[1]) { s++; one[0] = *s; x = g_text(g, x, y, one, hc, TALL(g)); continue; }
        one[0] = *s; x = g_text(g, x, y, one, c, TALL(g));
    }
    return x;
}

int ui_menu_of(int letter)
{
    int k;
    for (k = 0; k < NMENU; k++) if (hot_of(tops[k]) == letter) return k;
    return -1;
}
static int top_x(int k) { int x = 8, i; for (i = 0; i < k; i++) x += 8 * (len_of(tops[i]) + 2); return x; }

void ui_menubar(gfx *g, int open)
{
    int k, x, h = CH(g);
    g_fill(g, 0, 0, g->w - 1, h - 1, C_GRID);
    for (k = 0; k < NMENU; k++) {
        x = top_x(k);
        if (k == open) { g_fill(g, x - 8, 0, x + 8 * len_of(tops[k]) + 7, h - 1, C_BAR); label(g, x, 0, tops[k], C_BARTXT, C_KEY); }
        else label(g, x, 0, tops[k], C_INK, C_POLE);
    }
    if (g->w >= 640) g_text(g, g->w - 8 * 14 - 4, 0, PRODUCT, C_DIM, 1);
}

void ui_box(gfx *g, int x, int y, int w, int h, const char *title)
{
    int t = TALL(g);
    g_fill(g, x + 8, y + (t ? 8 : 4), x + w + 7, y + h + (t ? 7 : 3), C_DIM);      /* the shadow */
    g_fill(g, x, y, x + w - 1, y + h - 1, C_GRID);
    g_rect(g, x + 3, y + 3, x + w - 4, y + h - 4, C_INK);
    g_rect(g, x + 5, y + 5, x + w - 6, y + h - 6, C_INK);
    if (title && *title) {
        int tw = 8 * ((int)strlen(title) + 2), tx = x + (w - tw) / 2;
        g_fill(g, tx, y, tx + tw - 1, y + (t ? 15 : 8), C_GRID);
        g_text(g, tx + 8, y + (t ? 0 : 0), title, C_INK, t);
    }
}

/* a check mark and a radio dot, drawn (the font has neither) */
static void check(gfx *g, int x, int y, int c)
{
    int t = TALL(g), m = t ? 8 : 4;
    g_line(g, x, y + m, x + 2, y + m + 2, c); g_line(g, x + 2, y + m + 2, x + 6, y + m - 3, c);
    g_line(g, x + 1, y + m, x + 2, y + m + 1, c);
}
static void dot(gfx *g, int x, int y, int c) { g_disc(g, x + 3, y + (TALL(g) ? 8 : 4), 2, c); }
static void arrow(gfx *g, int x, int y, int c)
{
    int i, m = TALL(g) ? 8 : 4;
    for (i = 0; i < 4; i++) g_line(g, x + i, y + m - 3 + i, x + i, y + m + 3 - i, c);
}

static int items(const mi *m) { int k = 0; while (m[k].label) k++; return k; }
static int width_of(const mi *m)
{
    int k, w = 0, x;
    for (k = 0; m[k].label; k++) {
        x = len_of(m[k].label) + (m[k].key && *m[k].key ? (int)strlen(m[k].key) + 3 : 0) + (m[k].sub ? 3 : 0);
        if (x > w) w = x;
    }
    return 8 * (w + 4);
}
/* a pull-down: its box at (x, y), item `sel` highlighted */
static void drop(gfx *g, const mi *m, int x, int y, int sel)
{
    int k, h = CH(g), w = width_of(m), nk = items(m), yy, on;
    ui_box(g, x, y, w, nk * h + 12, 0);
    for (k = 0; k < nk; k++) {
        yy = y + 6 + k * h;
        if (m[k].label[0] == '-') { g_line(g, x + 3, yy + h / 2, x + w - 4, yy + h / 2, C_INK); continue; }
        on = m[k].cmd && ui_checked(m[k].cmd);
        if (k == sel) g_fill(g, x + 6, yy, x + w - 7, yy + h - 1, C_BAR);
        if (on) { if (m[k].radio) dot(g, x + 10, yy, k == sel ? C_BARTXT : C_INK); else check(g, x + 9, yy, k == sel ? C_BARTXT : C_INK); }
        label(g, x + 24, yy, m[k].label, k == sel ? C_BARTXT : C_INK, k == sel ? C_KEY : C_POLE);
        if (m[k].key && *m[k].key) g_text(g, x + w - 16 - 8 * (int)strlen(m[k].key) - (m[k].sub ? 16 : 0), yy, m[k].key, k == sel ? C_BARTXT : C_DIM, TALL(g));
        if (m[k].sub) arrow(g, x + w - 16, yy, k == sel ? C_BARTXT : C_INK);
    }
}
static int step(const mi *m, int k, int d)
{
    int nk = items(m), i;
    for (i = 0; i < nk; i++) { k = (k + d + nk) % nk; if (m[k].label[0] != '-') return k; }
    return k;
}

int ui_menu(gfx *g, const gfx *base, int start)
{
    int m = start < 0 ? 0 : start, sel = 0, sub = -1, ssel = 0, c, k, h = CH(g), x, y, sx, sy, letter;
    const mi *cur;
    for (;;) {
        cur = menus[m];
        x = top_x(m) - 8; y = h;
        ui_restore(g, base);
        ui_menubar(g, m);
        drop(g, cur, x, y, sel);
        sx = x + width_of(cur) - 8; sy = y + sel * h;
        if (sub >= 0) drop(g, cur[sel].sub, sx, sy, ssel);
        ui_status(g, "Arrows Choose  Enter Pick  Esc Back  (a red letter picks it too)");
        vga_show(g);
        c = vga_key();
        letter = c >= 'A' && c <= 'Z' ? c + 32 : c;
        if (c == K_ESC || c == K_F10) { if (sub >= 0) { sub = -1; continue; } return 0; }
        if (alt_letter(c) && ui_menu_of(alt_letter(c)) >= 0) { m = ui_menu_of(alt_letter(c)); sel = 0; sub = -1; continue; }
        if (sub >= 0) {
            const mi *s = cur[sel].sub;
            if (c == K_UP) ssel = step(s, ssel, -1);
            else if (c == K_DOWN) ssel = step(s, ssel, 1);
            else if (c == K_LEFT) sub = -1;
            else if (c == K_RIGHT) { sub = -1; m = (m + 1) % NMENU; sel = 0; }
            else if (c == K_ENTER) return s[ssel].cmd;
            else for (k = 0; s[k].label; k++) if (s[k].label[0] != '-' && hot_of(s[k].label) == letter) return s[k].cmd;
            continue;
        }
        if (c == K_LEFT) { m = (m + NMENU - 1) % NMENU; sel = 0; }
        else if (c == K_RIGHT) { if (cur[sel].sub) { sub = 0; ssel = 0; } else { m = (m + 1) % NMENU; sel = 0; } }
        else if (c == K_UP) sel = step(cur, sel, -1);
        else if (c == K_DOWN) sel = step(cur, sel, 1);
        else if (c == K_HOME) sel = 0;
        else if (c == K_END) sel = step(cur, 0, -1);
        else if (c == K_ENTER) { if (cur[sel].sub) { sub = 0; ssel = 0; } else return cur[sel].cmd; }
        else for (k = 0; cur[k].label; k++)
            if (cur[k].label[0] != '-' && hot_of(cur[k].label) == letter) {
                sel = k;
                if (cur[k].sub) { sub = 0; ssel = 0; break; }
                return cur[k].cmd;
            }
    }
}

/* the status line: words naming keys in red */
void ui_status(gfx *g, const char *s)
{
    static const char *const keys[] = { "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "Alt-X", "Tab", "Enter", "Ins",
        "Del", "Esc", "Space", "Arrows", "Ctrl-S", "PgUp", "PgDn", "Backspace", 0 };
    int h = CH(g), x = 4, y = g->h - h, i, k, red;
    char w[40];
    g_fill(g, 0, y, g->w - 1, g->h - 1, C_GRID);
    while (*s) {
        if (*s == ' ') { x += 8; s++; continue; }
        for (i = 0; s[i] && s[i] != ' ' && i < 39; i++) w[i] = s[i];
        w[i] = 0; s += i;
        red = 0;
        for (k = 0; keys[k]; k++) if (!strcmp(w, keys[k])) red = 1;
        x = g_text(g, x, y, w, red ? C_POLE : C_INK, TALL(g));
    }
}

/* a box sized to its lines of text, centred */
static int lines_of(const char *t, int *widest)
{
    int k = 1, w = 0, cur = 0;
    for (; *t; t++) { if (*t == '\n') { k++; cur = 0; } else if (++cur > w) w = cur; }
    *widest = w;
    return k;
}
static void text_at(gfx *g, int x, int y, const char *t, int first, int count, int c)
{
    char line[100];
    int k = 0, i;
    while (*t && k < first + count) {
        for (i = 0; t[i] && t[i] != '\n' && i < 99; i++) line[i] = t[i];
        line[i] = 0;
        if (k >= first) g_text(g, x, y + (k - first) * CH(g), line, c, TALL(g));
        t += i; if (*t == '\n') t++;
        k++;
    }
}

int ui_ask(gfx *g, const gfx *base, const char *title, const char *text, const char *buttons)
{
    char b[4][16];
    int nb = 0, i, sel = 0, c, w, h = CH(g), nl, bw = 0, x, y, bx, letter;
    const char *p = buttons;
    while (*p && nb < 4) { for (i = 0; *p && *p != '|' && i < 15; i++) b[nb][i] = *p++; b[nb][i] = 0; nb++; if (*p == '|') p++; }
    for (i = 0; i < nb; i++) bw += 8 * ((int)strlen(b[i]) + 5);
    nl = lines_of(text, &w);
    w = 8 * (w + 6); if (w < bw + 32) w = bw + 32; if (w > g->w - 16) w = g->w - 16;
    x = (g->w - w) / 2; y = (g->h - (nl + 4) * h) / 2;
    for (;;) {
        ui_restore(g, base);
        ui_box(g, x, y, w, (nl + 4) * h, title);
        text_at(g, x + 24, y + h, text, 0, nl, C_INK);
        bx = x + (w - bw) / 2;
        for (i = 0; i < nb; i++) {
            int bwi = 8 * ((int)strlen(b[i]) + 4);
            g_fill(g, bx, y + (nl + 2) * h - 2, bx + bwi - 1, y + (nl + 3) * h - 2, i == sel ? C_BAR : C_BG);
            g_text(g, bx + 16, y + (nl + 2) * h - 2, b[i], i == sel ? C_BARTXT : C_INK, TALL(g));
            bx += bwi + 8;
        }
        vga_show(g);
        c = vga_key();
        letter = c >= 'A' && c <= 'Z' ? c + 32 : c;
        if (c == K_ESC) return 0;
        if (c == K_LEFT || c == K_STAB) sel = (sel + nb - 1) % nb;
        else if (c == K_RIGHT || c == K_TAB) sel = (sel + 1) % nb;
        else if (c == K_ENTER) return b[sel][0] >= 'A' && b[sel][0] <= 'Z' ? b[sel][0] + 32 : b[sel][0];
        else for (i = 0; i < nb; i++) if ((b[i][0] | 32) == letter) return letter;
    }
}

int ui_input(gfx *g, const gfx *base, const char *title, const char *prompt, char *buf, int max)
{
    int h = CH(g), w = g->w >= 640 ? 480 : 300, x = (g->w - w) / 2, y = (g->h - 5 * h) / 2, c, len, fx, fw, shown;
    for (;;) {
        len = (int)strlen(buf);
        ui_restore(g, base);
        ui_box(g, x, y, w, 5 * h, title);
        g_text(g, x + 16, y + h, prompt, C_INK, TALL(g));
        fx = x + 16; fw = w - 32;
        g_fill(g, fx, y + 2 * h + 4, fx + fw - 1, y + 3 * h + 3, C_BG);
        shown = fw / 8 - 1;
        g_text(g, fx + 4, y + 2 * h + 4, len > shown ? buf + len - shown : buf, C_INK, TALL(g));
        g_fill(g, fx + 4 + 8 * (len > shown ? shown : len), y + 3 * h + 1, fx + 11 + 8 * (len > shown ? shown : len), y + 3 * h + 2, C_INK);
        ui_status(g, "Enter OK  Esc Cancel  Backspace Erase");
        vga_show(g);
        c = vga_key();
        if (c == K_ENTER) return len > 0;
        if (c == K_ESC) return 0;
        if (c == K_BKSP) { if (len) buf[len - 1] = 0; }
        else if (c >= 32 && c < 127 && len < max - 1) { buf[len] = (char)c; buf[len + 1] = 0; }
    }
}

void ui_textbox(gfx *g, const gfx *base, const char *title, const char *text)
{
    int h = CH(g), nl, wid, rows, top = 0, w, x, y, c;
    nl = lines_of(text, &wid);
    rows = (g->h - 6 * h) / h; if (rows > nl) rows = nl;
    w = 8 * (wid + 6); if (w > g->w - 16) w = g->w - 16;
    x = (g->w - w) / 2; y = (g->h - (rows + 3) * h) / 2;
    for (;;) {
        ui_restore(g, base);
        ui_box(g, x, y, w, (rows + 3) * h, title);
        text_at(g, x + 24, y + h, text, top, rows, C_INK);
        ui_status(g, nl > rows ? "Arrows Scroll  PgUp PgDn  Esc Close" : "Esc Close");
        vga_show(g);
        c = vga_key();
        if (c == K_UP && top > 0) top--;
        else if (c == K_DOWN && top + rows < nl) top++;
        else if (c == K_PGUP) { top -= rows; if (top < 0) top = 0; }
        else if (c == K_PGDN) { top += rows; if (top + rows > nl) top = nl - rows; }
        else if (c == K_ESC || c == K_ENTER || c == ' ') return;
    }
}

void ui_progress(gfx *g, const char *title, int done, int total)
{
    int h = CH(g), w = g->w >= 640 ? 300 : 180, x = (g->w - w) / 2, y = (g->h - 4 * h) / 2;
    ui_box(g, x, y, w, 4 * h, title);
    g_fill(g, x + 16, y + 2 * h - 4, x + w - 17, y + 2 * h + h / 2, C_BG);
    g_fill(g, x + 16, y + 2 * h - 4, x + 16 + (w - 33) * done / total, y + 2 * h + h / 2, C_BAR);
    vga_show(g);
}

void ui_splash(gfx *g, const gfx *base)
{
    static const char *const text =
        "StarStereo 93\n"
        "Professional DOS Engine  Version 3.0\n"
        "\n"
        "Copyright (c) 1989-1993\n"
        "Geoscientific Chaos Union\n"
        "\n"
        "This copy is licensed to:\n"
        "   CORE SHED 2\n"
        "   FIELD DEPARTMENT";
    int h = CH(g), w = g->w >= 640 ? 400 : 300, x = (g->w - w) / 2, y = (g->h - 12 * h) / 2;
    long t0 = vga_ticks();
    ui_restore(g, base);
    ui_box(g, x, y, w, 12 * h, 0);
    g_fill(g, x + 6, y + 6, x + w - 7, y + 2 * h + 4, C_BAR);
    text_at(g, x + 24, y + h - 4, text, 0, 1, C_KEY);
    text_at(g, x + 24, y + 2 * h + 8, text + strlen("StarStereo 93\n"), 0, 8, C_INK);
    vga_show(g);
    if (!t0) return;                                   /* no BIOS clock here (a native build) */
    while (vga_ticks() - t0 < 45 && vga_ticks() >= t0) if (vga_keyready()) { vga_key(); break; }   /* 2.5 s, or a key */
}
