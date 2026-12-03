/*
 * VISTA.C -- what Windows Vista added that StarStereo 93 uses where it is there: the Open and Save dialogs of Windows
 * Explorer's kind (IFileOpenDialog, IFileSaveDialog: search, favourites, the places), and the task dialog for its
 * questions and its notices (TaskDialogIndirect: a main instruction, buttons named for what they do). Everything is
 * looked up as it is first wanted -- OLE32, SHELL32's SHCreateItemFromParsingName, COMCTL32's TaskDialogIndirect --
 * never imported: Win32s, Windows 95 to XP and the classic look (STAR93_CLASSIC) answer "no", and get the dialogs
 * and the message boxes of 1993. Any failure on the way (an interface not there, a call refused) falls back to them.
 *
 * COM from plain C: an interface is a pointer to a pointer to its table of functions, each taking the interface
 * first. Watcom's headers carry none of Vista's, so the tables are declared here, each function in the order the
 * interface's IDL gives it (the ones not called kept as placeholders, for the order).
 */
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"

int wide_on(void);
int uni_to_w(const char *s, int n, wchar_t *w, int cap);   /* (UNI.C: UTF-8 in, UTF-16 out) */
static int to_wide(const char *s, wchar_t *w, int n) { return uni_to_w(s, -1, w, n) + 1; }   /* (the units, with the 0) */
void wide_to_8(const wchar_t *w, char *s, int n);

typedef void *ptr;
typedef struct { DWORD a; WORD b, c; BYTE d[8]; } guid;
static const guid CLSID_OPEN = { 0xDC1C5A9C, 0xE88A, 0x4DDE, { 0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7 } };
static const guid CLSID_SAVE = { 0xC0B4E2F3, 0xBA21, 0x4773, { 0x8D, 0xBA, 0x33, 0x5E, 0xC9, 0x46, 0xEB, 0x8B } };
static const guid IID_OPEN = { 0xD57C7288, 0xD4AD, 0x4768, { 0xBE, 0x02, 0x9D, 0x96, 0x95, 0x32, 0xD9, 0x60 } };
static const guid IID_SAVE = { 0x84BCCD23, 0x5FDE, 0x4CDB, { 0xAE, 0xA4, 0xAF, 0x64, 0xB8, 0x3D, 0x78, 0xAB } };
static const guid IID_ITEM = { 0x43826D1E, 0xE718, 0x42EE, { 0xBC, 0x55, 0xA1, 0xE2, 0x61, 0xC3, 0x7B, 0xFE } };

/* IShellItem: IUnknown, BindToHandler, GetParent, GetDisplayName, GetAttributes, Compare */
typedef struct item item;
typedef struct {
    HRESULT (WINAPI *QueryInterface)(item *, const guid *, ptr *);
    ULONG (WINAPI *AddRef)(item *);
    ULONG (WINAPI *Release)(item *);
    ptr BindToHandler, GetParent;
    HRESULT (WINAPI *GetDisplayName)(item *, DWORD sigdn, WCHAR **name);
    ptr GetAttributes, Compare;
} item_vt;
struct item { const item_vt *v; };
/* IFileDialog (IUnknown, IModalWindow's Show, then its own); IFileOpenDialog and IFileSaveDialog add after these */
typedef struct { const WCHAR *name, *spec; } filespec;
typedef struct fdlg fdlg;
typedef struct {
    HRESULT (WINAPI *QueryInterface)(fdlg *, const guid *, ptr *);
    ULONG (WINAPI *AddRef)(fdlg *);
    ULONG (WINAPI *Release)(fdlg *);
    HRESULT (WINAPI *Show)(fdlg *, HWND owner);
    HRESULT (WINAPI *SetFileTypes)(fdlg *, UINT n, const filespec *types);
    HRESULT (WINAPI *SetFileTypeIndex)(fdlg *, UINT k);              /* (from 1) */
    HRESULT (WINAPI *GetFileTypeIndex)(fdlg *, UINT *k);
    ptr Advise, Unadvise;
    HRESULT (WINAPI *SetOptions)(fdlg *, DWORD fos);
    HRESULT (WINAPI *GetOptions)(fdlg *, DWORD *fos);
    ptr SetDefaultFolder;
    HRESULT (WINAPI *SetFolder)(fdlg *, item *folder);
    ptr GetFolder, GetCurrentSelection;
    HRESULT (WINAPI *SetFileName)(fdlg *, const WCHAR *name);
    ptr GetFileName;
    HRESULT (WINAPI *SetTitle)(fdlg *, const WCHAR *title);
    ptr SetOkButtonLabel, SetFileNameLabel;
    HRESULT (WINAPI *GetResult)(fdlg *, item **it);
    ptr AddPlace;
    HRESULT (WINAPI *SetDefaultExtension)(fdlg *, const WCHAR *ext);
} fdlg_vt;
struct fdlg { const fdlg_vt *v; };

