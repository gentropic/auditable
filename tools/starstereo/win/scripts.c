/*
 * SCRIPTS.C -- StarStereo 93's Scripts menu. Run a script... (the Open dialog), the last five run, My scripts (a
 * folder of your own) and Examples (the .GCS files beside the program), and Open my scripts folder.
 *
 * My scripts: STAR93.INI's ScriptsDir= if it says one -- a path, or a folder beside the program when it isn't whole
 * (ScriptsDir=SCRIPTS keeps a copy on a stick wholly on the stick) -- else Documents\StarStereo\Scripts, else (Windows
 * 3.1: no Documents) SCRIPTS beside the program. Made when first opened.
 *
 * Each script's line in the menu: its own `menu "label"` (GCS: a declaration, read by nothing else -- "Group/label"
 * puts it in a submenu of the group), else its first remark's title (# KAPPA.GCS -- what kappa looks like. ...: "What
 * kappa looks like"), else its name; its file name beside it. The folders are looked through when the menu opens,
 * never at the start.
 *
 * An example in a folder that can't be written to (the disk, a program's folder) is copied to My scripts\Examples
 * first and run there -- a script reads and writes in its own folder -- and a copy already there is left as it is
 * (yours, perhaps changed). Your own run where they are.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "resource.h"
#include "app.h"
#include "settings.h"
#include "fileio.h"

void wide_to_8(const wchar_t *w, char *s, int n);

#define NSCRIPTS 80                                     /* (menu lines: My scripts and Examples together) */
#define NRUN 5                                          /* (the last ones run: Script1..Script5) */
static char spath[NSCRIPTS][MAX_PATH];
static char sfrom[NSCRIPTS];                            /* 1: an example (copied before it runs, if need be) */
static int nscripts;

/* ---- folders ---- */
static void exe_dir(char *d)
{
    char *s;
    if (!GetModuleFileName(NULL, d, MAX_PATH)) { d[0] = 0; return; }
    if ((s = strrchr(d, '\\')) != NULL) *s = 0;
}
static void join(char *out, const char *dir, const char *name)
{
    size_t k = strlen(dir);
    sprintf(out, "%.*s%s%.*s", MAX_PATH - 40, dir, k && dir[k - 1] != '\\' ? "\\" : "", 38, name);
}
static void make_dirs(const char *d)                    /* d and every folder above it that isn't there */
{
    char t[MAX_PATH], *s;
    strncpy(t, d, MAX_PATH - 1); t[MAX_PATH - 1] = 0;
    for (s = t + 3; *s; s++) if (*s == '\\') { *s = 0; CreateDirectory(t, NULL); *s = '\\'; }
    CreateDirectory(t, NULL);
}
typedef BOOL (WINAPI *sfpw_fn)(HWND, LPWSTR, int, BOOL);
typedef BOOL (WINAPI *sfpa_fn)(HWND, LPSTR, int, BOOL);
static int documents(char *d)                           /* Documents (My Documents): 95, NT 4 on; 0 where there's none */
{
    HMODULE sh;
    if ((GetVersion() & 0xFF) < 4 || !(sh = LoadLibrary("SHELL32.DLL"))) return 0;
    if (wide_on()) {                                     /* (NT: a user's name in any alphabet -- UTF-8, as every path here) */
        sfpw_fn f = (sfpw_fn)GetProcAddress(sh, "SHGetSpecialFolderPathW");
        WCHAR w[MAX_PATH];
        if (f && f(NULL, w, 5 /* CSIDL_PERSONAL */, FALSE)) { wide_to_8(w, d, MAX_PATH); return d[0] != 0; }
    } else {
        sfpa_fn f = (sfpa_fn)GetProcAddress(sh, "SHGetSpecialFolderPathA");
        if (f && f(NULL, d, 5, FALSE)) return d[0] != 0;
    }
    return 0;
}
void scripts_mine(char *d)                              /* My scripts' folder (not made: scripts_open makes it) */
{
    char v[MAX_PATH], e[MAX_PATH], doc[MAX_PATH];
    ini_str("ScriptsDir", v, sizeof v);
    exe_dir(e);
    if (v[0]) {
        if (v[1] == ':' || (v[0] == '\\' && v[1] == '\\')) strcpy(d, v);   /* (a whole path: C:\..., \\server\...) */
        else join(d, e, v);                              /* (beside the program: a portable copy) */
        return;
    }
    if (documents(doc)) join(d, doc, "StarStereo\\Scripts");
    else join(d, e, "SCRIPTS");
}
static int writable(const char *dir)                    /* a file can be made there (not a disk's, not a locked folder) */
{
    char t[MAX_PATH];
    FILE *f;
    join(t, dir, "~STAR93W.TMP");
    if (!(f = file_open(t, "wb"))) return 0;
    fclose(f);
    DeleteFile(t);
    return 1;
}

