/*
 * INSTALL.C -- STAR93 /INSTALL and /UNINSTALL. Nothing on the disks needs installing (each program is one file, which
 * runs from wherever it is); this is the convenience: the files copied into a folder, a group made for them -- by
 * Program Manager's own DDE, which every shell since Windows 3.1 still answers (Windows 11's makes a Start menu
 * folder of it) -- and, on Windows 2000 and later, an entry in the list of programs that can be removed.
 *
 * What is on the disks is in PACKING.LST, beside STAR93.EXE:
 *     ; a comment
 *     disk 1 Windows          (each disk of the set: its number, what it holds)
 *     STAR93.EXE 1 windows    (a file: the disk it is on, its part -- windows: always; dos: if asked for)
 * A set of more than one disk is installed from the installed copy: STAR93.EXE copies the first disk, then runs
 * itself from the hard disk (/INSTALL-FROM) to ask for the others -- a program running from a floppy can't let the
 * floppy go.
 *
 * /UNINSTALL takes away what PACKING.LST (kept in the folder) says was put there, the group, the entry, and -- if
 * they are this copy's -- the .SSD files' association; anything else in the folder is yours, and stays.
 */
#include <windows.h>
#include <ddeml.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fileio.h"
#include "app.h"
#include "resource.h"

#define GROUP "StarStereo"
#define UNKEY "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\StarStereo"
#define MAXF 64

static struct { char name[16]; int disk, dos; } files[MAXF];
static int nfiles, ndisks;
static char disk_what[9][60];
static char src[MAX_PATH], dest[MAX_PATH];
static int want_dos = 1, want_group = 1;

/* ---- small things ---- */
static int newer_windows(void) { DWORD v = GetVersion(); return !(v & 0x80000000UL) && (v & 0xFF) >= 5; }   /* NT 5 on */
static void dir_of(const char *path, char *dir)
{
    char *s;
    strcpy(dir, path);
    if ((s = strrchr(dir, '\\')) != 0) s[1] = 0; else dir[0] = 0;
}
static void join(char *out, const char *dir, const char *name)
{
    size_t k = strlen(dir);
    strcpy(out, dir);
    if (k && dir[k - 1] != '\\') strcat(out, "\\");
    strcat(out, name);
}
static int exists(const char *p) { return GetFileAttributes(p) != (DWORD)-1; }
static void make_dirs(const char *d)                       /* d and every folder above it that isn't there */
{
    char t[MAX_PATH], *s;
    strcpy(t, d);
    for (s = t + 3; *s; s++) if (*s == '\\') { *s = 0; CreateDirectory(t, NULL); *s = '\\'; }
    CreateDirectory(t, NULL);
}
static int say(UINT icon, const char *fmt, const char *a, const char *b)
{
    char t[600];
    sprintf(t, fmt, a ? a : "", b ? b : "");
    return MessageBox(NULL, t, "StarStereo Setup", MB_OK | icon);
}

/* ---- PACKING.LST ---- */
static int read_list(const char *dir)
{
    char p[MAX_PATH], line[200], a[40], b[40], c[60];
    FILE *f;
    nfiles = 0; ndisks = 1;
    join(p, dir, "PACKING.LST");
    if (!(f = file_open(p, "r"))) return 0;
    while (fgets(line, sizeof line, f)) {
        int n;
        if (line[0] == ';' || line[0] == '\n' || line[0] == '\r') continue;
        c[0] = 0;
        n = sscanf(line, "%39s %39s %59[^\r\n]", a, b, c);
        if (n >= 2 && !lstrcmpi(a, "disk")) {
            int k = atoi(b);
            if (k >= 1 && k <= 8) { strncpy(disk_what[k], c, 59); if (k > ndisks) ndisks = k; }
        } else if (n >= 2 && nfiles < MAXF && strlen(a) < 16) {
            strcpy(files[nfiles].name, a);
            files[nfiles].disk = atoi(b) > 0 ? atoi(b) : 1;
            files[nfiles].dos = n >= 3 && !lstrcmpi(c, "dos");
            nfiles++;
        }
    }
    fclose(f);
    return nfiles > 0;
}
static void copy_list(const char *dir)                     /* PACKING.LST kept in the folder: what /UNINSTALL takes */
{
    char a[MAX_PATH], b[MAX_PATH];
    join(a, src, "PACKING.LST"); join(b, dir, "PACKING.LST");
    CopyFile(a, b, FALSE);
}

