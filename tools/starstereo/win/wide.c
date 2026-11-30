/*
 * WIDE.C -- Unicode file names on Windows NT (FILEIO.H). The program's strings stay 8-bit; a path that the code page
 * can't hold -- a CJK folder, a Polish town on a Brazilian machine -- is kept in UTF-8, got that way from where paths
 * come in (the command line, the Open and Save dialogs, a drop: their ...W forms) and opened by its Unicode name.
 *
 * Only on NT: Windows 9x exports the ...W functions as stubs that fail, and Win32s has them only to link -- so the
 * choice is by GetVersion, never by "the function is there". Elsewhere, and for a path that is plain or not UTF-8,
 * everything is the ...A way as ever.
 *
 * On screen the windows are 8-bit too: ui_text turns UTF-8 into the code page there (what it lacks shows as ?), so a
 * name opens and saves whole and shows as well as the screen can -- on every Windows, Win32s and 9x too (a file saved
 * as UTF-8 by Excel has its headers and labels in it, whatever reads it). The UTF-8 is decoded here, not by Windows (NT 3.51
 * has no CP_UTF8).
 */
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fileio.h"
#include "app.h"

int wide_on(void) { static int v = -1; if (v < 0) v = !(GetVersion() & 0x80000000UL); return v; }

/* one character of UTF-8 at s: its code (a 16-bit one: past the BMP, '?'), its length; 0 if s isn't UTF-8 there */
static int utf8_at(const unsigned char *s, unsigned *cp)
{
    int n, k;
    unsigned long v;
    if (s[0] < 0x80) { *cp = s[0]; return 1; }
    n = s[0] >= 0xF0 && s[0] <= 0xF4 ? 4 : s[0] >= 0xE0 ? 3 : s[0] >= 0xC2 && s[0] < 0xE0 ? 2 : 0;
    if (!n) return 0;
    v = s[0] & (n == 2 ? 0x1F : n == 3 ? 0x0F : 0x07);
    for (k = 1; k < n; k++) { if ((s[k] & 0xC0) != 0x80) return 0; v = (v << 6) | (s[k] & 0x3F); }
    if ((n == 3 && v < 0x800) || (n == 4 && v < 0x10000UL)) return 0;
    *cp = v > 0xFFFF ? '?' : (unsigned)v;
    return n;
}
static int has_utf8(const char *s)                       /* some UTF-8 beyond ASCII, and nothing that isn't UTF-8 */
{
    const unsigned char *p = (const unsigned char *)s;
    unsigned cp;
    int k, high = 0;
    while (*p) { if (!(k = utf8_at(p, &cp))) return 0; if (k > 1) high = 1; p += k; }
    return high;
}
static int to_wide(const char *s, wchar_t *w, int size)
{
    const unsigned char *p = (const unsigned char *)s;
    unsigned cp;
    int n = 0, k;
    while (*p && n < size - 1) { if (!(k = utf8_at(p, &cp))) { cp = *p; k = 1; } w[n++] = (wchar_t)cp; p += k; }
    w[n] = 0;
    return n;
}
/* wide text as UTF-8 -- or, all of it in the code page, as the code page has it (a path that needn't be UTF-8 isn't) */
void wide_to_8(const wchar_t *w, char *s, int size)
{
    int n = 0, plain = 1;
    const wchar_t *q;
    BOOL lost = FALSE;
    for (q = w; *q; q++) if (*q >= 0x80) plain = 0;
    if (!plain && WideCharToMultiByte(CP_ACP, 0, w, -1, s, size, NULL, &lost) > 0 && !lost) return;
    for (; *w && n < size - 4; w++) {
        unsigned c = *w;
        if (c < 0x80) s[n++] = (char)c;
        else if (c < 0x800) { s[n++] = (char)(0xC0 | c >> 6); s[n++] = (char)(0x80 | (c & 0x3F)); }
        else { s[n++] = (char)(0xE0 | c >> 12); s[n++] = (char)(0x80 | (c >> 6 & 0x3F)); s[n++] = (char)(0x80 | (c & 0x3F)); }
    }
    s[n] = 0;
}

