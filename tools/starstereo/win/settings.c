/*
 * SETTINGS.C -- STAR93.INI: what StarStereo 93 remembers between runs (the
 * projection, smooth lines, the bars, where the window was, the files opened
 * last). One private INI through the profile calls every Windows has:
 *
 *   STAR93.INI beside STAR93.EXE      if there is one: the portable way -- the
 *                                     program and what it remembers on a
 *                                     stick, nothing left on the machine
 *                                     (make an empty one to start it)
 *   %APPDATA%\StarStereo\STAR93.INI   where APPDATA names a folder (2000 on --
 *                                     nothing written into Windows' own folders
 *                                     there, and an MSIX package redirects it)
 *   <Windows directory>\STAR93.INI    on 3.1, 95, 98 and NT 4, as programs of
 *                                     the day did
 *
 * No registry: 3.1's holds only file associations.
 *
 * On Windows NT the INI is a Unicode one (UTF-16, as Notepad saves it): NT's profile calls keep its values whole
 * then -- a path under a Chinese user name, a Polish town's folder. An 8-bit one from before is made Unicode the
 * first time (its UTF-8 read as UTF-8, the rest as the code page's). 3.1 and 95 keep the 8-bit INI of their day.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "app.h"
#include "settings.h"
#include "fileio.h"

static char ini[260];
#define SECTION "StarStereo"

void ini_open(void)
{
    char a[260];
    DWORD n;
    if (GetModuleFileName(NULL, ini, sizeof ini - 16)) {    /* beside the program, if it is there: portable */
        char *b = strrchr(ini, '\\');
        DWORD at;
        if (b) {
            strcpy(b + 1, "STAR93.INI");
            at = GetFileAttributes(ini);
            if (at != 0xFFFFFFFFUL && !(at & FILE_ATTRIBUTE_DIRECTORY)) return;
        }
    }
    n = GetEnvironmentVariable("APPDATA", a, sizeof a);
    if (n && n < sizeof a - 32 && GetFileAttributes(a) != 0xFFFFFFFFUL && (GetFileAttributes(a) & FILE_ATTRIBUTE_DIRECTORY)) {
        sprintf(ini, "%s\\StarStereo", a);
        CreateDirectory(ini, NULL);                      /* (there already: no harm) */
        strcat(ini, "\\STAR93.INI");
    } else {
        GetWindowsDirectory(ini, sizeof ini - 16);
        if (ini[strlen(ini) - 1] != '\\') strcat(ini, "\\");
        strcat(ini, "STAR93.INI");
    }
}
const char *ini_file(void) { return ini; }

/* NT: the INI as Unicode (made so, or turned so, once) and every profile call the Unicode one -- its path too */
void wide_to_8(const wchar_t *w, char *s, int size);
static wchar_t wini[MAX_PATH];
static int ini_wide(void)
{
    static int done;
    FILE *f;
    if (!wide_on()) return 0;
    if (done) return 1;
    done = 1;
    uni_to_w(ini, -1, wini, MAX_PATH);
    if ((f = file_open(ini, "rb")) != 0) {               /* there: Unicode already, or made so */
        long n;
        unsigned char *b;
        fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
        if (n >= 2 && n < 65536L && (b = (unsigned char *)malloc((size_t)n + 1)) != 0) {
            wchar_t *w;
            size_t got = fread(b, 1, (size_t)n, f);
            fclose(f); f = 0;
            b[got] = 0;
            if (!(b[0] == 0xFF && b[1] == 0xFE) && (w = (wchar_t *)malloc(((size_t)got + 2) * sizeof(wchar_t))) != 0) {
                int k;
                w[0] = 0xFEFF;
                k = uni_to_w((const char *)(b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF ? b + 3 : b), -1, w + 1, (int)got + 1);
                if ((f = file_open(ini, "wb")) != 0) { fwrite(w, sizeof(wchar_t), (size_t)k + 1, f); fclose(f); f = 0; }
                free(w);
            }
            free(b);
        }
        if (f) fclose(f);
        return 1;
    }
    if ((f = file_open(ini, "wb")) != 0) { static const wchar_t bom[] = { 0xFEFF, 0 }; fwrite(bom, sizeof(wchar_t), 1, f); fclose(f); }
    return 1;
}
static void wkey(const char *k, wchar_t *w) { uni_to_w(k, -1, w, 64); }
int ini_int(const char *key, int def)
{
    wchar_t k[64];
    if (!ini_wide()) return (int)GetPrivateProfileInt(SECTION, key, def, ini);
    wkey(key, k);
    return (int)GetPrivateProfileIntW(L"StarStereo", k, def, wini);
}
void ini_set_int(const char *key, int v) { char t[16]; sprintf(t, "%d", v); ini_set_str(key, t); }
void ini_str(const char *key, char *out, int size)
{
    wchar_t k[64], w[1024];
    if (!ini_wide()) { GetPrivateProfileString(SECTION, key, "", out, size, ini); return; }
    wkey(key, k);
    w[0] = 0;
    GetPrivateProfileStringW(L"StarStereo", k, L"", w, 1024, wini);
    wide_to_8(w, out, size);                             /* (a path, mostly: the code page's where it holds it, else UTF-8) */
}
void ini_set_str(const char *key, const char *v)
{
    wchar_t k[64], *w;
    size_t n;
    if (!ini_wide()) { WritePrivateProfileString(SECTION, key, v, ini); return; }
    wkey(key, k);
    n = strlen(v) + 1;
    if (!(w = (wchar_t *)malloc(n * sizeof(wchar_t)))) return;
    if (wide_has_utf8(v)) uni_to_w(v, -1, w, (int)n);    /* (as a path is read: UTF-8, else the code page's) */
    else { int m = MultiByteToWideChar(CP_ACP, 0, v, -1, w, (int)n); if (m < 1) w[0] = 0; }
    WritePrivateProfileStringW(L"StarStereo", k, w, wini);
    free(w);
}

/* the files opened last: Recent1..Recent4, newest first */
void ini_recent(int k, char *out, int size) { char key[12]; sprintf(key, "Recent%d", k + 1); ini_str(key, out, size); }
void ini_recent_add(const char *given)
{
    char list[NRECENT][260], key[12], path[260];
    int k, n = 0;
    LPSTR part;
    if (!GetFullPathName(given, sizeof path, path, &part)) strcpy(path, given);   /* (a full path: it opens from anywhere) */
    for (k = 0; k < NRECENT; k++) {
        ini_recent(k, list[n], sizeof list[n]);
        if (list[n][0] && lstrcmpi(list[n], path)) n++;  /* (the same file: moves to the top) */
    }
    ini_set_str("Recent1", path);
    for (k = 0; k < NRECENT - 1; k++) { sprintf(key, "Recent%d", k + 2); ini_set_str(key, k < n ? list[k] : ""); }
}