#define FOS_OVERWRITEPROMPT 0x2
#define FOS_NOCHANGEDIR     0x8
#define FOS_FORCEFILESYSTEM 0x40
#define FOS_PATHMUSTEXIST   0x800
#define FOS_FILEMUSTEXIST   0x1000
#define SIGDN_FILESYSPATH   0x80058000UL

typedef HRESULT (WINAPI *coinit_fn)(ptr);
typedef HRESULT (WINAPI *cocreate_fn)(const guid *, ptr, DWORD, const guid *, ptr *);
typedef void (WINAPI *cofree_fn)(ptr);
typedef HRESULT (WINAPI *mkitem_fn)(const WCHAR *, ptr, const guid *, ptr *);
static cocreate_fn co_create;
static cofree_fn co_free;
static mkitem_fn mk_item;
static int com_state;                                    /* 0 not tried, 1 there, -1 not */

/* OLE32 there and the apartment entered, once: Windows 95 and NT 4 on (GetVersion's major 4) -- Win32s has none */
static int ole_on(void)
{
    if (!com_state) {
        DWORD v = GetVersion();
        HMODULE ole, sh;
        coinit_fn init;
        com_state = -1;
        if (LOBYTE(LOWORD(v)) < 4) return 0;
        if (!(ole = LoadLibrary("OLE32.DLL"))) return 0;
        init = (coinit_fn)GetProcAddress(ole, "CoInitialize");
        co_create = (cocreate_fn)GetProcAddress(ole, "CoCreateInstance");
        co_free = (cofree_fn)GetProcAddress(ole, "CoTaskMemFree");
        if ((sh = LoadLibrary("SHELL32.DLL")) != NULL) mk_item = (mkitem_fn)GetProcAddress(sh, "SHCreateItemFromParsingName");
        if (!init || !co_create || !co_free || FAILED(init(NULL))) return 0;
        com_state = 1;
    }
    return com_state > 0;
}
/* Vista's dialogs and the taskbar: Vista on (major 6), NT, not the classic look -- and OLE */
int app_classic(void);
static int com_on(void)
{
    DWORD v = GetVersion();
    if ((v & 0x80000000UL) || LOBYTE(LOWORD(v)) < 6 || app_classic()) return 0;
    return ole_on();
}

/* the Open or Save dialog of Explorer's kind, from an OPENFILENAME's fields (FILE_DIALOG's, WIDE.C): -1 if it can't
   be had (then the 1993 one is shown), 0 cancelled, 1 chosen -- of->lpstrFile the path (UTF-8), of->nFilterIndex
   the type chosen */