FILE *file_open(const char *path, const char *mode)
{
    wchar_t wp[MAX_PATH], wm[8];
    char b[300];
    if (file_box) { if (!file_box(path, b, sizeof b)) return 0; path = b; }   /* (a script running: its box, FILEIO.H) */
    if (!wide_on() || !has_utf8(path)) return fopen(path, mode);
    to_wide(path, wp, MAX_PATH); to_wide(mode, wm, 8);
    return _wfopen(wp, wm);
}
int file_remove(const char *path)
{
    wchar_t wp[MAX_PATH];
    char b[300];
    if (file_box) { if (!file_box(path, b, sizeof b)) return -1; path = b; }
    if (!wide_on() || !has_utf8(path)) return remove(path);
    to_wide(path, wp, MAX_PATH);
    return _wremove(wp);
}

/* UTF-8 in s made the code page's, in place, for an 8-bit window (what it lacks: ?). Text that isn't UTF-8 -- typed
   into a box, read from an old file -- is left as it is */
void ui_text(char *s)
{
    unsigned char *p = (unsigned char *)s, *o = (unsigned char *)s;
    unsigned cp;
    int k;
    while (*p) {                                         /* (every Windows: a UTF-8 file's names are as garbled on 3.1 as on NT) */
        if ((k = utf8_at(p, &cp)) > 1) {
            wchar_t w = (wchar_t)cp;
            char b[4];
            int m = WideCharToMultiByte(CP_ACP, 0, &w, 1, b, sizeof b, "?", NULL);
            if (m < 1 || m > k) { b[0] = '?'; m = 1; }
            memcpy(o, b, (size_t)m); o += m; p += k;
        } else *o++ = *p++;
    }
    *o = 0;
}
/* the clipboard's Unicode text (NT on): a cell's text -- UTF-8, or the code page's where it isn't (typed into a box) --
   as UTF-16 (n characters at most, with the 0); how many written, the 0 not counted */
int ui_to_wide(const char *s, wchar_t *w, int n)
{
    const unsigned char *p = (const unsigned char *)s;
    unsigned cp;
    int k, o = 0;
    while (*p && o < n - 1) {
        if ((k = utf8_at(p, &cp)) > 0) { w[o++] = (wchar_t)cp; p += k; continue; }
        if (MultiByteToWideChar(CP_ACP, 0, (const char *)p, 1, &w[o], 1) != 1) w[o] = '?';   /* (a code page byte) */
        o++; p++;
    }
    w[o] = 0;
    return o;
}
/* ... and back: Unicode from the clipboard as UTF-8 (size bytes at most, with the 0) */
void ui_from_wide(const wchar_t *w, char *s, int size)
{
    int o = 0;
    for (; *w; w++) {
        unsigned long v = (unsigned)*w;
        if (v >= 0xD800 && v < 0xDC00 && w[1] >= 0xDC00 && w[1] < 0xE000) { v = 0x10000UL + ((v - 0xD800) << 10) + (w[1] - 0xDC00); w++; }
        if (v < 0x80) { if (o + 1 >= size) break; s[o++] = (char)v; }
        else if (v < 0x800) { if (o + 2 >= size) break; s[o++] = (char)(0xC0 | v >> 6); s[o++] = (char)(0x80 | (v & 0x3F)); }
        else if (v < 0x10000UL) { if (o + 3 >= size) break; s[o++] = (char)(0xE0 | v >> 12); s[o++] = (char)(0x80 | ((v >> 6) & 0x3F)); s[o++] = (char)(0x80 | (v & 0x3F)); }
        else { if (o + 4 >= size) break; s[o++] = (char)(0xF0 | v >> 18); s[o++] = (char)(0x80 | ((v >> 12) & 0x3F)); s[o++] = (char)(0x80 | ((v >> 6) & 0x3F)); s[o++] = (char)(0x80 | (v & 0x3F)); }
    }
    s[o] = 0;
}
/* ... into another string */
const char *ui_copy(const char *s)
{
    static char t[4][300];
    static int k = 0;
    char *d = t[k = (k + 1) & 3];
    strncpy(d, s, sizeof t[0] - 1); d[sizeof t[0] - 1] = 0;
    ui_text(d);
    return d;
}

