/*
 * UI.C -- the menus, the boxes, the status line (see UI.H). Grey, double
 * frames, shadows, hot letters in red: the look of a 1993 DOS program.
 */
#include <string.h>
#include "app.h"
#include "ui.h"
#include "gcs.h"

typedef struct mi { const char *label, *key; int cmd; const struct mi *sub; int radio; } mi;

static const mi m_screen[] = { { "~640x480 plot", "", CMD_SCR12, 0, 1 }, { "~320x240 preview", "", CMD_SCRX, 0, 1 }, { 0, 0, 0, 0, 0 } };
static const mi m_net[] = { { "~Schmidt (equal-area)", "", CMD_SCHMIDT, 0, 1 }, { "~Wulff (equal-angle)", "", CMD_WULFF, 0, 1 }, { 0, 0, 0, 0, 0 } };
static const mi m_cont[] = { { "~Off", "", CMD_COFF, 0, 1 }, { "~Kamb (3 sigma cone)", "", CMD_CKAMB, 0, 1 }, { "~1% counting", "", CMD_CPCT, 0, 1 }, { "Right ~dihedra (faults)", "", CMD_CDIH, 0, 1 }, { "~Modified Kamb (Vollmer)", "", CMD_CMOD, 0, 1 }, { "Kernel d~ensity", "", CMD_CKER, 0, 1 }, { "Kalsbeek (~hexagons)", "", CMD_CKAL, 0, 1 }, { "~Filled bands", "", CMD_CFILL, 0, 1 }, { "On the s~phere", "", CMD_CSPH, 0, 1 }, { 0, 0, 0, 0, 0 } };
static const mi m_of[] = { { "~Planes (their poles)", "", CMD_OFPLANES, 0, 1 }, { "~Lines", "", CMD_OFLINES, 0, 1 }, { 0, 0, 0, 0, 0 } };
static const mi m_file[] = {
    { "~Open...", "F2", CMD_OPEN, 0, 0 }, { "~Save", "Ctrl-S", CMD_SAVE, 0, 0 }, { "Save ~as...", "", CMD_SAVEAS, 0, 0 },
    { "~New", "", CMD_NEW, 0, 0 }, { "-", 0, 0, 0, 0 }, { "~Export picture (PCX)...", "F8", CMD_PCX, 0, 0 }, { "Save ~report...", "", CMD_SAVEREP, 0, 0 }, { "Report ~template...", "", CMD_REPTPL, 0, 0 }, { "Run a scri~pt...", "", CMD_RUNSCR, 0, 0 },
    { "-", 0, 0, 0, 0 }, { "E~xit", "Alt-X", CMD_EXIT, 0, 0 }, { 0, 0, 0, 0, 0 } };
static const mi m_edit[] = {
    { "~Undo", "Ctrl-Z", CMD_UNDO, 0, 0 }, { "~Redo", "Ctrl-Y", CMD_REDO, 0, 0 }, { "-", 0, 0, 0, 0 },
    { "Se~lect all", "", CMD_SELALL, 0, 0 }, { "Select ~none", "", CMD_SELNONE, 0, 0 }, { "In~vert selection", "", CMD_SELINV, 0, 0 },
    { "Select by e~xpression...", "", CMD_SELEXPR, 0, 0 }, { "Delete sele~cted rows", "", CMD_SELDEL, 0, 0 }, { "-", 0, 0, 0, 0 },
    { "~Table", "Tab", CMD_TABLE, 0, 0 }, { "~Insert row", "Ins", CMD_INSROW, 0, 0 }, { "~Delete row", "Del", CMD_DELROW, 0, 0 },
    { "-", 0, 0, 0, 0 }, { "Cursor ~mode", "Space", CMD_CURMODE, 0, 0 }, { "~Add at the cursor", "Enter", CMD_CURADD, 0, 0 }, { 0, 0, 0, 0, 0 } };