/* ---- a script's line in the menu ---- */
static void label_of(const char *path, const char *name, char *out, int size)
{
    FILE *f = file_open(path, "rb");
    char line[200], *p, *q;
    int k;
    out[0] = 0;
    for (k = 0; f && k < 24 && fgets(line, sizeof line, f); k++) {
        for (p = line; *p == ' ' || *p == '\t'; p++) ;
        if (!strnicmp(p, "menu", 4) && (p[4] == ' ' || p[4] == '\t')) {   /* menu "label" */
            for (p += 4; *p == ' ' || *p == '\t'; p++) ;
            if (*p == '"' && (q = strchr(p + 1, '"')) != NULL) { sprintf(out, "%.*s", (int)(q - p - 1) < size - 1 ? (int)(q - p - 1) : size - 1, p + 1); break; }
        }
        if (!out[0] && *p == '#') {                     /* the first remark's title: after "--", to the first stop */
            char *t = strstr(p, "--");
            t = t ? t + 2 : p + 1;
            while (*t == ' ') t++;
            for (q = t; *q && *q != '\r' && *q != '\n'; q++) {
                if ((q[0] == '.' || q[0] == ':' || q[0] == ';') && (q[1] == ' ' || !q[1] || q[1] == '\r' || q[1] == '\n')) break;
                if (q[0] == '?' && (q[1] == ' ' || !q[1] || q[1] == '\r' || q[1] == '\n')) { q++; break; }
            }
            if (q - t > size - 1) q = t + size - 1;
            if (q > t) { sprintf(out, "%.*s", (int)(q - t), t); if (out[0] >= 'a' && out[0] <= 'z') out[0] -= 32; }
        }
    }
    if (f) fclose(f);
    if (!out[0]) sprintf(out, "%.*s", size - 1, name);
}

/* the folder's scripts into the submenu m, sorted by their lines; "Group/label" in a submenu of its group */
static void fill(HMENU m, const char *dir, int example)
{
    WIN32_FIND_DATA fd;
    HANDLE h;
    char pat[MAX_PATH], lab[NSCRIPTS][72];
    int idx[NSCRIPTS], n = 0, i, j, first = nscripts;
    while (GetMenuItemCount(m) > 0) DeleteMenu(m, 0, MF_BYPOSITION);
    join(pat, dir, "*.gcs");
    if ((h = FindFirstFile(pat, &fd)) != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || nscripts >= NSCRIPTS) continue;
            join(spath[nscripts], dir, fd.cFileName);
            sfrom[nscripts] = (char)example;
            label_of(spath[nscripts], fd.cFileName, lab[n], 48);
            sprintf(lab[n] + strlen(lab[n]), "\t%.20s", fd.cFileName);
            idx[n++] = nscripts++;
        } while (FindNextFile(h, &fd));
        FindClose(h);
    }
    for (i = 1; i < n; i++)                              /* (by their lines: a few dozen, insertion) */
        for (j = i; j > 0 && lstrcmpi(lab[j - 1], lab[j]) > 0; j--) {
            char t[72]; int x;
            strcpy(t, lab[j]); strcpy(lab[j], lab[j - 1]); strcpy(lab[j - 1], t);
            x = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = x;
        }
    for (i = 0; i < n; i++) {
        char *sl = strchr(lab[i], '/'), *tab = strchr(lab[i], '\t');
        UINT id = IDM_SCRIPT0 + idx[i];
        if (sl && (!tab || sl < tab)) {                  /* Group/label: into the group's submenu (made when first met) */
            char g[64];
            HMENU sub = 0;
            int k, c = GetMenuItemCount(m);
            sprintf(g, "%.*s", (int)(sl - lab[i]) < 63 ? (int)(sl - lab[i]) : 63, lab[i]);
            for (k = 0; k < c && !sub; k++) {
                char t[64];
                HMENU s2 = GetSubMenu(m, k);
                if (s2 && GetMenuString(m, k, t, sizeof t, MF_BYPOSITION) && !lstrcmpi(t, g)) sub = s2;
            }
            if (!sub) { sub = CreatePopupMenu(); AppendMenu(m, MF_POPUP | MF_STRING, (UINT)sub, g); }
            AppendMenu(sub, MF_STRING, id, sl + 1);
        } else AppendMenu(m, MF_STRING, id, lab[i]);
    }
    if (nscripts == first) AppendMenu(m, MF_STRING | MF_GRAYED, IDM_SCRNONE, example ? "(none beside the program)" : "(none yet: Open my scripts folder, and put some there)");
}
static HMENU sub_of(HMENU m, UINT first_id)             /* the submenu of m that holds the item first_id (or held it) */
{
    int k, c = GetMenuItemCount(m);
    for (k = 0; k < c; k++) { HMENU s = GetSubMenu(m, k); if (s && GetMenuState(s, first_id, MF_BYCOMMAND) != (UINT)-1) return s; }
    return 0;
}

