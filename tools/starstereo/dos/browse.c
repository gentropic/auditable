/*
 * BROWSE.C -- File > Open and Save as: a directory list to walk with the
 * arrows, the drives beside it, and a name line that takes a typed path or a
 * filter (*.CSV). DOS's own directory calls (_dos_findfirst / _dos_findnext).
 */
#include <string.h>
#include <stdlib.h>
#include "app.h"
#include "ui.h"

#ifdef __WATCOMC__
#include <dos.h>
#include <direct.h>

#define MAXE 512
typedef struct { char name[13]; long size; int dir; } entry;
static entry ent[MAXE];
static int nent;
static char drives[27];

static int upper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
/* DOS wildcards, one pattern: * and ? */
static int match(const char *p, const char *s)
{
    for (; *p; p++, s++) {
        if (*p == '*') { for (; *s; s++) if (match(p + 1, s)) return 1; return match(p + 1, s); }
        if (!*s || (*p != '?' && upper(*p) != upper(*s))) return 0;
    }
    return !*s;
}
static int wanted(const char *name, const char *filt)
{
    char one[16];
    int i;
    while (*filt) {                                      /* "*.DAT;*.CSV": any of them */
        for (i = 0; *filt && *filt != ';' && i < 15; i++) one[i] = *filt++;
        one[i] = 0;
        if (*filt == ';') filt++;
        if (match(one, name)) return 1;
    }
    return 0;
}
static int before(const entry *a, const entry *b)
{
    if (a->dir != b->dir) return a->dir;
    if (!strcmp(a->name, "..")) return 1;
    if (!strcmp(b->name, "..")) return 0;
    return strcmp(a->name, b->name) < 0;
}
static void list(const char *dir, const char *filt)
{
    struct find_t f;
    char pat[96];
    entry t;
    int i, j;
    nent = 0;
    sprintf(pat, "%s*.*", dir);
    if (_dos_findfirst(pat, _A_NORMAL | _A_SUBDIR | _A_RDONLY | _A_ARCH, &f) == 0) {
        do {
            if (!strcmp(f.name, ".") || (!strcmp(f.name, "..") && strlen(dir) <= 3)) continue;   /* (DOSBox reports .. at a root) */
            if (nent >= MAXE) break;
            if (f.attrib & _A_SUBDIR) { strcpy(ent[nent].name, f.name); ent[nent].dir = 1; ent[nent].size = 0; nent++; }
            else if (wanted(f.name, filt)) { strcpy(ent[nent].name, f.name); ent[nent].dir = 0; ent[nent].size = (long)f.size; nent++; }
        } while (_dos_findnext(&f) == 0);
    }
    for (i = 1; i < nent; i++) {                         /* insertion sort: folders first, then names */
        t = ent[i];
        for (j = i; j > 0 && before(&t, &ent[j - 1]); j--) ent[j] = ent[j - 1];
        ent[j] = t;
    }
}
static void find_drives(void)
{
    unsigned now, d, got, nd = 0, k = 0;
    _dos_getdrive(&now);
    for (d = 3; d <= 26; d++) {                          /* C: to Z: -- set it, and see if it took */
        _dos_setdrive(d, &nd);
        _dos_getdrive(&got);
        if (got == d) drives[k++] = (char)('A' + d - 1);
    }
    _dos_setdrive(now, &nd);
    drives[k] = 0;
}
static int exists(const char *path) { struct find_t f; return _dos_findfirst(path, _A_NORMAL | _A_RDONLY | _A_ARCH, &f) == 0; }