/* the command line, its arguments each quoted, in UTF-8 (NT: its Unicode one); else cmd as it is */
const char *wide_cmdline(const char *cmd)
{
    static char out[2048];
    LPWSTR *av;
    int ac, i, n = 0;
    if (!wide_on() || !(av = CommandLineToArgvW(GetCommandLineW(), &ac))) return cmd;
    for (i = 1; i < ac; i++) {                           /* (0 is the program) */
        char a[MAX_PATH * 3];
        wide_to_8(av[i], a, sizeof a);
        if (n + (int)strlen(a) + 4 >= (int)sizeof out) break;
        n += sprintf(out + n, strchr(a, ' ') ? "%s\"%s\"" : "%s%s", n ? " " : "", a);   /* (quoted only with a space in it: /RTF stays a switch) */
    }
    out[n] = 0;
    LocalFree(av);
    return out;
}

/* a dropped file's name, in UTF-8 when it needs it (NT); 0 if there is no such */
int wide_dropped(HDROP h, UINT k, char *p, int size)
{
    wchar_t w[MAX_PATH];
    if (!wide_on()) return DragQueryFile(h, k, p, (UINT)size) != 0;
    if (!DragQueryFileW(h, k, w, MAX_PATH)) return 0;
    wide_to_8(w, p, size);
    return 1;
}

/* GetOpenFileName / GetSaveFileName: on NT their Unicode forms, the name chosen back in UTF-8 when it needs it; else as
   ever. of as for the ...A call (its filter, title, default extension, the name to start with, in 8-bit) */
static void widen_list(const char *s, wchar_t *w, int size)   /* a filter: strings, each ending 0, the list ending 00 */
{
    int n = 0;
    while (*s && n < size - 2) {
        wchar_t one[300];
        int k = to_wide(s, one, 300);
        if (n + k + 2 >= size) break;
        memcpy(w + n, one, (size_t)(k + 1) * sizeof(wchar_t)); n += k + 1;
        s += strlen(s) + 1;
    }
    w[n] = 0;
}
int file_dialog(OPENFILENAME *of, int save)
{
    OPENFILENAMEW w;
    wchar_t file[MAX_PATH], filter[1024], title[200], ext[16];
    BOOL ok;
    if (!wide_on()) return save ? GetSaveFileName(of) : GetOpenFileName(of);
    memset(&w, 0, sizeof w);
    w.lStructSize = sizeof w; w.hwndOwner = of->hwndOwner; w.nFilterIndex = of->nFilterIndex; w.Flags = of->Flags;
    if (of->lpstrFilter) { widen_list(of->lpstrFilter, filter, 1024); w.lpstrFilter = filter; }
    if (of->lpstrTitle) { to_wide(of->lpstrTitle, title, 200); w.lpstrTitle = title; }
    if (of->lpstrDefExt) { to_wide(of->lpstrDefExt, ext, 16); w.lpstrDefExt = ext; }
    to_wide(of->lpstrFile ? of->lpstrFile : "", file, MAX_PATH);
    w.lpstrFile = file; w.nMaxFile = MAX_PATH;
    ok = save ? GetSaveFileNameW(&w) : GetOpenFileNameW(&w);
    if (!ok) return 0;
    wide_to_8(file, of->lpstrFile, (int)of->nMaxFile);
    of->nFilterIndex = w.nFilterIndex;
    return 1;
}