static const mi m_view[] = {
    { "~Points", "F4", CMD_POINTS, 0, 0 }, { "~Great circles", "F5", CMD_CIRCLES, 0, 0 }, { "~Statistics", "F7", CMD_STATS, 0, 0 },
    { "Slip a~rrows (faults)", "", CMD_SLIP, 0, 1 }, { "P and ~T axes (faults)", "", CMD_PTAX, 0, 1 }, { "~Mohr diagram", "", CMD_MOHR, 0, 1 },
    { "R~ose diagram...", "", CMD_ROSE, 0, 1 }, { "~Histogram...", "", CMD_HIST, 0, 1 },
    { "-", 0, 0, 0, 0 }, { "S~creen", "F9", 0, m_screen, 0 }, { "Command ~line", ":", CMD_CMDLINE, 0, 0 }, { 0, 0, 0, 0, 0 } };
static const mi m_plot[] = { { "~Net", "F3", 0, m_net, 0 }, { "~Contours", "F6", 0, m_cont, 0 }, { "-", 0, 0, 0, 0 },
    { "~Fisher cone", "", CMD_CONE, 0, 0 }, { "~Kent cone", "", CMD_KENT, 0, 0 }, { "~Bingham cones", "", CMD_BINGHAM, 0, 0 },
    { "Clear the cons~tructions", "", CMD_CLEAROV, 0, 0 }, { 0, 0, 0, 0, 0 } };
static const mi m_geo[] = {
    { "Angle of two ~lines", "", CMD_G0, 0, 0 }, { "Angle of two ~planes", "", CMD_G1, 0, 0 },
    { "Two planes ~meet in", "", CMD_G2, 0, 0 }, { "Plane ~through two lines", "", CMD_G3, 0, 0 },
    { "True ~dip, two apparent", "", CMD_G4, 0, 0 }, { "~Apparent dip, a section", "", CMD_G5, 0, 0 },
    { "Line from a ~rake", "", CMD_G6, 0, 0 }, { "Rake ~of a line", "", CMD_G7, 0, 0 },
    { "~Cone through three", "", CMD_G8, 0, 0 }, { "Three po~ints: plane", "", CMD_G9, 0, 0 }, { 0, 0, 0, 0, 0 } };
static const mi m_anal[] = { { "Statistics ~of", "", 0, m_of, 0 }, { "-", 0, 0, 0, 0 }, { "Oriented ~core...", "", CMD_CORE, 0, 0 },
    { "~Blind zone of a hole...", "", CMD_BLIND, 0, 0 }, { "~Fold (pi diagram)", "", CMD_FOLD, 0, 0 }, { "~Geometry", "", 0, m_geo, 0 },
    { "Ro~tate the data...", "", CMD_ROTATE, 0, 0 }, { "~Weights...", "", CMD_WEIGHTS, 0, 0 }, { "Find s~ets...", "", CMD_SETS, 0, 0 }, { "F~aults", "", CMD_FAULTS, 0, 0 }, { "Stress ~inversion", "", CMD_STRESS, 0, 0 }, { "Te~ndency (slip, dilation)", "", CMD_TEND, 0, 0 }, { "~Phases (several stresses)", "", CMD_PHASES, 0, 0 }, { "~Kinematic (a slope)...", "", CMD_KIN, 0, 0 }, { "~Uncertainty...", "", CMD_UNC, 0, 0 }, { "-", 0, 0, 0, 0 }, { "~Statistics", "", CMD_REPORT, 0, 0 }, { 0, 0, 0, 0, 0 } };
static const mi m_help[] = { { "~Keys...", "F1", CMD_KEYS, 0, 0 }, { "~About StarStereo...", "", CMD_ABOUT, 0, 0 }, { 0, 0, 0, 0, 0 } };
static const char *const tops[] = { "~File", "~Edit", "~View", "~Plot", "~Analysis", "~Help" };
static const mi *const menus[] = { m_file, m_edit, m_view, m_plot, m_anal, m_help };
#define NMENU 6

static int CH(const gfx *g) { return g->w >= 640 ? 16 : 9; }
static int TALL(const gfx *g) { return g->w >= 640; }

