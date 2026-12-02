/*
 * UNI.C -- where StarStereo 93's text meets Windows (UNI.H says how). On Windows NT each call is made in its Unicode
 * form: text in as UTF-16, text out as UTF-8, paths by their Unicode names, the windows Unicode windows (a window made
 * the 8-bit way keeps only what the code page holds, even sent Unicode: measured on Windows 11, 2026-12-02). On
 * Win32s and Windows 95 every call is the 8-bit one, as it always was -- the choice by GetVersion (WIDE.C's
 * wide_on), never by "the function is there": Win32s and 95 export the ...W names, as stubs that fail.
 * A part of StarStereo 93 for Windows.
 */
#define UNI_IMPL
#include <stdlib.h>
#include <string.h>
#include "app.h"

/* ---- the conversions ---- */

/* one UTF-8 character at s (at most n bytes): its code, its length; 0 if s isn't UTF-8 there */
static int u8_at(const unsigned char *s, int n, unsigned long *cp)
{
    int k, len;
    unsigned long v;
    if (n < 1) return 0;
    if (s[0] < 0x80) { *cp = s[0]; return 1; }
    len = s[0] >= 0xF0 && s[0] <= 0xF4 ? 4 : s[0] >= 0xE0 && s[0] < 0xF0 ? 3 : s[0] >= 0xC2 && s[0] < 0xE0 ? 2 : 0;
    if (!len || len > n) return 0;
    v = s[0] & (len == 2 ? 0x1F : len == 3 ? 0x0F : 0x07);
    for (k = 1; k < len; k++) { if ((s[k] & 0xC0) != 0x80) return 0; v = (v << 6) | (s[k] & 0x3F); }
    if ((len == 3 && (v < 0x800 || (v >= 0xD800 && v < 0xE000))) || (len == 4 && (v < 0x10000UL || v > 0x10FFFFUL))) return 0;
    *cp = v;
    return len;
}
static int all_utf8(const unsigned char *s, int n)
{
    unsigned long cp;
    int k;
    while (n > 0) { if (!(k = u8_at(s, n, &cp))) return 0; s += k; n -= k; }
    return 1;
}
int uni_to_w(const char *str, int n, wchar_t *w, int cap)
{
    const unsigned char *s = (const unsigned char *)str;
    unsigned long cp;
    int k, o = 0, whole;
    if (n < 0) n = (int)strlen(str);
    whole = all_utf8(s, n);
    if (!whole && !wide_on()) {                          /* (95, 3.1: 8-bit text is the code page's) */
        k = n ? MultiByteToWideChar(CP_ACP, 0, str, n, w, cap - 1) : 0;
        w[k > 0 ? k : 0] = 0;
        return k > 0 ? k : 0;
    }
    while (n > 0 && o < cap - 1) {
        if ((k = u8_at(s, n, &cp)) > 0 && (whole || k > 1 || cp < 0x80)) {
            if (cp >= 0x10000UL) {
                if (o + 2 > cap - 1) break;
                cp -= 0x10000UL; w[o++] = (wchar_t)(0xD800 + (cp >> 10)); w[o++] = (wchar_t)(0xDC00 + (cp & 0x3FF));
            } else w[o++] = (wchar_t)cp;
        } else {                                         /* (a byte that isn't UTF-8: the code page's) */
            k = 1;
            if (MultiByteToWideChar(CP_ACP, 0, (const char *)s, 1, &w[o], 1) != 1) w[o] = '?';
            o++;
        }
        s += k; n -= k;
    }
    w[o] = 0;
    return o;
}
int uni_from_w(const wchar_t *w, int n, char *s, int size)
{
    int o = 0, i = 0;
    if (n < 0) { n = 0; while (w[n]) n++; }
    for (; i < n; i++) {
        unsigned long v = (unsigned)w[i];
        if (v >= 0xD800 && v < 0xDC00 && i + 1 < n && w[i + 1] >= 0xDC00 && w[i + 1] < 0xE000) { v = 0x10000UL + ((v - 0xD800) << 10) + (w[i + 1] - 0xDC00); i++; }
        else if (v >= 0xD800 && v < 0xE000) v = '?';
        if (v < 0x80) { if (o + 1 >= size) break; s[o++] = (char)v; }
        else if (v < 0x800) { if (o + 2 >= size) break; s[o++] = (char)(0xC0 | v >> 6); s[o++] = (char)(0x80 | (v & 0x3F)); }
        else if (v < 0x10000UL) { if (o + 3 >= size) break; s[o++] = (char)(0xE0 | v >> 12); s[o++] = (char)(0x80 | ((v >> 6) & 0x3F)); s[o++] = (char)(0x80 | (v & 0x3F)); }
        else { if (o + 4 >= size) break; s[o++] = (char)(0xF0 | v >> 18); s[o++] = (char)(0x80 | ((v >> 12) & 0x3F)); s[o++] = (char)(0x80 | ((v >> 6) & 0x3F)); s[o++] = (char)(0x80 | (v & 0x3F)); }
    }
    if (size > 0) s[o] = 0;
    return o;
}
int uni_units(const char *str, int n)
{
    const unsigned char *s = (const unsigned char *)str;
    unsigned long cp;
    int k, u = 0;
    if (n < 0) n = (int)strlen(str);
    if (!wide_on()) return n;
    while (n > 0) { k = u8_at(s, n, &cp); if (k < 1) k = 1; u += k == 4 ? 2 : 1; s += k; n -= k; }
    return u;
}
int uni_offset(const char *str, int units)
{
    const unsigned char *s = (const unsigned char *)str;
    unsigned long cp;
    int k, n = (int)strlen(str), o = 0;
    if (!wide_on()) return units < n ? units : n;
    while (units > 0 && o < n) { k = u8_at(s + o, n - o, &cp); if (k < 1) k = 1; units -= k == 4 ? 2 : 1; o += k; }
    return o;
}
/* NT only: there the program's text is UTF-8 (typed, read, named); on 3.1 a last byte of 0xE9 is the code page's é */
void ui_trunc(char *str)
{
    unsigned char *s = (unsigned char *)str;
    int n = (int)strlen(str), b = n, want;
    if (!wide_on()) return;
    while (b > 0 && (s[b - 1] & 0xC0) == 0x80 && n - b < 3) b--;   /* (back to the last character's first byte) */
    if (b < 1 || s[b - 1] < 0xC2) return;
    want = s[b - 1] >= 0xF0 ? 4 : s[b - 1] >= 0xE0 ? 3 : 2;
    if (want > n - b + 1) s[b - 1] = 0;                 /* (its bytes run past the end: cut there by a copy) */
}

