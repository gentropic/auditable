/*
 * ASSOC.C -- .SSD files opened with StarStereo by a double click, offered on the File menu, never done silently. Per
 * user (HKEY_CURRENT_USER\Software\Classes: no administrator), so Windows 2000 and later only -- Windows 3.1's File
 * Manager has its own File > Associate, and 95/98 and NT 4 would need the machine's keys.
 *
 *   .ssd                        "StarStereo.Document"; OpenWithProgids: StarStereo.Document
 *   StarStereo.Document         "StarStereo document"; DefaultIcon; shell\open\command  "STAR93.EXE" "%1"
 *   .csv OpenWithProgids        StarStereo.Data  (in "Open with" -- never the default: a CSV is everyone's)
 *   StarStereo.Data             "Measurements (StarStereo)"; DefaultIcon; shell\open\command
 *
 * The command names this copy of STAR93.EXE: moved or copied elsewhere, the menu says the files open with another
 * copy, and choosing it again makes them this one's. Undone, exactly these keys go (.ssd's own only if it is still
 * ours). Explorer is told either way (SHChangeNotify).
 */
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <string.h>
#include "app.h"

#define CLASSES "Software\\Classes\\"

int assoc_supported(void)                                /* Windows NT 5 (2000) and later: not 9x, not Win32s, not NT 4 */
{
    DWORD v = GetVersion();
    return !(v & 0x80000000UL) && (v & 0xFF) >= 5;
}

static char exe_for[MAX_PATH];                           /* (Setup: the installed copy's, not the one running) */
void assoc_for(const char *exe) { strncpy(exe_for, exe ? exe : "", MAX_PATH - 1); }
static void exe_path(char *p, int size)
{
    if (exe_for[0]) { strncpy(p, exe_for, (size_t)size - 1); p[size - 1] = 0; return; }
    if (!GetModuleFileName(NULL, p, (DWORD)size)) p[0] = 0;
}
static void open_command(char *t) { char p[MAX_PATH]; exe_path(p, sizeof p); sprintf(t, "\"%s\" \"%%1\"", p); }

static int set_value(const char *key, const char *name, const char *val)
{
    HKEY k;
    LONG r;
    char path[300];
    sprintf(path, CLASSES "%s", key);
    if (RegCreateKeyEx(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) != ERROR_SUCCESS) return 0;
    r = RegSetValueEx(k, name, 0, REG_SZ, (const BYTE *)val, (DWORD)strlen(val) + 1);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}
static int get_value(const char *key, const char *name, char *out, DWORD size)
{
    HKEY k;
    LONG r;
    DWORD type;
    char path[300];
    out[0] = 0;
    sprintf(path, CLASSES "%s", key);
    if (RegOpenKeyEx(HKEY_CURRENT_USER, path, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return 0;
    r = RegQueryValueEx(k, name, NULL, &type, (BYTE *)out, &size);
    RegCloseKey(k);
    return r == ERROR_SUCCESS && type == REG_SZ;
}
static void del_value(const char *key, const char *name)
{
    HKEY k;
    char path[300];
    sprintf(path, CLASSES "%s", key);
    if (RegOpenKeyEx(HKEY_CURRENT_USER, path, 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return;
    RegDeleteValue(k, name);
    RegCloseKey(k);
}
static void del_key(const char *key) { char path[300]; sprintf(path, CLASSES "%s", key); RegDeleteKey(HKEY_CURRENT_USER, path); }
static int key_empty(const char *key)                    /* no subkeys, no values */
{
    HKEY k;
    DWORD nk = 0, nv = 0;
    char path[300];
    sprintf(path, CLASSES "%s", key);
    if (RegOpenKeyEx(HKEY_CURRENT_USER, path, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return 0;
    RegQueryInfoKey(k, NULL, NULL, NULL, &nk, NULL, NULL, &nv, NULL, NULL, NULL, NULL);
    RegCloseKey(k);
    return nk == 0 && nv == 0;
}
static void del_class(const char *cls)                   /* a class's keys, the deepest first (RegDeleteKey doesn't recurse on NT) */
{
    static const char *const SUB[] = { "\\shell\\open\\command", "\\shell\\open", "\\shell", "\\DefaultIcon", "" };
    char t[120];
    int k;
    for (k = 0; k < 5; k++) { sprintf(t, "%s%s", cls, SUB[k]); del_key(t); }
}

/* 0 not registered; 1 registered to this copy; 2 to another copy (its command names another STAR93.EXE) */
int assoc_state(void)
{
    char have[600], want[600], cls[64];
    if (!assoc_supported()) return 0;
    if (!get_value(".ssd", "", cls, sizeof cls) || strcmp(cls, "StarStereo.Document")) return 0;
    if (!get_value("StarStereo.Document\\shell\\open\\command", "", have, sizeof have)) return 0;
    open_command(want);
    return lstrcmpi(have, want) ? 2 : 1;
}

static int make_class(const char *cls, const char *desc)
{
    char cmd[600], icon[MAX_PATH + 8], p[MAX_PATH], t[120];
    open_command(cmd);
    exe_path(p, sizeof p); sprintf(icon, "\"%s\",0", p);
    if (!set_value(cls, "", desc)) return 0;
    sprintf(t, "%s\\DefaultIcon", cls); if (!set_value(t, "", icon)) return 0;
    sprintf(t, "%s\\shell\\open\\command", cls); return set_value(t, "", cmd);
}

/* on: .SSD files this copy's, and it in CSV's "Open with"; off: those keys gone. 1 done; 0 (msg why) */
int assoc_set(int on, char *msg)
{
    char cls[64];
    if (!assoc_supported()) { strcpy(msg, "this needs Windows 2000 or later (on Windows 3.1: File Manager's File > Associate)"); return 0; }
    if (on) {
        if (!make_class("StarStereo.Document", "StarStereo document") || !make_class("StarStereo.Data", "Measurements (StarStereo)")
            || !set_value(".ssd", "", "StarStereo.Document") || !set_value(".ssd\\OpenWithProgids", "StarStereo.Document", "")
            || !set_value(".csv\\OpenWithProgids", "StarStereo.Data", "")) {
            strcpy(msg, "couldn't write the registry (your user's classes): nothing changed");
            assoc_set(0, cls);
            return 0;
        }
        strcpy(msg, ".SSD files open with StarStereo now (this copy); CSV files have it under Open with");
    } else {
        del_value(".csv\\OpenWithProgids", "StarStereo.Data");
        if (key_empty(".csv\\OpenWithProgids")) del_key(".csv\\OpenWithProgids");
        if (key_empty(".csv")) del_key(".csv");
        del_value(".ssd\\OpenWithProgids", "StarStereo.Document");
        if (key_empty(".ssd\\OpenWithProgids")) del_key(".ssd\\OpenWithProgids");
        if (get_value(".ssd", "", cls, sizeof cls) && !strcmp(cls, "StarStereo.Document")) del_value(".ssd", "");
        if (key_empty(".ssd")) del_key(".ssd");
        del_class("StarStereo.Document");
        del_class("StarStereo.Data");
        strcpy(msg, ".SSD files no longer open with StarStereo; it is out of CSV's Open with");
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    return 1;
}
