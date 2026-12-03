/*
 * LOOK.C -- StarStereo 93 looking like the Windows it runs on ("Release 2007": the Vista-era update adopted the
 * system's font and theme; after it, StarStereo simply looked native on every Windows that followed). Nothing here
 * is drawn to imitate a look -- the program ASKS each Windows for its own:
 *   - the interface font (Segoe UI on Vista to 11, Tahoma on XP, MS Sans Serif on 95): app_ui_face, and every
 *     dialog shown in it (app_dialog);
 *   - the title bar dark when the user's apps are (Windows 10 1809 on): app_title_theme;
 *   - (the manifest, STAR93.RC, gives the common controls 6 and the theme: no code.)
 * Windows 3.1 + Win32s and Windows 95/NT 3.51 answer "no" to each question and get StarStereo as it was in 1993:
 * every newer facility is asked for at run time -- never imported (the Win32s import gates in build.mjs) -- and
 * only where the Windows version says it can be there.
 */
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "resource.h"

/* STAR93_CLASSIC=1 in the environment: the 1993 look on any Windows -- every question below answered "no", and the
   controls drawn unthemed though the manifest asks for the theme (the frame stays the system's). For the User's
   Guide, whose pictures are of StarStereo 93 as it was; and for anyone who prefers it */
static int classic = -1;
static int is_classic(void)
{
    if (classic < 0) { char t[8]; classic = GetEnvironmentVariable("STAR93_CLASSIC", t, sizeof t) > 0 && t[0] != '0'; }
    return classic;
}
int app_classic(void) { return is_classic(); }
/* High contrast on (Windows 95 on, the accessibility setting): the interface in the system's colours, the net's paper
   and ink too. Asked once, and again when the settings change (app_high_contrast_again: WM_SETTINGCHANGE) */
static int hc_state = -1;
int app_high_contrast(void)
{
    if (hc_state < 0) {
        HIGHCONTRAST h;
        memset(&h, 0, sizeof h); h.cbSize = sizeof h;
        hc_state = (GetVersion() & 0xFF) >= 4 && SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof h, &h, 0) && (h.dwFlags & HCF_HIGHCONTRASTON) ? 1 : 0;
        if (getenv("STAR93_HC")) hc_state = 1;               /* (the tests: the colours chosen as if it were on) */
    }
    return hc_state;
}
void app_high_contrast_again(void) { hc_state = -1; }
/* UXTHEME.DLL where Windows has it (XP on, NT line): looked up once */
static HMODULE uxtheme(void)
{
    static HMODULE ux;
    static int tried;
    if (!tried) {
        DWORD v = GetVersion();
        int major = LOBYTE(LOWORD(v)), minor = HIBYTE(LOWORD(v));
        tried = 1;
        if (!(v & 0x80000000UL) && (major > 5 || (major == 5 && minor >= 1))) ux = LoadLibrary("UXTHEME.DLL");
    }
    return ux;
}
/* before the first window: in the classic look, the theme kept to the frame (STAP_ALLOW_NONCLIENT) */
void app_look_init(void)
{
    typedef void (WINAPI *stap_fn)(DWORD);
    stap_fn stap;
    if (is_classic() && uxtheme() && (stap = (stap_fn)GetProcAddress(uxtheme(), "SetThemeAppProperties")) != NULL) stap(1);
}

/* ---- the interface font: what Windows calls its message font (NONCLIENTMETRICS, Windows 95 / NT 4 on) ---- */
static char face[LF_FACESIZE];
static int face_pt, asked;
static void ask_font(void)
{
    NONCLIENTMETRICS m;
    HDC sc;
    int sys;
    if (asked) return;
    asked = 1;
    if (is_classic()) return;
    memset(&m, 0, sizeof m);
    m.cbSize = sizeof m;                                  /* (the pre-Vista size: every Windows accepts it) */
    if (!SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof m, &m, 0) || !m.lfMessageFont.lfFaceName[0]) return;
    strncpy(face, m.lfMessageFont.lfFaceName, sizeof face - 1);
    sc = GetDC(NULL); sys = GetDeviceCaps(sc, LOGPIXELSY); ReleaseDC(NULL, sc);
    face_pt = m.lfMessageFont.lfHeight < 0 ? MulDiv(-m.lfMessageFont.lfHeight, 72, sys) : 9;
    if (face_pt < 6 || face_pt > 24) face_pt = 9;
}
/* the face for the interface's own text (the layer list, the status line, the table) -- not the net's lettering,
   which is the figure's and stays as the exports print it. Where Windows can't say: Arial, as in 1993 */
const char *app_ui_face(void) { ask_font(); return face[0] ? face : "Arial"; }

/* ---- the dialogs, in that font. A dialog's layout is in dialog units, which follow the template's own font -- so
   the font can't be changed once it's up (the controls would keep their old places and clip). The template is
   copied instead, with the font replaced, before the dialog is made: the header and its three strings, the point
   size and face swapped, then every control as it was, each set again on its DWORD boundary ---- */