void ui_restore(gfx *g, const gfx *base) { memcpy(g->px, base->px, (size_t)g->w * g->h); }

/* DAMAGE: what the menus and boxes have drawn over, since ui_begin(). Each key in a menu or a dialog heals only
   that (copies it back from the frame underneath), draws, and sends only that; leaving heals it all -- so a menu
   is a few thousand pixels a key, not the screen */
#define NDMG 8                                           /* rectangles, kept apart unless they overlap: the bar, */
static int nd = 0, dr[NDMG][4];                          /* a pull-down, the status line stay three small pieces */
void ui_damage(int x0, int y0, int x1, int y1)
{
    int k;
    for (k = 0; k < nd; k++)
        if (x0 <= dr[k][2] && x1 >= dr[k][0] && y0 <= dr[k][3] && y1 >= dr[k][1]) {
            if (x0 < dr[k][0]) dr[k][0] = x0;
            if (y0 < dr[k][1]) dr[k][1] = y0;
            if (x1 > dr[k][2]) dr[k][2] = x1;
            if (y1 > dr[k][3]) dr[k][3] = y1;
            return;
        }
    if (nd == NDMG) { k = nd - 1; if (x0 < dr[k][0]) dr[k][0] = x0; if (y0 < dr[k][1]) dr[k][1] = y0; if (x1 > dr[k][2]) dr[k][2] = x1; if (y1 > dr[k][3]) dr[k][3] = y1; return; }
    dr[nd][0] = x0; dr[nd][1] = y0; dr[nd][2] = x1; dr[nd][3] = y1; nd++;
}
void ui_begin(void) { nd = 0; }
void ui_heal(gfx *g, const gfx *base)
{
    int k, y, x0, x1, y0, y1;
    for (k = 0; k < nd; k++) {
        x0 = dr[k][0] < 0 ? 0 : dr[k][0]; x1 = dr[k][2] >= g->w ? g->w - 1 : dr[k][2];
        y0 = dr[k][1] < 0 ? 0 : dr[k][1]; y1 = dr[k][3] >= g->h ? g->h - 1 : dr[k][3];
        for (y = y0; y <= y1; y++) memcpy(g->px + (long)y * g->w + x0, base->px + (long)y * g->w + x0, (size_t)(x1 - x0 + 1));
    }
}
void ui_flush(gfx *g)
{
    int k;
    if (!vga_direct()) { if (nd) vga_show(g); return; }
    for (k = 0; k < nd; k++) vga_show_rect(g, dr[k][0], dr[k][1], dr[k][2], dr[k][3]);
}
void ui_end(gfx *g, const gfx *base) { ui_heal(g, base); ui_flush(g); ui_begin(); }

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
    ui_damage(0, 0, g->w - 1, h - 1);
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
    ui_damage(x, y, x + w + 7, y + h + (t ? 7 : 3));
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
/* one item of a pull-down, its row's background first: so moving the highlight is two rows repainted */
static void draw_item(gfx *g, const mi *m, int k, int x, int y, int w, int sel)
{
    int h = CH(g), yy = y + 6 + k * h, on;
    if (m[k].label[0] == '-') { g_line(g, x + 3, yy + h / 2, x + w - 4, yy + h / 2, C_INK); return; }
    on = m[k].cmd && ui_checked(m[k].cmd);
    g_fill(g, x + 6, yy, x + w - 7, yy + h - 1, k == sel ? C_BAR : C_GRID);
    if (on) { if (m[k].radio) dot(g, x + 10, yy, k == sel ? C_BARTXT : C_INK); else check(g, x + 9, yy, k == sel ? C_BARTXT : C_INK); }
    label(g, x + 24, yy, m[k].label, k == sel ? C_BARTXT : C_INK, k == sel ? C_KEY : C_POLE);
    if (m[k].key && *m[k].key) g_text(g, x + w - 16 - 8 * (int)strlen(m[k].key) - (m[k].sub ? 16 : 0), yy, m[k].key, k == sel ? C_BARTXT : C_DIM, TALL(g));
    if (m[k].sub) arrow(g, x + w - 16, yy, k == sel ? C_BARTXT : C_INK);
}
static void drop(gfx *g, const mi *m, int x, int y, int sel)
{
    int k, h = CH(g), w = width_of(m), nk = items(m);
    ui_box(g, x, y, w, nk * h + 12, 0);
    for (k = 0; k < nk; k++) draw_item(g, m, k, x, y, w, sel);
}
/* a pull-down's rectangle, its shadow included */
static void drop_rect(const gfx *g, const mi *m, int x, int y, int *r)
{
    r[0] = x; r[1] = y; r[2] = x + width_of(m) + 7; r[3] = y + items(m) * CH(g) + 12 + (TALL(g) ? 7 : 3);
}
static void heal_rect(gfx *g, const gfx *base, const int *r)
{
    int y, x0 = r[0] < 0 ? 0 : r[0], x1 = r[2] >= g->w ? g->w - 1 : r[2];
    for (y = r[1] < 0 ? 0 : r[1]; y <= r[3] && y < g->h; y++) memcpy(g->px + (long)y * g->w + x0, base->px + (long)y * g->w + x0, (size_t)(x1 - x0 + 1));
}
static void send_rect(gfx *g, const int *r) { vga_show_rect(g, r[0], r[1], r[2], r[3]); }
static void send_item(gfx *g, int x, int y, int w, int k) { int h = CH(g); vga_show_rect(g, x + 6, y + 6 + k * h, x + w - 7, y + 6 + k * h + h - 1); }
static int step(const mi *m, int k, int d)
{
    int nk = items(m), i;
    for (i = 0; i < nk; i++) { k = (k + d + nk) % nk; if (m[k].label[0] != '-') return k; }
    return k;
}