/* a string as UTF-16, malloc'd (0 for 0); n bytes of it (-1: all) */
static wchar_t *W_(const char *s, int n)
{
    wchar_t *w;
    if (!s) return 0;
    if (n < 0) n = (int)strlen(s);
    if (!(w = (wchar_t *)malloc(((size_t)n + 1) * sizeof(wchar_t)))) return 0;
    uni_to_w(s, n, w, n + 1);
    return w;
}
/* a name that may be a number (MAKEINTRESOURCE, an atom) */
#define IS_ORD(s) (((DWORD)(s) >> 16) == 0)
static LPCWSTR WN_(LPCSTR s, wchar_t **keep) { *keep = 0; if (IS_ORD(s)) return (LPCWSTR)s; return *keep = W_(s, -1); }
/* a path: UTF-8 by its Unicode name; else as the 8-bit call would read it (the code page's) */
static wchar_t *WP_(const char *p)
{
    wchar_t *w;
    int n;
    if (!p) return 0;
    n = (int)strlen(p);
    if (!(w = (wchar_t *)malloc(((size_t)n + 1) * sizeof(wchar_t)))) return 0;
    if (wide_has_utf8(p)) uni_to_w(p, n, w, n + 1);
    else { int k = MultiByteToWideChar(CP_ACP, 0, p, n, w, n); w[k > 0 ? k : 0] = 0; }
    return w;
}
void wide_to_8(const wchar_t *w, char *s, int size);   /* (WIDE.C: a path back, in the code page's where it holds it) */