int vista_file_dialog(OPENFILENAME *of, int save)
{
    fdlg *d = 0;
    item *it = 0, *dir = 0;
    filespec spec[32];
    wchar_t buf[2048], *bp = buf, *name, path[MAX_PATH], w[MAX_PATH];
    const char *f;
    int n = 0, r = -1;
    DWORD fos;
    UINT k;
    if (!com_on()) return -1;
    if (FAILED(co_create(save ? &CLSID_SAVE : &CLSID_OPEN, NULL, 1 /* CLSCTX_INPROC_SERVER */, save ? &IID_SAVE : &IID_OPEN, (ptr *)&d)) || !d) return -1;
    for (f = of->lpstrFilter; f && *f && n < 32; n++) {  /* the types: "Name\0*.ext\0" pairs, as OPENFILENAME's */
        const char *s2 = f + strlen(f) + 1;
        int a = to_wide(f, bp, (int)(buf + 2048 - bp)), b;
        if (!*s2 || a <= 0) break;
        spec[n].name = bp; bp += a;
        if ((b = to_wide(s2, bp, (int)(buf + 2048 - bp))) <= 0) break;
        spec[n].spec = bp; bp += b;
        f = s2 + strlen(s2) + 1;
    }
    if (n) { d->v->SetFileTypes(d, (UINT)n, spec); d->v->SetFileTypeIndex(d, of->nFilterIndex ? of->nFilterIndex : 1); }
    if (of->lpstrTitle && to_wide(of->lpstrTitle, w, MAX_PATH) > 0) d->v->SetTitle(d, w);
    if (of->lpstrDefExt && to_wide(of->lpstrDefExt, w, MAX_PATH) > 0) d->v->SetDefaultExtension(d, w);
    if (of->lpstrFile && of->lpstrFile[0] && to_wide(of->lpstrFile, path, MAX_PATH) > 0) {   /* a name, or a path: its folder, its name */
        wchar_t *slash = wcsrchr(path, L'\\'), *fs = wcsrchr(path, L'/');
        if (fs > slash) slash = fs;
        if (slash) {
            *slash = 0;
            if (mk_item && path[0] && SUCCEEDED(mk_item(path, NULL, &IID_ITEM, (ptr *)&dir)) && dir) { d->v->SetFolder(d, dir); dir->v->Release(dir); }
            name = slash + 1;
        } else name = path;
        if (*name) d->v->SetFileName(d, name);
    }
    if (SUCCEEDED(d->v->GetOptions(d, &fos))) {
        fos |= FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR;
        if (of->Flags & OFN_OVERWRITEPROMPT) fos |= FOS_OVERWRITEPROMPT;
        if (of->Flags & OFN_FILEMUSTEXIST) fos |= FOS_FILEMUSTEXIST;
        if (of->Flags & OFN_PATHMUSTEXIST) fos |= FOS_PATHMUSTEXIST;
        d->v->SetOptions(d, fos);
    }
    {   HRESULT h = d->v->Show(d, of->hwndOwner);
        if (h == (HRESULT)0x800704C7L) r = 0;              /* (HRESULT_FROM_WIN32(ERROR_CANCELLED)) */
        else if (SUCCEEDED(h) && SUCCEEDED(d->v->GetResult(d, &it)) && it) {
            WCHAR *p = 0;
            if (SUCCEEDED(it->v->GetDisplayName(it, SIGDN_FILESYSPATH, &p)) && p) {
                wide_to_8(p, of->lpstrFile, (int)of->nMaxFile);
                co_free(p);
                if (SUCCEEDED(d->v->GetFileTypeIndex(d, &k)) && k) of->nFilterIndex = k;
                r = 1;
            } else r = 0;
            it->v->Release(it);
        } else r = 0;
    }
    d->v->Release(d);
    return r;
}

/* ---- the task dialog, for the questions and the notices ---- */
#pragma pack(push, 1)                                    /* (COMMCTRL.H declares these packed) */
typedef struct { int id; const WCHAR *text; } td_button;
typedef struct {
    UINT cbSize;
    HWND hwndParent;
    HINSTANCE hInstance;
    DWORD dwFlags, dwCommonButtons;
    const WCHAR *pszWindowTitle, *pszMainIcon, *pszMainInstruction, *pszContent;
    UINT cButtons;
    const td_button *pButtons;
    int nDefaultButton;
    UINT cRadioButtons;
    const ptr pRadioButtons;
    int nDefaultRadioButton;
    const WCHAR *pszVerificationText, *pszExpandedInformation, *pszExpandedControlText, *pszCollapsedControlText;
    const WCHAR *pszFooterIcon, *pszFooter;
    ptr pfCallback;
    LONG lpCallbackData;
    UINT cxWidth;
} td_config;
#pragma pack(pop)
typedef HRESULT (WINAPI *tdi_fn)(const td_config *, int *, int *, BOOL *);
static tdi_fn tdi;
static int td_state;
static int td_on(void)
{
    if (!td_state) {
        HMODULE cc;
        td_state = -1;
        if (com_on() && (cc = LoadLibrary("COMCTL32.DLL")) != NULL && (tdi = (tdi_fn)GetProcAddress(cc, "TaskDialogIndirect")) != NULL) td_state = 1;
    }
    return td_state > 0;
}
#define TD_WARNING  ((const WCHAR *)(ULONG_PTR)(WORD)-1)
#define TD_ERROR    ((const WCHAR *)(ULONG_PTR)(WORD)-2)
#define TD_INFO     ((const WCHAR *)(ULONG_PTR)(WORD)-3)