/* ---- Program Manager, by DDE (Windows 3.1 to 11) ---- */
static HDDEDATA CALLBACK dde_cb(UINT t, UINT f, HCONV c, HSZ a, HSZ b, HDDEDATA d, DWORD x, DWORD y)
{
    (void)t; (void)f; (void)c; (void)a; (void)b; (void)d; (void)x; (void)y;
    return 0;
}
/* (a name with a parenthesis in it ends the command early in Program Manager 3.1: none here, and every one quoted) */
static char dde_why[80];                                   /* (why Program Manager said no: for the last message) */
static int progman(const char *cmd)
{
    DWORD inst = 0;
    HSZ s;
    HCONV conv;
    UINT e;
    int ok = 0;
    if (wide_on() && wide_has_utf8(cmd)) {                 /* (NT, a path outside the code page: the command in Unicode --
                                                              DDEML hands it on to an 8-bit server converted) */
        wchar_t *w;
        int n = (int)strlen(cmd) + 1;
        if ((e = DdeInitializeW(&inst, (PFNCALLBACK)dde_cb, APPCMD_CLIENTONLY, 0)) != DMLERR_NO_ERROR) { sprintf(dde_why, "DDE didn't start (%04X)", e); return 0; }
        s = DdeCreateStringHandleW(inst, L"PROGMAN", CP_WINUNICODE);
        if ((conv = DdeConnect(inst, s, s, NULL)) != 0 && (w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t))) != 0) {
            n = uni_to_w(cmd, -1, w, n);
            ok = DdeClientTransaction((LPBYTE)w, (DWORD)(n + 1) * sizeof(wchar_t), conv, 0, 0, XTYP_EXECUTE, 15000, NULL) != 0;
            if (!ok) sprintf(dde_why, "Program Manager refused the group (%04X)", DdeGetLastError(inst));
            free(w);
        } else sprintf(dde_why, "Program Manager didn't answer (%04X)", DdeGetLastError(inst));
        if (conv) DdeDisconnect(conv);
        DdeFreeStringHandle(inst, s);
        DdeUninitialize(inst);
        return ok;
    }
    if ((e = DdeInitialize(&inst, (PFNCALLBACK)dde_cb, APPCMD_CLIENTONLY, 0)) != DMLERR_NO_ERROR) { sprintf(dde_why, "DDE didn't start (%04X)", e); return 0; }
    s = DdeCreateStringHandle(inst, "PROGMAN", CP_WINANSI);
    if ((conv = DdeConnect(inst, s, s, NULL)) != 0) {
        ok = DdeClientTransaction((LPBYTE)cmd, (DWORD)strlen(cmd) + 1, conv, 0, 0, XTYP_EXECUTE, 15000, NULL) != 0;
        if (!ok) sprintf(dde_why, "Program Manager refused the group (%04X)", DdeGetLastError(inst));
        DdeDisconnect(conv);
    } else sprintf(dde_why, "Program Manager didn't answer (%04X)", DdeGetLastError(inst));
    DdeFreeStringHandle(inst, s);
    DdeUninitialize(inst);
    return ok;
}
static int make_group(void)
{
    char c[1400], t[400], p[MAX_PATH];
    int k;
    sprintf(c, "[CreateGroup(%s)]", GROUP);
    join(p, dest, "STAR93.EXE"); sprintf(t, "[AddItem(\"%s\",\"StarStereo 93\")]", p); strcat(c, t);
    join(p, dest, "README.TXT"); if (exists(p)) { sprintf(t, "[AddItem(\"%s\",\"Read Me\")]", p); strcat(c, t); }
    for (k = 0; k < nfiles; k++)                          /* the DOS editions: a DOS box runs them on 3.1 and 9x (not 64-bit Windows) */
        if (files[k].dos && (GetVersion() & 0x80000000UL) && (!lstrcmpi(files[k].name, "STAR30.EXE") || !lstrcmpi(files[k].name, "STAR19.EXE"))) {
            join(p, dest, files[k].name);
            if (exists(p)) {
                sprintf(t, "[AddItem(\"%s\",\"%s\")]", p, !lstrcmpi(files[k].name, "STAR30.EXE") ? "StarStereo 3.0 for DOS" : "StarStereo 1.9, Field Edition");
                strcat(c, t);
            }
        }
    join(p, dest, "STAR93.EXE"); sprintf(t, "[AddItem(\"%s /UNINSTALL\",\"Remove StarStereo\",\"%s\",0)]", p, p); strcat(c, t);
    return progman(c);
}