/* a folder as the menu shows it: whole if short, else its drive and its last two folders (C:\...\StarStereo\Scripts) */
static void short_dir(const char *d, char *out)
{
    const char *s = d + strlen(d);
    int k = 0;
    if (strlen(d) <= 48) { strcpy(out, d); return; }
    while (s > d && k < 2) { s--; if (*s == '\\') k++; }
    sprintf(out, "%.2s\\...%.44s", d, s);
}
/* the Scripts menu, as it opens: the last ones run, My scripts, Examples */
void scripts_menu(HMENU sm)
{
    char mine[MAX_PATH], ex[MAX_PATH], p[MAX_PATH], key[12], t[MAX_PATH + 8];
    HMENU my = sub_of(sm, IDM_SCRMY), exm = sub_of(sm, IDM_SCREX);
    int k, n = 0;
    nscripts = 0;
    scripts_mine(mine); exe_dir(ex);
    if (my) { fill(my, mine, 0); AppendMenu(my, MF_SEPARATOR, 0, 0); short_dir(mine, t); AppendMenu(my, MF_STRING | MF_GRAYED, IDM_SCRMY, t); }
    if (exm) {
        if (lstrcmpi(mine, ex)) fill(exm, ex, 1);
        else { while (GetMenuItemCount(exm) > 0) DeleteMenu(exm, 0, MF_BYPOSITION); AppendMenu(exm, MF_STRING | MF_GRAYED, IDM_SCRNONE, "(the same folder as My scripts)"); }
        AppendMenu(exm, MF_SEPARATOR, 0, 0); short_dir(ex, t); AppendMenu(exm, MF_STRING | MF_GRAYED, IDM_SCREX, t);
    }
    for (k = 0; k < NRUN; k++) DeleteMenu(sm, IDM_SCRRUN0 + k, MF_BYCOMMAND);
    DeleteMenu(sm, IDM_SCRRUNSEP, MF_BYCOMMAND);
    for (k = NRUN - 1; k >= 0; k--) {                    /* (inserted before My scripts, the newest first) */
        const char *b;
        sprintf(key, "Script%d", k + 1); ini_str(key, p, sizeof p);
        if (!p[0]) continue;
        b = strrchr(p, '\\'); b = b ? b + 1 : p;
        sprintf(t, "&%d %.60s", k + 1, b);
        InsertMenu(sm, 1, MF_BYPOSITION | MF_STRING, IDM_SCRRUN0 + k, t);
        n++;
    }
    if (n) InsertMenu(sm, 1, MF_BYPOSITION | MF_SEPARATOR, IDM_SCRRUNSEP, 0);
    {   HMODULE sh = (GetVersion() & 0xFF) >= 4 ? GetModuleHandle("SHELL32.DLL") : 0;   /* (Windows 3.1: File Manager can't be sent there) */
        EnableMenuItem(sm, IDM_SCRDIR, MF_BYCOMMAND | (sh || (GetVersion() & 0xFF) >= 4 ? MF_ENABLED : MF_GRAYED)); }
}