/* a task dialog: the text the main instruction (a long one, the content under a short caption's), the buttons the
   message box's (MB_OK ... MB_YESNOCANCEL) or named (bt: n of them, ids IDYES etc.), the icon the message box's;
   the id chosen, or 0 if there is no task dialog here */
static int td_show(HWND w, const char *text, const char *cap, UINT flags, const td_button *bt, int nbt, int def)
{
    static WCHAR wt[2048], wc[256];
    td_config c;
    int chosen = 0, long_text;
    if (!td_on() || to_wide(text ? text : "", wt, 2048) <= 0) return 0;
    to_wide(cap ? cap : "StarStereo 93", wc, 256);
    memset(&c, 0, sizeof c);
    c.cbSize = sizeof c;
    c.hwndParent = w; c.hInstance = GetModuleHandle(NULL);
    c.dwFlags = 0x1000 | 0x8;                            /* TDF_POSITION_RELATIVE_TO_WINDOW, TDF_ALLOW_DIALOG_CANCELLATION */
    c.pszWindowTitle = wc;
    long_text = (int)wcslen(wt) > 110;
    {   WCHAR *br = wcsstr(wt, L"\n\n"), *q;              /* a short first paragraph: the headline, the rest under it */
        int plain = br && br - wt <= 120;
        for (q = wt; plain && q < br; q++) if (*q == L'\t' || *q == L'\n') plain = 0;
        if (plain) { *br = 0; c.pszMainInstruction = wt; c.pszContent = br + 2; }
        else if (long_text) c.pszContent = wt; else c.pszMainInstruction = wt;
    }
    switch (flags & MB_ICONMASK) {
    case MB_ICONHAND: c.pszMainIcon = TD_ERROR; break;
    case MB_ICONEXCLAMATION: c.pszMainIcon = TD_WARNING; break;
    case MB_ICONASTERISK: c.pszMainIcon = TD_INFO; break;
    }                                                   /* (a question: no icon, as Vista's guidelines ask) */
    if (bt) { c.pButtons = bt; c.cButtons = (UINT)nbt; }
    else switch (flags & MB_TYPEMASK) {
    case MB_OKCANCEL: c.dwCommonButtons = 1 | 8; break;
    case MB_YESNO: c.dwCommonButtons = 2 | 4; break;
    case MB_YESNOCANCEL: c.dwCommonButtons = 2 | 4 | 8; break;
    case MB_RETRYCANCEL: c.dwCommonButtons = 0x10 | 8; break;
    default: c.dwCommonButtons = 1; break;
    }
    c.nDefaultButton = def;
    if (FAILED(tdi(&c, &chosen, NULL, NULL))) return 0;
    return chosen;
}
/* MessageBox's like: the task dialog where there is one, the message box elsewhere */
int app_msgbox(HWND w, const char *text, const char *cap, UINT flags)
{
    int def = 0, r;
    UINT t = flags & MB_TYPEMASK;
    if (flags & MB_DEFBUTTON2) def = t == MB_YESNO || t == MB_YESNOCANCEL ? IDNO : IDCANCEL;
    else if (flags & MB_DEFBUTTON3) def = IDCANCEL;
    if ((r = td_show(w, text, cap, flags, NULL, 0, def)) != 0) return r;
    return MessageBox(w, text, cap, flags);
}
/* "Save the changes?" with its buttons named for what they do: IDYES save, IDNO don't, IDCANCEL neither */
int app_ask_save(HWND w, const char *text, const char *cap)
{
    static const td_button bt[3] = { { IDYES, L"&Save" }, { IDNO, L"Do&n't save" }, { IDCANCEL, L"Cancel" } };
    int r = td_show(w, text, cap, MB_YESNOCANCEL, bt, 3, IDYES);
    return r ? r : MessageBox(w, text, cap, MB_YESNOCANCEL | MB_ICONQUESTION);
}