static const WORD *sz_or_ord(const WORD *p) { if (*p == 0xFFFF) return p + 2; while (*p++) ; return p; }
#define ALIGN4(p) ((const BYTE *)(((DWORD)(p) + 3) & ~3UL))
static void *with_font(const BYTE *t, DWORD size)
{
    const DLGTEMPLATE *d = (const DLGTEMPLATE *)t;
    const WORD *p;
    const BYTE *items, *end = t + size;
    BYTE *o, *out;
    int k, n;
    if (!(d->style & DS_SETFONT) || ((const WORD *)t)[1] == 0xFFFF) return NULL;   /* (no font, or a DLGTEMPLATEEX) */
    p = (const WORD *)(t + 18);                           /* DLGTEMPLATE: style, exStyle, cdit, x, y, cx, cy */
    p = sz_or_ord(p); p = sz_or_ord(p); p = sz_or_ord(p); /* menu, class, title */
    if (!(out = (BYTE *)malloc(size + 2 * LF_FACESIZE + 8))) return NULL;
    memcpy(out, t, (const BYTE *)p - t);
    ((DLGTEMPLATE *)out)->style |= DS_3DLOOK;             /* (Windows 95's "new look": without it the text is bold) */
    o = out + ((const BYTE *)p - t);
    *(WORD *)o = (WORD)face_pt; o += 2;                   /* the point size, then the face (the code page's name, as UTF-16:
                                                             a Japanese Windows' font has a Japanese name) */
    k = MultiByteToWideChar(CP_ACP, 0, face, -1, (LPWSTR)o, LF_FACESIZE);
    if (k < 1) { *(WORD *)o = 0; k = 1; }
    o += 2 * k;
    p++;                                                  /* (past the old point size, then its face) */
    while (*p++) ;
    items = ALIGN4(p);
    for (n = 0; n < d->cdit; n++) {                       /* each control: DLGITEMTEMPLATE, class, title, extra data */
        const BYTE *a = items;
        const WORD *q;
        if (a + 18 > end) { free(out); return NULL; }
        q = sz_or_ord((const WORD *)(a + 18)); q = sz_or_ord(q);
        q = *q ? (const WORD *)((const BYTE *)q + *q + (*q & 1)) : q + 1;   /* (its creation data: none in ours) */
        while (((DWORD)(o - out)) & 3) *o++ = 0;
        memcpy(o, a, (const BYTE *)q - a); o += (const BYTE *)q - a;
        items = ALIGN4(q);
    }
    return out;
}
void *app_template_font(const void *t, unsigned long size) { ask_font(); return face[0] ? with_font((const BYTE *)t, (DWORD)size) : NULL; }

/* a form -- a dialog made to stay, as a panel's or a tool's (modeless) -- in the same font as the dialogs: the template
   copied with the font replaced, as app_dialog's; `child` makes it a child window, its frame and caption taken off (a
   tool's form inside its panel). Without this the forms kept Windows 3.1's dialog font, bold, on every Windows */
HWND app_form(int id, HWND parent, DLGPROC proc, LPARAM lp, int child)
{
    HRSRC r = FindResource(hinst, MAKEINTRESOURCE(id), RT_DIALOG);
    HGLOBAL g;
    DWORD n;
    void *src, *t;
    HWND f;
    if (!r || !(g = LoadResource(hinst, r)) || !(src = LockResource(g))) return 0;
    n = SizeofResource(hinst, r);
    ask_font();
    t = face[0] ? with_font((const BYTE *)src, n) : NULL;
    if (!t) { if (!(t = malloc(n))) return 0; memcpy(t, src, n); }
    if (child) {
        DLGTEMPLATE *dt = (DLGTEMPLATE *)t;
        dt->style = (dt->style & ~(WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | WS_VISIBLE | WS_BORDER | WS_DLGFRAME)) | WS_CHILD;
    }
    f = CreateDialogIndirectParam(hinst, (LPCDLGTEMPLATE)t, parent, proc, lp);
    free(t);
    return f;
}
int app_dialog(int id, DLGPROC proc)
{
    HRSRC r;
    HGLOBAL g;
    void *t;
    int res;
    app_show_frame();                                    /* (a question at the start: the program behind it) */
    ask_font();
    if (face[0] && (r = FindResource(hinst, MAKEINTRESOURCE(id), RT_DIALOG)) != NULL && (g = LoadResource(hinst, r)) != NULL &&
        (t = with_font((const BYTE *)LockResource(g), SizeofResource(hinst, r))) != NULL) {
        res = (int)DialogBoxIndirectParam(hinst, (LPCDLGTEMPLATE)t, frame, proc, 0);
        free(t);
        return res;
    }
    return (int)DialogBox(hinst, MAKEINTRESOURCE(id), frame, proc);
}

/* ---- the theme (uxtheme, XP on): our toolbar and status line drawn by it where there is one, as they were (grey,
   bevelled) where there isn't -- Windows 3.1 to 2000, or a user who chose the classic look. Opened for each paint
   and closed after, so a theme change is picked up by the next one ---- */
