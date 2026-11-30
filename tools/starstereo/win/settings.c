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
 */
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "settings.h"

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
int ini_int(const char *key, int def) { return (int)GetPrivateProfileInt(SECTION, key, def, ini); }
void ini_set_int(const char *key, int v) { char t[16]; sprintf(t, "%d", v); WritePrivateProfileString(SECTION, key, t, ini); }
void ini_str(const char *key, char *out, int size) { GetPrivateProfileString(SECTION, key, "", out, size, ini); }
void ini_set_str(const char *key, const char *v) { WritePrivateProfileString(SECTION, key, v, ini); }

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