/* the status line under a menu: the keys, and the highlighted item as a command */
static void menu_hint(gfx *g, int cmd, int send)
{
    char t[120];
    const char *c = cmd ? ui_command_of(cmd) : 0;
    if (c) sprintf(t, "Enter Pick  Esc Back   command: %.60s", c);
    else strcpy(t, "Arrows Choose  Enter Pick  Esc Back  (a red letter picks it too)");
    ui_status(g, t);
    if (send) vga_show_rows(g, g->h - CH(g), g->h - 1);
}
static int ui_menu_(gfx *g, const gfx *base, int start)
{
    int m = start < 0 ? 0 : start, sel = 0, sub = -1, ssel = 0, c, k, h = CH(g), x, y, sx, sy, letter;
    int pm = -1, psel = -1, psub = -1, pssel = -1, px = 0, py = 0, psx = 0, psy = 0, r[4], bar[4], hc, phc = -1;
    const mi *cur, *pcur = 0;
    bar[0] = 0; bar[1] = 0; bar[2] = g->w - 1; bar[3] = h - 1;
    for (;;) {
        cur = menus[m];
        x = top_x(m) - 8; y = h;
        sx = x + width_of(cur) - 8; sy = y + sel * h;
        hc = sub >= 0 ? cur[sel].sub[ssel].cmd : cur[sel].sub ? 0 : cur[sel].cmd;
        if (!vga_direct()) {                             /* Mode X: a quarter of the pixels -- just repaint */
            ui_heal(g, base);
            ui_menubar(g, m);
            drop(g, cur, x, y, sel);
            if (sub >= 0) drop(g, cur[sel].sub, sx, sy, ssel);
            menu_hint(g, hc, 0);
            ui_flush(g);
        } else if (m != pm) {                            /* another menu: the bar, the old pull-downs off, this one on */
            if (pm >= 0) {
                drop_rect(g, pcur, px, py, r); heal_rect(g, base, r); send_rect(g, r);
                if (psub >= 0) { drop_rect(g, pcur[psel].sub, psx, psy, r); heal_rect(g, base, r); send_rect(g, r); }
            }
            ui_menubar(g, m); send_rect(g, bar);
            drop(g, cur, x, y, sel); drop_rect(g, cur, x, y, r); send_rect(g, r);
            if (sub >= 0) { drop(g, cur[sel].sub, sx, sy, ssel); drop_rect(g, cur[sel].sub, sx, sy, r); send_rect(g, r); }
            if (pm < 0) { menu_hint(g, hc, 1); phc = hc; }
        } else {                                         /* the same menu: only what moved */
            if (psub >= 0 && (sub < 0 || psel != sel)) { /* a submenu closed: off, and its pull-down's edge back */
                drop_rect(g, cur[psel].sub, psx, psy, r); heal_rect(g, base, r);
                drop(g, cur, x, y, sel);
                drop_rect(g, cur, x, y, r); send_rect(g, r);
                drop_rect(g, cur[psel].sub, psx, psy, r); send_rect(g, r);
                psub = -1; psel = sel;
            }
            if (sel != psel) {
                draw_item(g, cur, psel, x, y, width_of(cur), sel); send_item(g, x, y, width_of(cur), psel);
                draw_item(g, cur, sel, x, y, width_of(cur), sel); send_item(g, x, y, width_of(cur), sel);
            }
            if (sub >= 0 && psub < 0) { drop(g, cur[sel].sub, sx, sy, ssel); drop_rect(g, cur[sel].sub, sx, sy, r); send_rect(g, r); }
            else if (sub >= 0 && ssel != pssel) {
                const mi *sm = cur[sel].sub;
                draw_item(g, sm, pssel, sx, sy, width_of(sm), ssel); send_item(g, sx, sy, width_of(sm), pssel);
                draw_item(g, sm, ssel, sx, sy, width_of(sm), ssel); send_item(g, sx, sy, width_of(sm), ssel);
            }
        }
        if (vga_direct() && hc != phc) menu_hint(g, hc, 1);
        phc = hc;
        pm = m; psel = sel; psub = sub; pssel = ssel; pcur = cur; px = x; py = y; psx = sx; psy = sy;
        if (klog) { fprintf(klog, "shown %ld\n", vga_ticks()); fflush(klog); }
        c = vga_key();
        if (klog) fprintf(klog, "key %d %ld\n", c, vga_ticks());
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
int ui_menu(gfx *g, const gfx *base, int start)
{
    int r;
    ui_begin();
    r = ui_menu_(g, base, start);
    ui_end(g, base);
    return r;
}

/* the status line: words naming keys in red */
void ui_status(gfx *g, const char *s)
{
    static const char *const keys[] = { "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "Alt-X", "Tab", "Enter", "Ins",
        "Del", "Esc", "Space", "Arrows", "Ctrl-S", "PgUp", "PgDn", "Backspace", "C", 0 };   /* (C: the cone, on the cursor line) */
    int h = CH(g), x = 4, y = g->h - h, i, k, red;
    char w[40];
    ui_damage(0, y, g->w - 1, g->h - 1);
    g_fill(g, 0, y, g->w - 1, g->h - 1, C_GRID);
    while (*s) {
        if (*s == ' ') { x += 8; s++; continue; }
        for (i = 0; s[i] && s[i] != ' ' && i < 39; i++) w[i] = s[i];
        w[i] = 0; s += i;
        if (x + 8 * i > g->w) break;                    /* (a word that won't fit whole: left off, never cut) */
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

static int ui_ask_(gfx *g, const gfx *base, const char *title, const char *text, const char *buttons)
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
        ui_heal(g, base);
        ui_box(g, x, y, w, (nl + 4) * h, title);
        text_at(g, x + 24, y + h, text, 0, nl, C_INK);
        bx = x + (w - bw) / 2;
        for (i = 0; i < nb; i++) {
            int bwi = 8 * ((int)strlen(b[i]) + 4);
            g_fill(g, bx, y + (nl + 2) * h - 2, bx + bwi - 1, y + (nl + 3) * h - 2, i == sel ? C_BAR : C_BG);
            g_text(g, bx + 16, y + (nl + 2) * h - 2, b[i], i == sel ? C_BARTXT : C_INK, TALL(g));
            bx += bwi + 8;
        }
        ui_flush(g);
        c = vga_key();
        letter = c >= 'A' && c <= 'Z' ? c + 32 : c;
        if (c == K_ESC) return 0;
        if (c == K_LEFT || c == K_STAB) sel = (sel + nb - 1) % nb;
        else if (c == K_RIGHT || c == K_TAB) sel = (sel + 1) % nb;
        else if (c == K_ENTER) return b[sel][0] >= 'A' && b[sel][0] <= 'Z' ? b[sel][0] + 32 : b[sel][0];
        else for (i = 0; i < nb; i++) if ((b[i][0] | 32) == letter) return letter;
    }
}
int ui_ask(gfx *g, const gfx *base, const char *title, const char *text, const char *buttons)
{
    int r;
    ui_begin();
    r = ui_ask_(g, base, title, text, buttons);
    ui_end(g, base);
    return r;
}

static int ui_input_(gfx *g, const gfx *base, const char *title, const char *prompt, char *buf, int max)
{
    int h = CH(g), w = g->w >= 640 ? 480 : 300, x = (g->w - w) / 2, y = (g->h - 5 * h) / 2, c, len, fx, fw, shown;
    for (;;) {
        len = (int)strlen(buf);
        ui_heal(g, base);
        ui_box(g, x, y, w, 5 * h, title);
        g_text(g, x + 16, y + h, prompt, C_INK, TALL(g));
        fx = x + 16; fw = w - 32;
        g_fill(g, fx, y + 2 * h + 4, fx + fw - 1, y + 3 * h + 3, C_BG);
        shown = fw / 8 - 1;
        g_text(g, fx + 4, y + 2 * h + 4, len > shown ? buf + len - shown : buf, C_INK, TALL(g));
        g_fill(g, fx + 4 + 8 * (len > shown ? shown : len), y + 3 * h + 1, fx + 11 + 8 * (len > shown ? shown : len), y + 3 * h + 2, C_INK);
        ui_status(g, "Enter OK  Esc Cancel  Backspace Erase");
        ui_flush(g);
        c = vga_key();
        if (c == K_ENTER) return len > 0;
        if (c == K_ESC) return 0;
        if (c == K_BKSP) { if (len) buf[len - 1] = 0; }
        else if (c >= 32 && c < 127 && len < max - 1) { buf[len] = (char)c; buf[len + 1] = 0; }
    }
}
int ui_input(gfx *g, const gfx *base, const char *title, const char *prompt, char *buf, int max)
{
    int r;
    ui_begin();
    r = ui_input_(g, base, title, prompt, buf, max);
    ui_end(g, base);
    return r;
}

static void ui_textbox_(gfx *g, const gfx *base, const char *title, const char *text)
{
    int h = CH(g), nl, wid, rows, top = 0, w, x, y, c;
    nl = lines_of(text, &wid);
    rows = (g->h - 6 * h) / h; if (rows > nl) rows = nl;
    w = 8 * (wid + 6); if (w > g->w - 16) w = g->w - 16;
    x = (g->w - w) / 2; y = (g->h - (rows + 3) * h) / 2;
    for (;;) {
        ui_heal(g, base);
        ui_box(g, x, y, w, (rows + 3) * h, title);
        text_at(g, x + 24, y + h, text, top, rows, C_INK);
        ui_status(g, nl > rows ? "Arrows Scroll  PgUp PgDn  Esc Close" : "Esc Close");
        ui_flush(g);
        c = vga_key();
        if (c == K_UP && top > 0) top--;
        else if (c == K_DOWN && top + rows < nl) top++;
        else if (c == K_PGUP) { top -= rows; if (top < 0) top = 0; }
        else if (c == K_PGDN) { top += rows; if (top + rows > nl) top = nl - rows; }
        else if (c == K_ESC || c == K_ENTER || c == ' ') return;
    }
}
/* the command line: "Command:" on the status line, what is typed after it */
static int ui_cmdline_(gfx *g, char *buf, int max, char (*hist)[80], int nhist)
{
    int h = CH(g), y = g->h - h, c, len, at = -1, x, room = g->w / 8 - 12;
    for (;;) {
        len = (int)strlen(buf);
        ui_damage(0, y, g->w - 1, g->h - 1);
        g_fill(g, 0, y, g->w - 1, g->h - 1, C_GRID);
        x = g_text(g, 4, y, "Command:", C_POLE, TALL(g)) + 8;
        x = g_text(g, x, y, len > room ? buf + len - room : buf, C_INK, TALL(g));
        g_fill(g, x, y + h - 3, x + 7, y + h - 2, C_INK);
        if (vga_direct()) vga_show_rows(g, y, g->h - 1); else ui_flush(g);
        c = vga_key();
        if (c == K_ENTER) return 1;
        if (c == K_ESC) return 0;
        if (c == K_UP && at + 1 < nhist) { at++; strcpy(buf, hist[at]); }
        else if (c == K_DOWN) { if (at > 0) { at--; strcpy(buf, hist[at]); } else { at = -1; buf[0] = 0; } }
        else if (c == K_BKSP) { if (len) buf[len - 1] = 0; }
        else if (c >= 32 && c < 127 && len < max - 1) { buf[len] = (char)c; buf[len + 1] = 0; }
    }
}
int ui_cmdline(gfx *g, const gfx *base, char *buf, int max, char (*hist)[80], int nhist)
{
    int r;
    ui_begin();
    r = ui_cmdline_(g, buf, max, hist, nhist);
    ui_end(g, base);
    return r;
}

void ui_textbox(gfx *g, const gfx *base, const char *title, const char *text)
{
    ui_begin();
    ui_textbox_(g, base, title, text);
    ui_end(g, base);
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
        "StarStereo 3.0\n"
        "for DOS\n"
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
    text_at(g, x + 24, y + 2 * h + 8, text + strlen("StarStereo 3.0\n"), 0, 8, C_INK);
    vga_show(g);
    if (!t0) return;                                   /* no BIOS clock here (a native build) */
    while (vga_ticks() - t0 < 45 && vga_ticks() >= t0) if (vga_keyready()) { vga_key(); break; }   /* 2.5 s, or a key */
}

/* ---- a script's parameters as a form (GCS.H): each field a row, its label left and its value right, under its group's
   heading; Up and Down (Tab) go from one to the next, typing changes it -- Space ticks a box, Left and Right go through
   a list, F2 looks for a file -- and the focused one's hint sits on the status line. Enter checks them all
   (gcs_field_check): one that's wrong says so and takes the cursor; all good, the script runs. Esc: it doesn't ---- */
static int form_(gfx *g, const gfx *base, const char *title, gcs_field *f, int n)
{
    int h = CH(g), t = TALL(g), w = g->w - (g->w >= 640 ? 64 : 16), rows = 0, i, cur = 0, c, x, y, lw, fx, fw;
    char err[160], st[200];
    const char *grp = "";
    for (i = 0; i < n; i++) { if (strcmp(f[i].group, grp)) { rows++; grp = f[i].group; } rows++; }
    x = (g->w - w) / 2; y = (g->h - (rows + 5) * h) / 2; if (y < h) y = h;
    lw = (w - 32) * 2 / 5; fx = x + 16 + lw; fw = w - 32 - lw;
    err[0] = 0;
    for (;;) {
        int ry = y + h + h / 2, len;
        gcs_field *F = &f[cur];
        ui_heal(g, base);
        ui_box(g, x, y, w, (rows + 5) * h, title);
        grp = "";
        for (i = 0; i < n; i++) {
            char v[80];
            int sel = i == cur, shown = fw / 8 - 2;
            if (strcmp(f[i].group, grp)) {                 /* the group's heading, and a rule under it */
                grp = f[i].group;
                g_text(g, x + 16, ry, grp, C_POLE, t);
                g_fill(g, x + 16 + 8 * ((int)strlen(grp) + 1), ry + h / 2, x + w - 17, ry + h / 2, C_DIM);
                ry += h;
            }
            g_text(g, x + 24, ry, f[i].label, C_INK, t);
            if (f[i].required && !f[i].value[0]) g_text(g, x + 16, ry, "*", C_POLE, t);
            g_fill(g, fx, ry, fx + fw - 1, ry + h - 1, sel ? C_BG : C_GRID);
            if (f[i].kind == GF_BOOL) sprintf(v, "[%c]", f[i].value[0] == 't' ? 'X' : ' ');
            else if (f[i].kind == GF_CHOOSE) sprintf(v, "%c %.60s %c", sel ? '<' : ' ', f[i].value, sel ? '>' : ' ');
            else { len = (int)strlen(f[i].value); strcpy(v, len > shown ? f[i].value + len - shown : f[i].value); }
            g_text(g, fx + 4, ry, v, C_INK, t);
            if (sel && f[i].kind != GF_BOOL && f[i].kind != GF_CHOOSE) {
                len = (int)strlen(v);
                g_fill(g, fx + 4 + 8 * len, ry + h - 3, fx + 11 + 8 * len, ry + h - 2, C_INK);
            }
            ry += h;
        }
        if (err[0]) g_text(g, x + 16, ry + h / 2, err, C_POLE, t);
        sprintf(st, "%.60s%s  Enter Run  Esc Cancel%s", F->hint[0] ? F->hint : F->kind == GF_BOOL ? "Space ticks it" : F->kind == GF_CHOOSE ? "Left Right choose" : "",
                F->hint[0] || F->kind == GF_BOOL || F->kind == GF_CHOOSE ? " " : "", F->kind == GF_FILE ? "  F2 Look" : "");
        ui_status(g, st);
        ui_flush(g);
        c = vga_key();
        len = (int)strlen(F->value);
        if (c == K_ESC) return 0;
        if (c == K_ENTER) {
            for (i = 0; i < n; i++) if (!gcs_field_check(&f[i], err, sizeof err)) { cur = i; break; }
            if (i == n) return 1;
            continue;
        }
        if (c == K_UP || c == K_STAB) { cur = (cur + n - 1) % n; err[0] = 0; }
        else if (c == K_DOWN || c == K_TAB) { cur = (cur + 1) % n; err[0] = 0; }
        else if (F->kind == GF_BOOL && (c == ' ' || c == K_LEFT || c == K_RIGHT)) strcpy(F->value, F->value[0] == 't' ? "false" : "true");
        else if (F->kind == GF_CHOOSE && F->nchoices && (c == ' ' || c == K_LEFT || c == K_RIGHT)) {
            int k;
            for (k = 0; k < F->nchoices && strcmp(F->choices[k], F->value); k++) ;
            k = c == K_LEFT ? (k + F->nchoices - 1) % F->nchoices : (k + 1) % F->nchoices;
            strcpy(F->value, F->choices[k]);
        }
        else if (F->kind == GF_FILE && c == K_F2) {
            char p[160];
            strcpy(p, F->value);
            ui_end(g, base); ui_begin();
            if (browse(g, base, F->label, p, 0)) strcpy(F->value, p);
        }
        else if (F->kind != GF_BOOL && F->kind != GF_CHOOSE) {
            if (c == K_BKSP) { if (len) F->value[len - 1] = 0; }
            else if (c >= 32 && c < 127 && len < (int)sizeof F->value - 1) { F->value[len] = (char)c; F->value[len + 1] = 0; }
        }
    }
}
int ui_form(gfx *g, const gfx *base, const char *title, gcs_field *f, int n)
{
    int r;
    ui_begin();
    r = form_(g, base, title, f, n);
    ui_end(g, base);
    return r;
}