/* ---- the taskbar (Windows 7 on): a long count's progress on the button, and the recent files in its jump list ---- */
static const guid CLSID_TASKBAR = { 0x56FDF344, 0xFD6D, 0x11D0, { 0x95, 0x8A, 0x00, 0x60, 0x97, 0xC9, 0xA0, 0x90 } };
static const guid IID_TASKBAR3 = { 0xEA1AFB91, 0x9E28, 0x4B86, { 0x90, 0xE9, 0x9E, 0x9F, 0x8A, 0x5E, 0xEF, 0xAF } };
/* ITaskbarList3: IUnknown, ITaskbarList's HrInit AddTab DeleteTab ActivateTab SetActiveAlt, ITaskbarList2's
   MarkFullscreenWindow, then SetProgressValue and SetProgressState. A ULONGLONG passed by value is two DWORDs on the
   stack, low first: declared so (no 64-bit integers asked of the compiler) */
typedef struct tbar tbar;
typedef struct {
    ptr QueryInterface, AddRef;
    ULONG (WINAPI *Release)(tbar *);
    HRESULT (WINAPI *HrInit)(tbar *);
    ptr AddTab, DeleteTab, ActivateTab, SetActiveAlt, MarkFullscreenWindow;
    HRESULT (WINAPI *SetProgressValue)(tbar *, HWND, DWORD done_lo, DWORD done_hi, DWORD of_lo, DWORD of_hi);
    HRESULT (WINAPI *SetProgressState)(tbar *, HWND, int);
} tbar_vt;
struct tbar { const tbar_vt *v; };
#define TBPF_NOPROGRESS 0
#define TBPF_NORMAL     2
#define TBPF_ERROR      4
static tbar *tb;
static int tb_state;                                     /* 0 not tried, 1 there, -1 not (Vista, or refused) */
static tbar *tb_get(void)
{
    if (!tb_state) {
        tb_state = -1;
        if (com_on() && SUCCEEDED(co_create(&CLSID_TASKBAR, NULL, 1, &IID_TASKBAR3, (ptr *)&tb)) && tb) {
            if (SUCCEEDED(tb->v->HrInit(tb))) tb_state = 1; else { tb->v->Release(tb); tb = 0; }
        }
    }
    return tb_state > 0 ? tb : 0;
}
/* the count's progress on the button: done of of (MAIN.C's count_progress, once it shows on the status line) */
void app_taskbar_progress(HWND w, int done, int of)
{
    tbar *t = tb_get();
    if (!t || of <= 0) return;
    t->v->SetProgressState(t, w, TBPF_NORMAL);
    t->v->SetProgressValue(t, w, (DWORD)done, 0, (DWORD)of, 0);
}
static void CALLBACK tb_clear(HWND w, UINT m, UINT id, DWORD tick)
{
    (void)m; (void)tick;
    KillTimer(w, id);
    if (tb_get()) tb->v->SetProgressState(tb, w, TBPF_NOPROGRESS);
}
/* the count over: the bar gone -- or, stopped, red a moment first */
void app_taskbar_end(HWND w, int stopped)
{
    tbar *t = tb_get();
    if (!t) return;
    if (stopped) {
        t->v->SetProgressState(t, w, TBPF_ERROR);
        SetTimer(w, 0x5442, 1200, (TIMERPROC)tb_clear);
    } else t->v->SetProgressState(t, w, TBPF_NOPROGRESS);
}

/* the jump list: ICustomDestinationList, a "Recent" category of IShellLinks -- STAR93.EXE with the file as its
   argument, so a data file (.CSV, .DAT: no association) opens in StarStereo as well as a document. Built from the
   File menu's own list, a moment after it changes (never on the way to the window: the start stays short); Windows
   keeps it between runs. A file the user took off the list stays off (BeginList's removed ones: added again, the
   category would be refused) */