static int browse_(gfx *g, const gfx *base, const char *title, char *path, int save)
{
    char dir[80], filt[40] = "*.DAT;*.CSV;*.TXT", name[80], info[90], *p;
    int h = g->w >= 640 ? 16 : 9, t = g->w >= 640, w, x, y, rows, top = 0, sel = 0, dsel = 0, focus = save ? 0 : 1;
    int c, i, k, lw, dx, letter;
    /* where to start: the file's folder, else the current one */
    if (path[0] && (p = strrchr(path, '\\')) != 0) { k = (int)(p - path) + 1; memcpy(dir, path, (size_t)k); dir[k] = 0; strcpy(name, p + 1); }
    else { if (!getcwd(dir, sizeof dir - 2)) strcpy(dir, "C:\\"); if (dir[strlen(dir) - 1] != '\\') strcat(dir, "\\"); strcpy(name, path); }
    if (!save) name[0] = 0;
    /* DOSBox keeps a copy of each directory, and doesn't see files put on its drives from outside (the page's
       "insert a file", a mounted folder). Its shell's RESCAN refreshes them; on a real DOS machine there is no
       RESCAN, and the complaint goes to NUL */
    system("RESCAN > NUL");
    find_drives();
    for (i = 0; drives[i]; i++) if (drives[i] == upper(dir[0])) dsel = i;
    list(dir, filt);
    w = t ? 560 : 312; rows = t ? 18 : 17;
    x = (g->w - w) / 2; y = (g->h - (rows + 7) * h) / 2;
    lw = w - (t ? 120 : 72); dx = x + lw;
    for (;;) {
        if (sel >= nent) sel = nent ? nent - 1 : 0;
        if (sel < top) top = sel;
        if (sel >= top + rows) top = sel - rows + 1;
        ui_heal(g, base);
        ui_box(g, x, y, w, (rows + 7) * h, title);
        /* the name line */
        g_text(g, x + 16, y + h, "Name", focus == 0 ? C_POLE : C_INK, t);
        g_fill(g, x + 64, y + h, x + w - 17, y + 2 * h - 1, focus == 0 ? C_BG : C_GRID);
        g_text(g, x + 68, y + h, name[0] ? name : (focus == 0 ? "" : filt), C_INK, t);
        if (focus == 0) g_fill(g, x + 68 + 8 * (int)strlen(name), y + 2 * h - 3, x + 75 + 8 * (int)strlen(name), y + 2 * h - 2, C_INK);
        /* the list */
        g_text(g, x + 16, y + 2 * h + 4, dir, C_INK, t);
        g_rect(g, x + 12, y + 3 * h + 2, dx - 8, y + (rows + 3) * h + 6, focus == 1 ? C_BAR : C_INK);
        for (i = 0; i < rows && top + i < nent; i++) {
            entry *e = &ent[top + i];
            int yy = y + 3 * h + 4 + i * h;
            char s[40];
            if (e->dir) sprintf(s, "%s\\", e->name); else sprintf(s, t ? "%-12s %9ld" : "%-12s", e->name, e->size);
            if (top + i == sel) g_fill(g, x + 14, yy, dx - 10, yy + h - 1, focus == 1 ? C_BAR : C_DIM);
            g_text(g, x + 18, yy, s, top + i == sel ? C_BARTXT : (e->dir ? C_LINE : C_INK), t);
        }
        if (!nent) g_text(g, x + 18, y + 3 * h + 4, "(nothing here)", C_DIM, t);
        /* the drives */
        g_text(g, dx, y + 2 * h + 4, "Drives", C_INK, t);
        g_rect(g, dx - 2, y + 3 * h + 2, x + w - 14, y + 3 * h + 6 + h * ((int)strlen(drives) + 0), focus == 2 ? C_BAR : C_INK);
        for (i = 0; drives[i]; i++) {
            char s[4];
            int yy = y + 3 * h + 4 + i * h;
            sprintf(s, "%c:", drives[i]);
            if (i == dsel) g_fill(g, dx, yy, x + w - 16, yy + h - 1, focus == 2 ? C_BAR : C_DIM);
            g_text(g, dx + 8, yy, s, i == dsel ? C_BARTXT : C_INK, t);
        }
        /* what is under the bar */
        info[0] = 0;
        if (nent && focus == 1) {
            if (ent[sel].dir) sprintf(info, "%s%s\\", dir, strcmp(ent[sel].name, "..") ? ent[sel].name : "..");
            else sprintf(info, "%s%s  %ld bytes", dir, ent[sel].name, ent[sel].size);
        }
        g_text(g, x + 16, y + (rows + 4) * h + 4, info, C_DIM, t);
        g_text(g, x + 16, y + (rows + 5) * h + 4, save ? "Type a name, or pick one" : "Enter opens  Backspace up  Tab moves", C_INK, 0);
        ui_status(g, "Arrows Choose  Enter Open  Tab Name/List/Drives  Backspace Up  Esc Cancel");
        ui_flush(g);
        c = vga_key();
        letter = c >= 'a' && c <= 'z' ? c - 32 : c;
        if (c == K_ESC) return 0;
        if (c == K_TAB) { focus = (focus + 1) % 3; continue; }
        if (c == K_STAB) { focus = (focus + 2) % 3; continue; }
        if (focus == 0) {                                /* the name line: a name, a path, a filter, a folder */
            if (c == K_BKSP) { k = (int)strlen(name); if (k) name[k - 1] = 0; }
            else if (c == K_DOWN) focus = 1;
            else if (c >= 32 && c < 127 && strlen(name) < 60) { k = (int)strlen(name); name[k] = (char)upper(c); name[k + 1] = 0; }
            else if (c == K_ENTER && name[0]) {
                char full[96];
                if (strchr(name, '*') || strchr(name, '?')) { strcpy(filt, name); name[0] = 0; list(dir, filt); sel = top = 0; focus = 1; continue; }
                if (name[1] == ':' || name[0] == '\\') strcpy(full, name); else sprintf(full, "%s%s", dir, name);
                k = (int)strlen(full);
                if (full[k - 1] == '\\' || (k == 2 && full[1] == ':')) {           /* a folder or a drive */
                    if (full[k - 1] != '\\') strcat(full, "\\");
                    strcpy(dir, full); name[0] = 0; list(dir, filt); sel = top = 0; focus = 1; continue;
                }
                if (save && exists(full) && ui_ask(g, base, "Save as", "That file is there already.\nReplace it?", "Yes|No") != 'y') continue;
                strcpy(path, full);
                return 1;
            }
            continue;
        }
        if (focus == 2) {                                /* the drives */
            k = (int)strlen(drives);
            if (c == K_UP && dsel > 0) dsel--;
            else if (c == K_DOWN && dsel < k - 1) dsel++;
            else if (c == K_ENTER || (letter >= 'A' && letter <= 'Z' && strchr(drives, letter))) {
                if (c != K_ENTER) dsel = (int)(strchr(drives, letter) - drives);
                sprintf(dir, "%c:\\", drives[dsel]); list(dir, filt); sel = top = 0; focus = 1;
            }
            continue;
        }
        /* the list */
        if (c == K_UP && sel > 0) sel--;
        else if (c == K_DOWN && sel < nent - 1) sel++;
        else if (c == K_PGUP) { sel -= rows; if (sel < 0) sel = 0; }
        else if (c == K_PGDN) { sel += rows; if (sel > nent - 1) sel = nent - 1; }
        else if (c == K_HOME) sel = 0;
        else if (c == K_END) sel = nent - 1;
        else if (c == K_BKSP || (c == K_ENTER && nent && ent[sel].dir && !strcmp(ent[sel].name, ".."))) {
            k = (int)strlen(dir);                         /* up a folder */
            if (k > 3) { dir[k - 1] = 0; p = strrchr(dir, '\\'); if (p) p[1] = 0; list(dir, filt); sel = top = 0; }
        } else if (c == K_ENTER && nent) {
            if (ent[sel].dir) { strcat(dir, ent[sel].name); strcat(dir, "\\"); list(dir, filt); sel = top = 0; }
            else if (save) { strcpy(name, ent[sel].name); focus = 0; }
            else { sprintf(path, "%s%s", dir, ent[sel].name); return 1; }
        } else if (letter >= 'A' && letter <= 'Z') {     /* the next name with that letter */
            for (i = 1; i <= nent; i++) if (upper(ent[(sel + i) % nent].name[0]) == letter) { sel = (sel + i) % nent; break; }
        }
    }
}

int browse(gfx *g, const gfx *base, const char *title, char *path, int save)
{
    int r;
    ui_begin();
    r = browse_(g, base, title, path, save);
    ui_end(g, base);                                     /* the screen under the box, back */
    return r;
}

#else  /* the native build has no screen: there is nothing to browse */

int browse(gfx *g, const gfx *base, const char *title, char *path, int save)
{
    (void)g; (void)base; (void)title; (void)path; (void)save;
    return 0;
}

#endif