typedef HANDLE (WINAPI *th_open_fn)(HWND, const WCHAR *);
typedef HRESULT (WINAPI *th_close_fn)(HANDLE);
typedef HRESULT (WINAPI *th_draw_fn)(HANDLE, HDC, int, int, const RECT *, const RECT *);
typedef BOOL (WINAPI *th_on_fn)(void);
static th_open_fn th_open;
static th_close_fn th_close;
static th_draw_fn th_draw;
static th_on_fn th_active, th_app;
typedef HRESULT (WINAPI *th_size_fn)(HANDLE, HDC, int, int, const RECT *, int, SIZE *);
static th_size_fn th_size;
static int th_tried;
static void th_init(void)
{
    if (!th_tried) {
        HMODULE ux;
        th_tried = 1;
        if (!is_classic() && (ux = uxtheme()) != NULL) {
            th_open = (th_open_fn)GetProcAddress(ux, "OpenThemeData");
            th_close = (th_close_fn)GetProcAddress(ux, "CloseThemeData");
            th_draw = (th_draw_fn)GetProcAddress(ux, "DrawThemeBackground");
            th_active = (th_on_fn)GetProcAddress(ux, "IsThemeActive");
            th_app = (th_on_fn)GetProcAddress(ux, "IsAppThemed");
            th_size = (th_size_fn)GetProcAddress(ux, "GetThemePartSize");
            if (!th_close || !th_draw || !th_active || !th_app) th_open = NULL;
        }
    }
}
/* the theme in use (XP on, not the classic look): what the toolbar is sized and drawn for */
int app_themed(void) { th_init(); return th_open && th_active() && th_app(); }
HANDLE app_theme_open(HWND w, const WCHAR *cls)
{
    if (!app_themed()) return NULL;
    return th_open(w, cls);
}
void app_theme_close(HANDLE t) { if (t && th_close) th_close(t); }
/* a part's own size, as the theme draws it (TS_DRAW): 0 if it can't say */
int app_theme_size(HANDLE t, HDC dc, int part, int state, SIZE *z) { return t && th_size && th_size(t, dc, part, state, NULL, 2 /* TS_DRAW */, z) == S_OK; }
int app_theme_draw(HANDLE t, HDC dc, int part, int state, const RECT *r) { return t && th_draw && th_draw(t, dc, part, state, r, NULL) == S_OK; }
/* a WM_MOUSELEAVE when the mouse leaves w (for a hover highlight to go out): TrackMouseEvent, NT 4 / 98 on */
void app_track_leave(HWND w)
{
    typedef struct { DWORD cbSize, dwFlags; HWND hwndTrack; DWORD dwHoverTime; } tme_t;
    typedef BOOL (WINAPI *tme_fn)(tme_t *);
    static tme_fn tme;
    static int tried;
    tme_t t;
    if (!tried) { HMODULE u = GetModuleHandle("USER32.DLL"); tried = 1; if (u) tme = (tme_fn)GetProcAddress(u, "TrackMouseEvent"); }
    if (!tme) return;
    t.cbSize = sizeof t; t.dwFlags = 2 /* TME_LEAVE */; t.hwndTrack = w; t.dwHoverTime = 0;
    tme(&t);
}

/* ---- the title bar dark when the user's apps are (Windows 10 1809 on: the DWM attribute 20, 19 before 20H1).
   Looked up, never imported, and only from Vista on (GetVersion's major 6) -- an older Windows would put up a "can't
   find DWMAPI.DLL" box. Menus stay light (no Win32 dark menus), the net paper-white. Again on WM_SETTINGCHANGE ---- */
void app_title_theme(HWND w)
{
    typedef HRESULT (WINAPI *dwm_fn)(HWND, DWORD, LPCVOID, DWORD);
    static dwm_fn set;
    static int tried;
    HKEY k;
    DWORD v = 1, n = sizeof v, t = 0;
    BOOL dark;
    if (!tried) {
        HMODULE dwm;
        tried = 1;
        if (!is_classic() && (GetVersion() & 0xFF) >= 6 && !(GetVersion() & 0x80000000UL) && (dwm = LoadLibrary("DWMAPI.DLL")) != NULL)
            set = (dwm_fn)GetProcAddress(dwm, "DwmSetWindowAttribute");
    }
    if (!set || !w) return;
    if (RegOpenKeyEx(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        if (RegQueryValueEx(k, "AppsUseLightTheme", NULL, &t, (LPBYTE)&v, &n) != ERROR_SUCCESS || t != REG_DWORD) v = 1;
        RegCloseKey(k);
    }
    {   char e[4];                                       /* STAR93_LIGHT=1: light whatever the user's apps are (the
                                                            guide's screenshots, the same on any machine) */
        if (GetEnvironmentVariable("STAR93_LIGHT", e, sizeof e) > 0 && e[0] != '0') v = 1; }
    dark = v == 0;
    if (set(w, 20, &dark, sizeof dark) != S_OK) set(w, 19, &dark, sizeof dark);
}