static const guid CLSID_DESTLIST = { 0x77F10CF0, 0x3DB5, 0x4966, { 0xB5, 0x20, 0xB7, 0xC5, 0x4F, 0xD3, 0x5E, 0xD6 } };
static const guid IID_DESTLIST = { 0x6332DEBF, 0x87B5, 0x4670, { 0x90, 0xC0, 0x5E, 0x57, 0xB4, 0x08, 0xA4, 0x9E } };
static const guid IID_OBJARRAY = { 0x92CA9DCD, 0x5622, 0x4BBA, { 0xA8, 0x05, 0x5E, 0x9F, 0x54, 0x1B, 0xD8, 0xC9 } };
static const guid CLSID_OBJCOLL = { 0x2D3468C1, 0x36A7, 0x43B6, { 0xAC, 0x24, 0xD3, 0xF0, 0x2F, 0xD9, 0x60, 0x7A } };
static const guid IID_OBJCOLL = { 0x5632B1A4, 0xE38A, 0x400A, { 0x92, 0x8A, 0xD4, 0xCD, 0x63, 0x23, 0x02, 0x95 } };
static const guid CLSID_LINK = { 0x00021401, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const guid IID_LINKW = { 0x000214F9, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const guid IID_PROPSTORE = { 0x886D8EEB, 0x8CF2, 0x4446, { 0x8D, 0x02, 0xCD, 0xBA, 0x1D, 0xBD, 0xCF, 0x99 } };
typedef struct { guid fmtid; DWORD pid; } propkey;
static const propkey PKEY_TITLE = { { 0xF29F85E0, 0x4FF9, 0x1068, { 0xAB, 0x91, 0x08, 0x00, 0x2B, 0x27, 0xB3, 0xD9 } }, 2 };
typedef struct { WORD vt, r1, r2, r3; const WCHAR *p; DWORD pad; } propvar;   /* (PROPVARIANT, VT_LPWSTR: 16 bytes) */

typedef struct unk unk;                                  /* any interface, as IUnknown */
struct unk { const void *v; };
typedef struct objarr objarr;                            /* IObjectArray; IObjectCollection adds AddObject ... */
typedef struct {
    ptr QueryInterface, AddRef;
    ULONG (WINAPI *Release)(objarr *);
    HRESULT (WINAPI *GetCount)(objarr *, UINT *);
    HRESULT (WINAPI *GetAt)(objarr *, UINT, const guid *, ptr *);
    HRESULT (WINAPI *AddObject)(objarr *, unk *);        /* (IObjectCollection only) */
} objarr_vt;
struct objarr { const objarr_vt *v; };
typedef struct link link;                                /* IShellLinkW */
typedef struct {
    HRESULT (WINAPI *QueryInterface)(link *, const guid *, ptr *);
    ptr AddRef;
    ULONG (WINAPI *Release)(link *);
    ptr GetPath, GetIDList, SetIDList, GetDescription;
    HRESULT (WINAPI *SetDescription)(link *, const WCHAR *);
    ptr GetWorkingDirectory, SetWorkingDirectory;
    HRESULT (WINAPI *GetArguments)(link *, WCHAR *, int);
    HRESULT (WINAPI *SetArguments)(link *, const WCHAR *);
    ptr GetHotkey, SetHotkey, GetShowCmd, SetShowCmd, GetIconLocation;
    HRESULT (WINAPI *SetIconLocation)(link *, const WCHAR *, int);
    ptr SetRelativePath, Resolve;
    HRESULT (WINAPI *SetPath)(link *, const WCHAR *);
} link_vt;
struct link { const link_vt *v; };
typedef struct pstore pstore;                            /* IPropertyStore */
typedef struct {
    ptr QueryInterface, AddRef;
    ULONG (WINAPI *Release)(pstore *);
    ptr GetCount, GetAt, GetValue;
    HRESULT (WINAPI *SetValue)(pstore *, const propkey *, const propvar *);
    HRESULT (WINAPI *Commit)(pstore *);
} pstore_vt;
struct pstore { const pstore_vt *v; };
typedef struct dlist dlist;                              /* ICustomDestinationList */
typedef struct {
    ptr QueryInterface, AddRef;
    ULONG (WINAPI *Release)(dlist *);
    ptr SetAppID;
    HRESULT (WINAPI *BeginList)(dlist *, UINT *slots, const guid *, ptr *removed);
    HRESULT (WINAPI *AppendCategory)(dlist *, const WCHAR *, objarr *);
    ptr AppendKnownCategory, AddUserTasks;
    HRESULT (WINAPI *CommitList)(dlist *);
    ptr GetRemovedDestinations, DeleteList;
    HRESULT (WINAPI *AbortList)(dlist *);
} dlist_vt;
struct dlist { const dlist_vt *v; };

void ini_recent(int k, char *out, int size);
static int removed_has(objarr *rm, const WCHAR *args)    /* the user took this one off the list */
{
    UINT n = 0, i;
    if (!rm || FAILED(rm->v->GetCount(rm, &n))) return 0;
    for (i = 0; i < n; i++) {
        link *l = 0;
        WCHAR a[MAX_PATH + 4];
        int same = 0;
        if (SUCCEEDED(rm->v->GetAt(rm, i, &IID_LINKW, (ptr *)&l)) && l) {
            if (SUCCEEDED(l->v->GetArguments(l, a, MAX_PATH + 4))) same = !lstrcmpiW(a, args);
            l->v->Release(l);
        }
        if (same) return 1;
    }
    return 0;
}
static link *recent_link(const WCHAR *exe, const char *path, WCHAR *args)
{
    link *l = 0;
    pstore *ps = 0;
    propvar pv;
    WCHAR w[MAX_PATH], *name;
    if (to_wide(path, w, MAX_PATH) <= 0 || lstrlenW(w) > MAX_PATH - 3) return 0;
    args[0] = L'"'; lstrcpyW(args + 1, w); lstrcatW(args, L"\"");
    if (FAILED(co_create(&CLSID_LINK, NULL, 1, &IID_LINKW, (ptr *)&l)) || !l) return 0;
    l->v->SetPath(l, exe);
    l->v->SetArguments(l, args);
    l->v->SetDescription(l, w);                          /* (the tooltip: the whole path) */
    l->v->SetIconLocation(l, exe, 0);
    name = wcsrchr(w, L'\\');
    name = name ? name + 1 : w;
    if (SUCCEEDED(l->v->QueryInterface(l, &IID_PROPSTORE, (ptr *)&ps)) && ps) {   /* (its title: the file's name) */
        memset(&pv, 0, sizeof pv); pv.vt = 31 /* VT_LPWSTR */; pv.p = name;
        ps->v->SetValue(ps, &PKEY_TITLE, &pv); ps->v->Commit(ps); ps->v->Release(ps);
    }
    return l;
}
static void jump_build(void)
{
    dlist *dl = 0;
    objarr *rm = 0, *coll = 0;
    UINT slots = 0;
    char exe8[MAX_PATH], p[260];
    WCHAR exe[MAX_PATH], args[MAX_PATH + 4];
    int k, n = 0;
    if (!com_on() || !GetModuleFileName(NULL, exe8, MAX_PATH)) return;
    if (!MultiByteToWideChar(CP_ACP, 0, exe8, -1, exe, MAX_PATH)) return;
    if (FAILED(co_create(&CLSID_DESTLIST, NULL, 1, &IID_DESTLIST, (ptr *)&dl)) || !dl) return;   /* (Vista: none) */
    if (FAILED(dl->v->BeginList(dl, &slots, &IID_OBJARRAY, (ptr *)&rm))) { dl->v->Release(dl); return; }
    if (SUCCEEDED(co_create(&CLSID_OBJCOLL, NULL, 1, &IID_OBJCOLL, (ptr *)&coll)) && coll) {
        for (k = 0; k < 10 && (UINT)n < (slots ? slots : 10); k++) {
            link *l;
            ini_recent(k, p, sizeof p);
            if (!p[0] || GetFileAttributes(p) == (DWORD)-1) continue;   /* (gone from the disk: not offered) */
            if (!(l = recent_link(exe, p, args))) continue;
            if (!removed_has(rm, args)) { coll->v->AddObject(coll, (unk *)l); n++; }
            l->v->Release(l);
        }
        if (n) dl->v->AppendCategory(dl, L"Recent", coll);
        coll->v->Release(coll);
    }
    dl->v->CommitList(dl);
    if (rm) rm->v->Release(rm);
    dl->v->Release(dl);
}
static void CALLBACK jump_due(HWND w, UINT m, UINT id, DWORD tick) { (void)m; (void)tick; KillTimer(w, id); jump_build(); }
/* the File menu's recent files changed: the jump list made again in a moment, off the way of what's being done */
void app_jumplist_soon(HWND w)
{
    DWORD v = GetVersion();
    if ((v & 0x80000000UL) || LOBYTE(LOWORD(v)) < 6 || app_classic()) return;
    SetTimer(w, 0x4A4C, 1500, (TIMERPROC)jump_due);
}

/* ---- a shortcut (a .LNK): Setup's on the desktop. IShellLinkA -- Windows 95's shell has no W -- saved by its
   IPersistFile (whose path is always wide). Windows 95 and NT 4 on; 0 if it can't be made ---- */
static const guid IID_LINKA = { 0x000214EE, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const guid IID_PERSISTFILE = { 0x0000010B, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
typedef struct linka linka;                              /* IShellLinkA: IShellLinkW's order, 8-bit strings */
typedef struct {
    HRESULT (WINAPI *QueryInterface)(linka *, const guid *, ptr *);
    ptr AddRef;
    ULONG (WINAPI *Release)(linka *);
    ptr GetPath, GetIDList, SetIDList, GetDescription;
    HRESULT (WINAPI *SetDescription)(linka *, const char *);
    ptr GetWorkingDirectory;
    HRESULT (WINAPI *SetWorkingDirectory)(linka *, const char *);
    ptr GetArguments, SetArguments, GetHotkey, SetHotkey, GetShowCmd, SetShowCmd, GetIconLocation;
    HRESULT (WINAPI *SetIconLocation)(linka *, const char *, int);
    ptr SetRelativePath, Resolve;
    HRESULT (WINAPI *SetPath)(linka *, const char *);
} linka_vt;
struct linka { const linka_vt *v; };
typedef struct pfile pfile;                              /* IPersistFile: IPersist's GetClassID, then its own */
typedef struct {
    ptr QueryInterface, AddRef;
    ULONG (WINAPI *Release)(pfile *);
    ptr GetClassID, IsDirty, Load;
    HRESULT (WINAPI *Save)(pfile *, const WCHAR *, BOOL);
} pfile_vt;
struct pfile { const pfile_vt *v; };
int app_shortcut(const char *lnk, const char *target, const char *desc)
{
    linka *l = 0;
    pfile *pf = 0;
    WCHAR w[MAX_PATH];
    char dir[MAX_PATH], *s;
    int ok = 0;
    if (!ole_on() || !MultiByteToWideChar(CP_ACP, 0, lnk, -1, w, MAX_PATH)) return 0;
    if (FAILED(co_create(&CLSID_LINK, NULL, 1, &IID_LINKA, (ptr *)&l)) || !l) return 0;
    strncpy(dir, target, MAX_PATH - 1); dir[MAX_PATH - 1] = 0;
    if ((s = strrchr(dir, '\\')) != NULL) *s = 0;        /* (it starts in its own folder) */
    l->v->SetPath(l, target);
    l->v->SetWorkingDirectory(l, dir);
    l->v->SetDescription(l, desc);
    l->v->SetIconLocation(l, target, 0);
    if (SUCCEEDED(l->v->QueryInterface(l, &IID_PERSISTFILE, (ptr *)&pf)) && pf) {
        ok = SUCCEEDED(pf->v->Save(pf, w, TRUE));
        pf->v->Release(pf);
    }
    l->v->Release(l);
    return ok;
}