/* ---- the entry in Windows' list of programs (2000 on; per user, so no administrator) ---- */
static void reg_set(HKEY k, const char *name, const char *v) { RegSetValueEx(k, name, 0, REG_SZ, (const BYTE *)v, (DWORD)strlen(v) + 1); }
static void make_entry(void)
{
    HKEY k;
    char p[MAX_PATH], t[MAX_PATH + 20];
    DWORD one = 1;
    if (!newer_windows() || RegCreateKeyEx(HKEY_CURRENT_USER, UNKEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) != ERROR_SUCCESS) return;
    join(p, dest, "STAR93.EXE");
    reg_set(k, "DisplayName", "StarStereo");
    reg_set(k, "DisplayIcon", p);
    reg_set(k, "Publisher", "Geoscientific Chaos Union");
    reg_set(k, "InstallLocation", dest);
    sprintf(t, "\"%s\" /UNINSTALL", p); reg_set(k, "UninstallString", t);
    RegSetValueEx(k, "NoModify", 0, REG_DWORD, (const BYTE *)&one, sizeof one);
    RegSetValueEx(k, "NoRepair", 0, REG_DWORD, (const BYTE *)&one, sizeof one);
    RegCloseKey(k);
}

/* ---- copying ---- */
static int copy_disk(int d)                                /* disk d's files (that are wanted) into dest; 0: stopped */
{
    char a[MAX_PATH], b[MAX_PATH], t[200];
    int k, first = -1;
    for (k = 0; k < nfiles; k++) if (files[k].disk == d && (want_dos || !files[k].dos)) { first = k; break; }
    if (first < 0) return 1;
    join(a, src, files[first].name);
    while (!exists(a)) {                                   /* (the disk that holds it: asked for) */
        sprintf(t, "Put disk %d (%s) in the drive, and choose OK.\n\nCancel leaves out what is on it.", d, disk_what[d]);
        if (MessageBox(NULL, t, "StarStereo Setup", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) return 1;
    }
    for (k = 0; k < nfiles; k++) {
        if (files[k].disk != d || (files[k].dos && !want_dos)) continue;
        join(a, src, files[k].name); join(b, dest, files[k].name);
        if (!lstrcmpi(files[k].name, "STAR93.INI") && exists(b)) continue;   /* (your settings, from before: kept) */
        if (!CopyFile(a, b, FALSE)) { say(MB_ICONSTOP, "%s could not be copied into %s.", files[k].name, dest); return 0; }
        SetFileAttributes(b, FILE_ATTRIBUTE_NORMAL);       /* (not read-only, as a floppy's may be) */
    }
    return 1;
}
static void finish(void)
{
    int grouped = want_group && make_group();
    char why[120];
    make_entry();
    sprintf(why, "\n\nNo group was made: %s.", dde_why);
    say(MB_ICONINFORMATION, "StarStereo is in %s.%s", dest, grouped ? (newer_windows() ? "\n\nIt is in the Start menu, under StarStereo." : "\n\nIts group is in Program Manager.") : want_group ? why : "");
}

/* ---- the dialog ---- */
static BOOL CALLBACK InstDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    (void)lp;
    switch (m) {
    case WM_INITDIALOG: {
        char t[160];
        int k, any_dos = 0;
        SetDlgItemText(d, IDC_IDEST, dest);
        for (k = 0; k < nfiles; k++) if (files[k].dos) any_dos = 1;
        CheckDlgButton(d, IDC_IDOS, any_dos && want_dos ? BST_CHECKED : BST_UNCHECKED);
        EnableWindow(GetDlgItem(d, IDC_IDOS), any_dos);
        CheckDlgButton(d, IDC_IGROUP, BST_CHECKED);
        SetDlgItemText(d, IDC_IGROUP, newer_windows() ? "&Shortcuts in the Start menu" : "A Program Manager &group");
        if (ndisks > 1) { sprintf(t, "The set is %d disks; Setup asks for each when it needs it.", ndisks); SetDlgItemText(d, IDC_INOTE, t); }
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            GetDlgItemText(d, IDC_IDEST, dest, sizeof dest);
            want_dos = IsDlgButtonChecked(d, IDC_IDOS) == BST_CHECKED;
            want_group = IsDlgButtonChecked(d, IDC_IGROUP) == BST_CHECKED;
            if (strlen(dest) < 3 || dest[1] != ':' || dest[2] != '\\') {
                MessageBox(d, "The folder: a whole path, with its drive (C:\\STAR93).", "StarStereo Setup", MB_OK | MB_ICONEXCLAMATION);
                return TRUE;
            }
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
    }
    return FALSE;
}

static void default_dest(void)
{
    char t[MAX_PATH];
    if (newer_windows() && GetEnvironmentVariable("LOCALAPPDATA", t, sizeof t) && t[0]) join(dest, t, "Programs\\StarStereo");
    else strcpy(dest, "C:\\STAR93");
}

static int install(void)
{
    char me[MAX_PATH], inst[MAX_PATH], cmd[3 * MAX_PATH];
    int d;
    GetModuleFileName(NULL, me, sizeof me); dir_of(me, src);
    if (!read_list(src)) { say(MB_ICONSTOP, "There is no PACKING.LST beside STAR93.EXE, so Setup can't tell what to copy.%s", 0, 0); return 1; }
    default_dest();
    if (app_dialog(IDD_INSTALL, (DLGPROC)InstDlg) != 1) return 0;
    if (!lstrcmpi(src, dest) || (strlen(dest) + 1 == strlen(src) && !strnicmp(src, dest, strlen(dest)))) {
        say(MB_ICONEXCLAMATION, "StarStereo is already in %s.%s", dest, 0); return 1;
    }
    make_dirs(dest);
    if (!copy_disk(1)) return 1;
    copy_list(dest);
    if (ndisks > 1) {                                      /* the rest from the installed copy: the floppy let go */
        join(inst, dest, "STAR93.EXE");
        if (strchr(inst, ' ') || strchr(src, ' ')) sprintf(cmd, "\"%s\" /INSTALL-FROM \"%s\" %d %d", inst, src, want_dos, want_group);
        else sprintf(cmd, "%s /INSTALL-FROM %s %d %d", inst, src, want_dos, want_group);   /* (Windows 3.1 knows no quotes) */
        if (WinExec(cmd, SW_SHOWNORMAL) > 31) return 0;
        for (d = 2; d <= ndisks; d++) if (!copy_disk(d)) return 1;   /* (couldn't: on from here, then) */
    }
    finish();
    return 0;
}
static int install_from(const char *args)                  /* /INSTALL-FROM "A:\" DOS GROUP: the disks after the first */
{
    char me[MAX_PATH];
    const char *q = args;
    int d, k = 0;
    GetModuleFileName(NULL, me, sizeof me); dir_of(me, dest);
    if (strlen(dest) > 3) dest[strlen(dest) - 1] = 0;      /* (no trailing \) */
    while (*q == ' ') q++;
    if (*q == '"') { q++; while (*q && *q != '"' && k < MAX_PATH - 1) src[k++] = *q++; if (*q) q++; }
    else while (*q && *q != ' ' && k < MAX_PATH - 1) src[k++] = *q++;
    src[k] = 0;
    sscanf(q, "%d %d", &want_dos, &want_group);
    if (!read_list(dest)) return 1;
    for (d = 2; d <= ndisks; d++) if (!copy_disk(d)) return 1;
    finish();
    return 0;
}

/* ---- /UNINSTALL ---- */
static int uninstall(void)
{
    char me[MAX_PATH], dir[MAX_PATH], p[MAX_PATH], t[MAX_PATH * 2];
    int k, left = 0;
    HANDLE h;
    WIN32_FIND_DATA fd;
    GetModuleFileName(NULL, me, sizeof me); dir_of(me, dir);
    if (strlen(dir) > 3) dir[strlen(dir) - 1] = 0;         /* (C:\STAR93, as said -- not C:\STAR93\) */
    if (!read_list(dir)) { say(MB_ICONSTOP, "This copy of StarStereo wasn't installed by Setup (no PACKING.LST beside it): delete its folder to remove it.%s", 0, 0); return 1; }
    sprintf(t, "Remove StarStereo from %s?\n\nIts group, and the files Setup put there, go. Anything else in the folder is yours, and stays.", dir);
    if (MessageBox(NULL, t, "Remove StarStereo", MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
    sprintf(t, "[DeleteGroup(%s)]", GROUP); progman(t);
    if (newer_windows()) RegDeleteKey(HKEY_CURRENT_USER, UNKEY);
    if (assoc_supported() && assoc_state() == 1) { char m[120]; assoc_set(0, m); }
    for (k = 0; k < nfiles; k++) {
        if (!lstrcmpi(files[k].name, "STAR93.EXE")) continue;   /* (running: last) */
        join(p, dir, files[k].name); SetFileAttributes(p, FILE_ATTRIBUTE_NORMAL); DeleteFile(p);
    }
    join(p, dir, "PACKING.LST"); DeleteFile(p);
    join(p, dir, "STAR93.INI"); DeleteFile(p);
    join(p, dir, "*.*");                                    /* what is left besides us: yours */
    if ((h = FindFirstFile(p, &fd)) != INVALID_HANDLE_VALUE) {
        do if (fd.cFileName[0] != '.' && lstrcmpi(fd.cFileName, "STAR93.EXE")) left++; while (FindNextFile(h, &fd));
        FindClose(h);
    }
    if (newer_windows()) {                                 /* the program itself, once it has ended: cmd, a moment later */
        STARTUPINFO si;
        PROCESS_INFORMATION pi;
        char sys[MAX_PATH];
        GetSystemDirectory(sys, sizeof sys);
        sprintf(t, "\"%s\\cmd.exe\" /c ping -n 3 127.0.0.1 >nul & del /f /q \"%s\" & rmdir \"%s\"", sys, me, dir);
        memset(&si, 0, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
        if (CreateProcess(NULL, t, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, sys, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
        say(MB_ICONINFORMATION, left ? "StarStereo is removed. Your own files are still in %s." : "StarStereo is removed.%s", dir, 0);
    } else say(MB_ICONINFORMATION, "StarStereo is removed, but for STAR93.EXE itself, which was running: delete it, and the folder %s, to finish.%s", dir, 0);
    return 0;
}

/* the command line: /INSTALL, /INSTALL-FROM, /UNINSTALL -- what WinMain returns; -1: none of them, start as usual */
int install_cmdline(const char *cmd)
{
    const char *q;
    for (q = cmd; *q; q++) {
        if ((q != cmd && q[-1] != ' ') || (q[0] != '/' && q[0] != '-')) continue;
        if (!strnicmp(q + 1, "INSTALL-FROM", 12)) return install_from(q + 13);
        if (!strnicmp(q + 1, "INSTALL", 7) && (!q[8] || q[8] == ' ')) return install();
        if (!strnicmp(q + 1, "UNINSTALL", 9) && (!q[10] || q[10] == ' ')) return uninstall();
    }
    return -1;
}