/* ---- the windows ---- */

ATOM u_RegisterClass(const WNDCLASSA *c)
{
    WNDCLASSW w;
    wchar_t *a, *b;
    ATOM r;
    if (!wide_on()) return RegisterClassA(c);
    memcpy(&w, c, sizeof w);                             /* (the same layout, but for the two names) */
    w.lpszMenuName = WN_(c->lpszMenuName, &a);
    w.lpszClassName = WN_(c->lpszClassName, &b);
    r = RegisterClassW(&w);
    free(a); free(b);
    return r;
}
HWND u_CreateWindowEx(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h, HWND parent,
                      HMENU menu, HINSTANCE inst, LPVOID param)
{
    wchar_t *a, *b;
    HWND r;
    if (!wide_on()) return CreateWindowExA(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    r = CreateWindowExW(ex, WN_(cls, &a), title ? (b = W_(title, -1)) : (b = 0), style, x, y, w, h, parent, menu, inst, param);
    free(a); free(b);
    return r;
}
LRESULT CALLBACK u_DefWindowProc(HWND w, UINT m, WPARAM wp, LPARAM lp) { return wide_on() ? DefWindowProcW(w, m, wp, lp) : DefWindowProcA(w, m, wp, lp); }
LRESULT CALLBACK u_DefDlgProc(HWND w, UINT m, WPARAM wp, LPARAM lp) { return wide_on() ? DefDlgProcW(w, m, wp, lp) : DefDlgProcA(w, m, wp, lp); }
LRESULT u_CallWindowProc(WNDPROC p, HWND w, UINT m, WPARAM wp, LPARAM lp) { return wide_on() ? CallWindowProcW(p, w, m, wp, lp) : CallWindowProcA(p, w, m, wp, lp); }
LONG u_GetWindowLong(HWND w, int i) { return wide_on() ? GetWindowLongW(w, i) : GetWindowLongA(w, i); }
LONG u_SetWindowLong(HWND w, int i, LONG v) { return wide_on() ? SetWindowLongW(w, i, v) : SetWindowLongA(w, i, v); }
/* the dialogs: a resource's by its number (or name); a template made in memory as it is -- a template's strings are
   UTF-16 on every Windows */
INT_PTR u_DialogBoxParam(HINSTANCE inst, LPCSTR name, HWND parent, DLGPROC proc, LPARAM lp)
{
    wchar_t *a;
    INT_PTR r;
    if (!wide_on()) return DialogBoxParamA(inst, name, parent, proc, lp);
    r = DialogBoxParamW(inst, WN_(name, &a), parent, proc, lp);
    free(a);
    return r;
}
INT_PTR u_DialogBoxIndirectParam(HINSTANCE inst, LPCDLGTEMPLATEA t, HWND parent, DLGPROC proc, LPARAM lp)
{
    return wide_on() ? DialogBoxIndirectParamW(inst, (LPCDLGTEMPLATEW)t, parent, proc, lp) : DialogBoxIndirectParamA(inst, t, parent, proc, lp);
}
HWND u_CreateDialogParam(HINSTANCE inst, LPCSTR name, HWND parent, DLGPROC proc, LPARAM lp)
{
    wchar_t *a;
    HWND r;
    if (!wide_on()) return CreateDialogParamA(inst, name, parent, proc, lp);
    r = CreateDialogParamW(inst, WN_(name, &a), parent, proc, lp);
    free(a);
    return r;
}
HWND u_CreateDialogIndirectParam(HINSTANCE inst, LPCDLGTEMPLATEA t, HWND parent, DLGPROC proc, LPARAM lp)
{
    return wide_on() ? CreateDialogIndirectParamW(inst, (LPCDLGTEMPLATEW)t, parent, proc, lp) : CreateDialogIndirectParamA(inst, t, parent, proc, lp);
}

/* the messages: taken and handed on in Unicode, so a Unicode window gets its keys whole (an IME's characters too) */
BOOL u_GetMessage(LPMSG m, HWND w, UINT a, UINT b) { return wide_on() ? GetMessageW(m, w, a, b) : GetMessageA(m, w, a, b); }
BOOL u_PeekMessage(LPMSG m, HWND w, UINT a, UINT b, UINT rm) { return wide_on() ? PeekMessageW(m, w, a, b, rm) : PeekMessageA(m, w, a, b, rm); }
LRESULT u_DispatchMessage(const MSG *m) { return wide_on() ? DispatchMessageW(m) : DispatchMessageA(m); }
BOOL u_IsDialogMessage(HWND d, LPMSG m) { return wide_on() ? IsDialogMessageW(d, m) : IsDialogMessageA(d, m); }
int u_TranslateAccelerator(HWND w, HACCEL a, LPMSG m) { return wide_on() ? TranslateAcceleratorW(w, a, m) : TranslateAcceleratorA(w, a, m); }

/* a list's or a combo box's items: strings, or (owner-drawn without LBS_HASSTRINGS) numbers */
static int has_strings(HWND w, UINT m)
{
    LONG st = GetWindowLongW(w, GWL_STYLE);
    if (m >= LB_ADDSTRING && m <= LB_MSGMAX) return !(st & (LBS_OWNERDRAWFIXED | LBS_OWNERDRAWVARIABLE)) || (st & LBS_HASSTRINGS);
    return !(st & (CBS_OWNERDRAWFIXED | CBS_OWNERDRAWVARIABLE)) || (st & CBS_HASSTRINGS);
}
LRESULT u_SendMessage(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    wchar_t *t;
    LRESULT r;
    if (!wide_on()) return SendMessageA(w, m, wp, lp);
    switch (m) {
    case WM_SETTEXT: case EM_REPLACESEL:
        t = W_((const char *)lp, -1); r = SendMessageW(w, m, wp, (LPARAM)t); free(t); return r;
    case LB_ADDSTRING: case LB_INSERTSTRING: case LB_FINDSTRING: case LB_FINDSTRINGEXACT: case LB_SELECTSTRING:
    case CB_ADDSTRING: case CB_INSERTSTRING: case CB_FINDSTRING: case CB_FINDSTRINGEXACT: case CB_SELECTSTRING:
        if (!has_strings(w, m)) break;
        t = W_((const char *)lp, -1); r = SendMessageW(w, m, wp, (LPARAM)t); free(t); return r;
    case WM_GETTEXT:                                     /* (wp: the buffer's size in bytes) */
        if (!wp) return 0;
        if (!(t = (wchar_t *)malloc((size_t)wp * sizeof(wchar_t)))) return 0;
        t[0] = 0; SendMessageW(w, m, wp, (LPARAM)t);
        r = uni_from_w(t, -1, (char *)lp, (int)wp); free(t); return r;
    case LB_GETTEXT: case CB_GETLBTEXT: {                /* (the buffer's size unsaid: as the 8-bit call, the whole item) */
        LRESULT n;
        if (!has_strings(w, m)) break;
        n = SendMessageW(w, m == LB_GETTEXT ? LB_GETTEXTLEN : CB_GETLBTEXTLEN, wp, 0);
        if (n < 0 || !(t = (wchar_t *)malloc(((size_t)n + 1) * sizeof(wchar_t)))) return n < 0 ? n : -1;
        t[0] = 0; SendMessageW(w, m, wp, (LPARAM)t);
        r = uni_from_w(t, -1, (char *)lp, 4 * (int)n + 1); free(t); return r; }
    }
    return SendMessageW(w, m, wp, lp);
}
LRESULT u_SendDlgItemMessage(HWND d, int id, UINT m, WPARAM wp, LPARAM lp)
{
    if (!wide_on()) return SendDlgItemMessageA(d, id, m, wp, lp);
    return u_SendMessage(GetDlgItem(d, id), m, wp, lp);
}

/* ---- text ---- */

BOOL u_SetWindowText(HWND w, LPCSTR s)
{
    wchar_t *t;
    BOOL r;
    if (!wide_on()) return SetWindowTextA(w, s);
    t = W_(s ? s : "", -1); r = SetWindowTextW(w, t); free(t);
    return r;
}
int u_GetWindowText(HWND w, LPSTR s, int size)
{
    wchar_t *t;
    int n, r;
    if (!wide_on()) return GetWindowTextA(w, s, size);
    if (size < 1) return 0;
    n = GetWindowTextLengthW(w) + 1;
    if (!(t = (wchar_t *)malloc((size_t)n * sizeof(wchar_t)))) { s[0] = 0; return 0; }
    t[0] = 0; GetWindowTextW(w, t, n);
    r = uni_from_w(t, -1, s, size); free(t);
    return r;
}
int u_GetWindowTextLength(HWND w) { return wide_on() ? GetWindowTextLengthW(w) : GetWindowTextLengthA(w); }
BOOL u_SetDlgItemText(HWND d, int id, LPCSTR s) { return wide_on() ? u_SetWindowText(GetDlgItem(d, id), s) : SetDlgItemTextA(d, id, s); }
UINT u_GetDlgItemText(HWND d, int id, LPSTR s, int size)
{
    if (!wide_on()) return GetDlgItemTextA(d, id, s, size);
    if (!GetDlgItem(d, id)) { if (size > 0) s[0] = 0; return 0; }
    return (UINT)u_GetWindowText(GetDlgItem(d, id), s, size);
}
int u_MessageBox(HWND w, LPCSTR text, LPCSTR cap, UINT f)
{
    wchar_t *a, *b;
    int r;
    if (!wide_on()) return MessageBoxA(w, text, cap, f);
    a = W_(text, -1); b = W_(cap, -1);
    r = MessageBoxW(w, a, b, f);
    free(a); free(b);
    return r;
}
/* a menu item: a string unless it is a bitmap, owner-drawn, or a separator */
#define MENU_STR(f, s) (!((f) & (MF_BITMAP | MF_OWNERDRAW | MF_SEPARATOR)) && (s))
BOOL u_AppendMenu(HMENU m, UINT f, UINT_PTR id, LPCSTR s)
{
    wchar_t *t;
    BOOL r;
    if (!wide_on() || !MENU_STR(f, s)) return AppendMenuA(m, f, id, s);
    t = W_(s, -1); r = AppendMenuW(m, f, id, t); free(t);
    return r;
}
BOOL u_InsertMenu(HMENU m, UINT pos, UINT f, UINT_PTR id, LPCSTR s)
{
    wchar_t *t;
    BOOL r;
    if (!wide_on() || !MENU_STR(f, s)) return InsertMenuA(m, pos, f, id, s);
    t = W_(s, -1); r = InsertMenuW(m, pos, f, id, t); free(t);
    return r;
}
BOOL u_ModifyMenu(HMENU m, UINT pos, UINT f, UINT_PTR id, LPCSTR s)
{
    wchar_t *t;
    BOOL r;
    if (!wide_on() || !MENU_STR(f, s)) return ModifyMenuA(m, pos, f, id, s);
    t = W_(s, -1); r = ModifyMenuW(m, pos, f, id, t); free(t);
    return r;
}
int u_GetMenuString(HMENU m, UINT id, LPSTR s, int size, UINT f)
{
    wchar_t t[300];
    if (!wide_on()) return GetMenuStringA(m, id, s, size, f);
    t[0] = 0; GetMenuStringW(m, id, t, 300, f);
    return uni_from_w(t, -1, s, size);
}
int u_DrawText(HDC dc, LPCSTR s, int n, LPRECT r, UINT f)
{
    wchar_t *t;
    int h;
    if (!wide_on()) return DrawTextA(dc, s, n, r, f);
    t = W_(s, n);
    h = t ? DrawTextW(dc, t, -1, r, f & ~DT_MODIFYSTRING) : 0;
    free(t);
    return h;
}
BOOL u_TextOut(HDC dc, int x, int y, LPCSTR s, int n)
{
    wchar_t *t;
    BOOL r;
    if (!wide_on()) return TextOutA(dc, x, y, s, n);
    t = W_(s, n); r = t ? TextOutW(dc, x, y, t, (int)wcslen(t)) : FALSE; free(t);
    return r;
}
BOOL u_ExtTextOut(HDC dc, int x, int y, UINT o, const RECT *r, LPCSTR s, UINT n, const INT *dx)
{
    wchar_t *t;
    BOOL ok;
    if (!wide_on() || dx) return ExtTextOutA(dc, x, y, o, r, s, n, dx);   /* (advances per byte: the caller's 8-bit text) */
    t = W_(s, (int)n); ok = t ? ExtTextOutW(dc, x, y, o, r, t, (UINT)wcslen(t), NULL) : FALSE; free(t);
    return ok;
}
BOOL u_GetTextExtentPoint32(HDC dc, LPCSTR s, int n, LPSIZE z)
{
    wchar_t *t;
    BOOL r;
    if (!wide_on()) return GetTextExtentPointA(dc, s, n, z);   /* (Win32s: the 16-bit call underneath -- as the program always used) */
    t = W_(s, n); r = t ? GetTextExtentPoint32W(dc, t, (int)wcslen(t), z) : FALSE; free(t);
    return r;
}

/* ---- paths ---- */

#define BACK8(w, s, size) (wide_to_8((w), (s), (int)(size)), (DWORD)strlen(s))
DWORD u_GetModuleFileName(HMODULE h, LPSTR s, DWORD size)
{
    wchar_t w[MAX_PATH];
    if (!wide_on()) return GetModuleFileNameA(h, s, size);
    if (!GetModuleFileNameW(h, w, MAX_PATH)) { if (size) s[0] = 0; return 0; }
    return BACK8(w, s, size);
}
DWORD u_GetFullPathName(LPCSTR p, DWORD size, LPSTR s, LPSTR *part)
{
    wchar_t *a, w[MAX_PATH];
    LPWSTR wp;
    DWORD n;
    char *b;
    if (!wide_on()) return GetFullPathNameA(p, size, s, part);
    a = WP_(p);
    n = a ? GetFullPathNameW(a, MAX_PATH, w, &wp) : 0;
    free(a);
    if (!n || n >= MAX_PATH) { if (size) s[0] = 0; return 0; }
    n = BACK8(w, s, size);
    if (part) { b = strrchr(s, '\\'); *part = b ? b + 1 : s; }
    return n;
}
DWORD u_GetFileAttributes(LPCSTR p)
{
    wchar_t *a;
    DWORD r;
    if (!wide_on()) return GetFileAttributesA(p);
    a = WP_(p); r = a ? GetFileAttributesW(a) : 0xFFFFFFFFUL; free(a);
    return r;
}
BOOL u_SetFileAttributes(LPCSTR p, DWORD at)
{
    wchar_t *a;
    BOOL r;
    if (!wide_on()) return SetFileAttributesA(p, at);
    a = WP_(p); r = a ? SetFileAttributesW(a, at) : FALSE; free(a);
    return r;
}
BOOL u_CreateDirectory(LPCSTR p, LPSECURITY_ATTRIBUTES sa)
{
    wchar_t *a;
    BOOL r;
    if (!wide_on()) return CreateDirectoryA(p, sa);
    a = WP_(p); r = a ? CreateDirectoryW(a, sa) : FALSE; free(a);
    return r;
}
BOOL u_DeleteFile(LPCSTR p)
{
    wchar_t *a;
    BOOL r;
    if (!wide_on()) return DeleteFileA(p);
    a = WP_(p); r = a ? DeleteFileW(a) : FALSE; free(a);
    return r;
}
BOOL u_CopyFile(LPCSTR x, LPCSTR y, BOOL fail)
{
    wchar_t *a, *b;
    BOOL r;
    if (!wide_on()) return CopyFileA(x, y, fail);
    a = WP_(x); b = WP_(y);
    r = a && b ? CopyFileW(a, b, fail) : FALSE;
    free(a); free(b);
    return r;
}
static void find_back(const WIN32_FIND_DATAW *w, LPWIN32_FIND_DATAA d)
{
    d->dwFileAttributes = w->dwFileAttributes;
    d->ftCreationTime = w->ftCreationTime; d->ftLastAccessTime = w->ftLastAccessTime; d->ftLastWriteTime = w->ftLastWriteTime;
    d->nFileSizeHigh = w->nFileSizeHigh; d->nFileSizeLow = w->nFileSizeLow;
    d->dwReserved0 = w->dwReserved0; d->dwReserved1 = w->dwReserved1;
    wide_to_8(w->cFileName, d->cFileName, sizeof d->cFileName);
    wide_to_8(w->cAlternateFileName, d->cAlternateFileName, sizeof d->cAlternateFileName);
}
HANDLE u_FindFirstFile(LPCSTR p, LPWIN32_FIND_DATAA d)
{
    WIN32_FIND_DATAW w;
    wchar_t *a;
    HANDLE h;
    if (!wide_on()) return FindFirstFileA(p, d);
    a = WP_(p);
    h = a ? FindFirstFileW(a, &w) : INVALID_HANDLE_VALUE;
    free(a);
    if (h != INVALID_HANDLE_VALUE) find_back(&w, d);
    return h;
}
BOOL u_FindNextFile(HANDLE h, LPWIN32_FIND_DATAA d)
{
    WIN32_FIND_DATAW w;
    if (!wide_on()) return FindNextFileA(h, d);
    if (!FindNextFileW(h, &w)) return FALSE;
    find_back(&w, d);
    return TRUE;
}
DWORD u_GetTempPath(DWORD size, LPSTR s)
{
    wchar_t w[MAX_PATH];
    if (!wide_on()) return GetTempPathA(size, s);
    if (!GetTempPathW(MAX_PATH, w)) { if (size) s[0] = 0; return 0; }
    return BACK8(w, s, size);
}
UINT u_GetWindowsDirectory(LPSTR s, UINT size)
{
    wchar_t w[MAX_PATH];
    if (!wide_on()) return GetWindowsDirectoryA(s, size);
    if (!GetWindowsDirectoryW(w, MAX_PATH)) { if (size) s[0] = 0; return 0; }
    return (UINT)BACK8(w, s, size);
}
UINT u_GetSystemDirectory(LPSTR s, UINT size)
{
    wchar_t w[MAX_PATH];
    if (!wide_on()) return GetSystemDirectoryA(s, size);
    if (!GetSystemDirectoryW(w, MAX_PATH)) { if (size) s[0] = 0; return 0; }
    return (UINT)BACK8(w, s, size);
}
/* an environment variable (APPDATA: a folder under the user's name, which may be anything) */
DWORD u_GetEnvironmentVariable(LPCSTR name, LPSTR s, DWORD size)
{
    wchar_t *a, w[1024];
    char b[4096];
    DWORD n, k;
    if (!wide_on()) return GetEnvironmentVariableA(name, s, size);
    a = W_(name, -1);
    n = a ? GetEnvironmentVariableW(a, w, 1024) : 0;
    free(a);
    if (!n || n >= 1024) { if (size) s[0] = 0; return n >= 1024 ? 4 * n : 0; }
    wide_to_8(w, b, sizeof b);
    k = (DWORD)strlen(b);
    if (k + 1 > size) return k + 1;                      /* (as the 8-bit call: too small, the size it needs) */
    memcpy(s, b, k + 1);
    return k;
}
/* a program started (WinExec has no Unicode form: NT starts it with CreateProcessW, as WinExec does there) */
UINT u_WinExec(LPCSTR cmd, UINT show)
{
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    wchar_t *c;
    BOOL ok;
    if (!wide_on() || !wide_has_utf8(cmd)) return WinExec(cmd, show);
    memset(&si, 0, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = (WORD)show;
    if (!(c = WP_(cmd))) return 0;
    ok = CreateProcessW(NULL, c, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    free(c);
    if (!ok) return 2;                                   /* (WinExec's "not found") */
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return 33;                                           /* (more than 31: it started) */
}
BOOL u_CreateProcess(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta, BOOL inh, DWORD f,
                     LPVOID env, LPCSTR dir, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi)
{
    STARTUPINFOW s;
    wchar_t *a, *c, *d, *t;
    BOOL ok;
    if (!wide_on()) return CreateProcessA(app, cmd, pa, ta, inh, f, env, dir, si, pi);
    memcpy(&s, si, sizeof s);                            /* (the same layout, but for its strings) */
    s.cb = sizeof s;
    s.lpReserved = NULL;
    s.lpDesktop = (t = si->lpDesktop ? W_(si->lpDesktop, -1) : 0);
    { wchar_t *ti = si->lpTitle ? W_(si->lpTitle, -1) : 0; s.lpTitle = ti;
      a = WP_(app); c = WP_(cmd); d = WP_(dir);
      ok = CreateProcessW(a, c, pa, ta, inh, f, env, d, &s, pi);
      free(ti); }
    free(a); free(c); free(d); free(t);
    return ok;
}

/* ---- the registry's string values ---- */

LONG u_RegSetValueEx(HKEY k, LPCSTR name, DWORD res, DWORD type, const BYTE *data, DWORD size)
{
    wchar_t *n, *w;
    LONG r;
    if (!wide_on() || (type != REG_SZ && type != REG_EXPAND_SZ) || !data || !wide_has_utf8((const char *)data))
        return RegSetValueExA(k, name, res, type, data, size);
    n = W_(name, -1); w = WP_((const char *)data);
    r = w ? RegSetValueExW(k, n, res, type, (const BYTE *)w, (DWORD)((wcslen(w) + 1) * sizeof(wchar_t))) : ERROR_OUTOFMEMORY;
    free(n); free(w);
    return r;
}
LONG u_RegQueryValueEx(HKEY k, LPCSTR name, LPDWORD res, LPDWORD type, LPBYTE data, LPDWORD size)
{
    wchar_t *n, *w;
    DWORD t = 0, bytes = 0;
    LONG r;
    if (!wide_on()) return RegQueryValueExA(k, name, res, type, data, size);
    n = W_(name, -1);
    r = RegQueryValueExW(k, n, res, &t, NULL, &bytes);
    if (r != ERROR_SUCCESS || (t != REG_SZ && t != REG_EXPAND_SZ)) { free(n); return RegQueryValueExA(k, name, res, type, data, size); }
    if (type) *type = t;
    if (!(w = (wchar_t *)malloc((size_t)bytes + 2 * sizeof(wchar_t)))) { free(n); return ERROR_OUTOFMEMORY; }
    r = RegQueryValueExW(k, n, res, &t, (LPBYTE)w, &bytes);
    free(n);
    if (r == ERROR_SUCCESS) {
        char b[4 * MAX_PATH];
        DWORD need;
        w[bytes / sizeof(wchar_t)] = 0;
        wide_to_8(w, b, sizeof b);
        need = (DWORD)strlen(b) + 1;
        if (!data) { if (size) *size = need; }
        else if (!size || *size < need) { if (size) *size = need; r = ERROR_MORE_DATA; }
        else { memcpy(data, b, need); *size = need; }
    }
    free(w);
    return r;
}