/* a script run (the menu, or Run a script...): first in the last five */
void scripts_ran(const char *path)
{
    char list[NRUN][MAX_PATH], key[12], full[MAX_PATH];
    LPSTR part;
    int k, n = 0;
    if (!GetFullPathName(path, sizeof full, full, &part)) strcpy(full, path);
    for (k = 0; k < NRUN; k++) {
        sprintf(key, "Script%d", k + 1); ini_str(key, list[n], sizeof list[n]);
        if (list[n][0] && lstrcmpi(list[n], full)) n++;
    }
    ini_set_str("Script1", full);
    for (k = 0; k < NRUN - 1; k++) { sprintf(key, "Script%d", k + 2); ini_set_str(key, k < n ? list[k] : ""); }
}
static void run(const char *path, int example)
{
    char p[MAX_PATH], dir[MAX_PATH], q[MAX_PATH + 4], *s;
    strcpy(p, path);
    strcpy(dir, p); if ((s = strrchr(dir, '\\')) != NULL) *s = 0;
    if (example && !writable(dir)) {                     /* (a disk's example: run from a copy of yours) */
        char ed[MAX_PATH], to[MAX_PATH];
        scripts_mine(ed); join(ed, ed, "Examples"); make_dirs(ed);
        join(to, ed, strrchr(p, '\\') ? strrchr(p, '\\') + 1 : p);
        if (GetFileAttributes(to) == (DWORD)-1 && !CopyFile(p, to, TRUE)) { app_msgbox(frame, "The example couldn't be copied into My scripts\\Examples, to run there.", "Scripts", MB_OK | MB_ICONEXCLAMATION); return; }
        SetFileAttributes(to, FILE_ATTRIBUTE_NORMAL);
        strcpy(p, to);
    }
    if (GetFileAttributes(p) == (DWORD)-1) { app_msgbox(frame, "That script isn't there any more.", "Scripts", MB_OK | MB_ICONEXCLAMATION); return; }
    scripts_ran(p);
    sprintf(q, "\"%.*s\"", MAX_PATH - 2, p);
    con_run(q);
}

typedef HINSTANCE (WINAPI *sea_fn)(HWND, LPCSTR, LPCSTR, LPCSTR, LPCSTR, INT);
typedef HINSTANCE (WINAPI *sew_fn)(HWND, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, INT);
static void open_folder(void)
{
    char d[MAX_PATH];
    HMODULE sh = LoadLibrary("SHELL32.DLL");
    int ok = 0;
    scripts_mine(d); make_dirs(d);
    if (sh && wide_on()) {
        sew_fn f = (sew_fn)GetProcAddress(sh, "ShellExecuteW");
        WCHAR w[MAX_PATH];
        if (f && uni_to_w(d, -1, w, MAX_PATH) > 0) ok = (DWORD)f(frame, L"open", w, NULL, NULL, SW_SHOWNORMAL) > 32;
    } else if (sh) {
        sea_fn f = (sea_fn)GetProcAddress(sh, "ShellExecuteA");
        if (f) ok = (DWORD)f(frame, "open", d, NULL, NULL, SW_SHOWNORMAL) > 32;
    }
    if (!ok) { char m[MAX_PATH + 80]; sprintf(m, "My scripts are in %.*s.", MAX_PATH, d); app_msgbox(frame, m, "Scripts", MB_OK | MB_ICONINFORMATION); }
}

/* a command of the Scripts menu: 1 if it was one */
int scripts_command(int id)
{
    char key[12], p[MAX_PATH];
    if (id >= IDM_SCRIPT0 && id < IDM_SCRIPT0 + nscripts) { run(spath[id - IDM_SCRIPT0], sfrom[id - IDM_SCRIPT0]); return 1; }
    if (id >= IDM_SCRRUN0 && id < IDM_SCRRUN0 + NRUN) {
        sprintf(key, "Script%d", id - IDM_SCRRUN0 + 1); ini_str(key, p, sizeof p);
        if (p[0]) run(p, 0);
        return 1;
    }
    if (id == IDM_SCRDIR) { open_folder(); return 1; }
    return 0;
}
