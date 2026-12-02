/*
 * UNI.H -- where StarStereo 93's text meets Windows (UNI.C). The program's strings are 8-bit: UTF-8 where they hold
 * more than ASCII (a file's names, what is typed on NT), the code page's where they came that way (typed on 3.1, an
 * old file). Every call that carries text or a path to Windows or back is named here and made by UNI.C: on Windows NT
 * its Unicode form, the text made UTF-16 on the way in and UTF-8 on the way out, the windows Unicode windows; on
 * Win32s and Windows 95 the 8-bit form as ever. So a Chinese column heading shows, and can be typed, on NT, while
 * 3.1 runs the same program as it always did.
 *
 * APP.H includes this after <windows.h>: the calls keep their names in the program and come here. UNI.C itself
 * (UNI_IMPL) sees Windows' own.
 */
#ifndef UNI_H
#define UNI_H

/* the conversions (UNI.C): n bytes of s (-1: to its 0) as UTF-16 into w (cap characters with the 0) -- UTF-8 if all
   of it is, else byte by byte (UTF-8 where it is, the code page's where it isn't); characters past the BMP as
   surrogate pairs. Back: UTF-16 as UTF-8 (size bytes with the 0, a character never cut). Both return the length */
int  uni_to_w(const char *s, int n, wchar_t *w, int cap);
int  uni_from_w(const wchar_t *w, int n, char *s, int size);
int  uni_units(const char *s, int n);            /* n bytes of s: how many UTF-16 units Windows counts (NT; else n) */
int  uni_offset(const char *s, int units);       /* ... and back: the byte where unit `units` begins */
int  wide_has_utf8(const char *s);               /* WIDE.C: some UTF-8 beyond ASCII, and nothing that isn't UTF-8 */
void ui_trunc(char *s);                          /* s's end made whole: a character cut by a copy's limit, dropped */
void ui_codepage(char *s);                       /* UTF-8 in s made the code page's, in place (an 8-bit sink: CF_TEXT, a WMF) */

ATOM    u_RegisterClass(const WNDCLASSA *c);
HWND    u_CreateWindowEx(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h, HWND parent,
                         HMENU menu, HINSTANCE inst, LPVOID param);
LRESULT CALLBACK u_DefWindowProc(HWND w, UINT m, WPARAM wp, LPARAM lp);
LRESULT CALLBACK u_DefDlgProc(HWND w, UINT m, WPARAM wp, LPARAM lp);
LRESULT u_CallWindowProc(WNDPROC p, HWND w, UINT m, WPARAM wp, LPARAM lp);
LONG    u_GetWindowLong(HWND w, int i);
LONG    u_SetWindowLong(HWND w, int i, LONG v);
INT_PTR u_DialogBoxParam(HINSTANCE inst, LPCSTR name, HWND parent, DLGPROC proc, LPARAM lp);
INT_PTR u_DialogBoxIndirectParam(HINSTANCE inst, LPCDLGTEMPLATEA t, HWND parent, DLGPROC proc, LPARAM lp);
HWND    u_CreateDialogParam(HINSTANCE inst, LPCSTR name, HWND parent, DLGPROC proc, LPARAM lp);
HWND    u_CreateDialogIndirectParam(HINSTANCE inst, LPCDLGTEMPLATEA t, HWND parent, DLGPROC proc, LPARAM lp);
BOOL    u_GetMessage(LPMSG m, HWND w, UINT a, UINT b);
BOOL    u_PeekMessage(LPMSG m, HWND w, UINT a, UINT b, UINT rm);
LRESULT u_DispatchMessage(const MSG *m);
BOOL    u_IsDialogMessage(HWND d, LPMSG m);
int     u_TranslateAccelerator(HWND w, HACCEL a, LPMSG m);
LRESULT u_SendMessage(HWND w, UINT m, WPARAM wp, LPARAM lp);
LRESULT u_SendDlgItemMessage(HWND d, int id, UINT m, WPARAM wp, LPARAM lp);
BOOL    u_SetWindowText(HWND w, LPCSTR s);
int     u_GetWindowText(HWND w, LPSTR s, int size);
int     u_GetWindowTextLength(HWND w);           /* (NT: in UTF-16 units, as the edit controls count) */
BOOL    u_SetDlgItemText(HWND d, int id, LPCSTR s);
UINT    u_GetDlgItemText(HWND d, int id, LPSTR s, int size);
int     u_MessageBox(HWND w, LPCSTR text, LPCSTR cap, UINT f);
BOOL    u_AppendMenu(HMENU m, UINT f, UINT_PTR id, LPCSTR s);
BOOL    u_InsertMenu(HMENU m, UINT pos, UINT f, UINT_PTR id, LPCSTR s);
BOOL    u_ModifyMenu(HMENU m, UINT pos, UINT f, UINT_PTR id, LPCSTR s);
int     u_GetMenuString(HMENU m, UINT id, LPSTR s, int size, UINT f);
int     u_DrawText(HDC dc, LPCSTR s, int n, LPRECT r, UINT f);
BOOL    u_TextOut(HDC dc, int x, int y, LPCSTR s, int n);
BOOL    u_ExtTextOut(HDC dc, int x, int y, UINT o, const RECT *r, LPCSTR s, UINT n, const INT *dx);
BOOL    u_GetTextExtentPoint32(HDC dc, LPCSTR s, int n, LPSIZE z);
/* paths: UTF-8 ones by their Unicode names on NT; names back from Windows in the code page's where it holds them,
   else UTF-8 (WIDE.C's rule for paths) */
DWORD   u_GetModuleFileName(HMODULE h, LPSTR s, DWORD size);
DWORD   u_GetFullPathName(LPCSTR p, DWORD size, LPSTR s, LPSTR *part);
DWORD   u_GetFileAttributes(LPCSTR p);
BOOL    u_SetFileAttributes(LPCSTR p, DWORD a);
BOOL    u_CreateDirectory(LPCSTR p, LPSECURITY_ATTRIBUTES sa);
BOOL    u_DeleteFile(LPCSTR p);
BOOL    u_CopyFile(LPCSTR a, LPCSTR b, BOOL fail);
HANDLE  u_FindFirstFile(LPCSTR p, LPWIN32_FIND_DATAA d);
BOOL    u_FindNextFile(HANDLE h, LPWIN32_FIND_DATAA d);
DWORD   u_GetTempPath(DWORD size, LPSTR s);
UINT    u_GetWindowsDirectory(LPSTR s, UINT size);
UINT    u_GetSystemDirectory(LPSTR s, UINT size);
DWORD   u_GetEnvironmentVariable(LPCSTR name, LPSTR s, DWORD size);
UINT    u_WinExec(LPCSTR cmd, UINT show);
BOOL    u_CreateProcess(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta, BOOL inh, DWORD f,
                        LPVOID env, LPCSTR dir, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi);
/* the registry's string values (the associations, the uninstall entry: NT 5 on) -- a value with UTF-8 in it written
   as Unicode, and every string read back by WIDE.C's rule for paths */
LONG    u_RegSetValueEx(HKEY k, LPCSTR name, DWORD res, DWORD type, const BYTE *data, DWORD size);
LONG    u_RegQueryValueEx(HKEY k, LPCSTR name, LPDWORD res, LPDWORD type, LPBYTE data, LPDWORD size);

#ifndef UNI_IMPL
#undef RegisterClass
#define RegisterClass u_RegisterClass
#undef CreateWindowEx
#define CreateWindowEx u_CreateWindowEx
#undef CreateWindow
#define CreateWindow(c, t, s, x, y, w, h, p, m, i, l) u_CreateWindowEx(0L, c, t, s, x, y, w, h, p, m, i, l)
#undef DefWindowProc
#define DefWindowProc u_DefWindowProc
#undef DefDlgProc
#define DefDlgProc u_DefDlgProc
#undef CallWindowProc
#define CallWindowProc u_CallWindowProc
#undef GetWindowLong
#define GetWindowLong u_GetWindowLong
#undef SetWindowLong
#define SetWindowLong u_SetWindowLong
#undef DialogBoxParam
#define DialogBoxParam u_DialogBoxParam
#undef DialogBox
#define DialogBox(i, n, p, f) u_DialogBoxParam(i, n, p, f, 0L)
#undef DialogBoxIndirectParam
#define DialogBoxIndirectParam u_DialogBoxIndirectParam
#undef DialogBoxIndirect
#define DialogBoxIndirect(i, t, p, f) u_DialogBoxIndirectParam(i, t, p, f, 0L)
#undef CreateDialogParam
#define CreateDialogParam u_CreateDialogParam
#undef CreateDialog
#define CreateDialog(i, n, p, f) u_CreateDialogParam(i, n, p, f, 0L)
#undef CreateDialogIndirectParam
#define CreateDialogIndirectParam u_CreateDialogIndirectParam
#undef CreateDialogIndirect
#define CreateDialogIndirect(i, t, p, f) u_CreateDialogIndirectParam(i, t, p, f, 0L)
#undef GetMessage
#define GetMessage u_GetMessage
#undef PeekMessage
#define PeekMessage u_PeekMessage
#undef DispatchMessage
#define DispatchMessage u_DispatchMessage
#undef IsDialogMessage
#define IsDialogMessage u_IsDialogMessage
#undef TranslateAccelerator
#define TranslateAccelerator u_TranslateAccelerator
#undef SendMessage
#define SendMessage u_SendMessage
#undef SendDlgItemMessage
#define SendDlgItemMessage u_SendDlgItemMessage
#undef SetWindowText
#define SetWindowText u_SetWindowText
#undef GetWindowText
#define GetWindowText u_GetWindowText
#undef GetWindowTextLength
#define GetWindowTextLength u_GetWindowTextLength
#undef SetDlgItemText
#define SetDlgItemText u_SetDlgItemText
#undef GetDlgItemText
#define GetDlgItemText u_GetDlgItemText
#undef MessageBox
#define MessageBox u_MessageBox
#undef AppendMenu
#define AppendMenu u_AppendMenu
#undef InsertMenu
#define InsertMenu u_InsertMenu
#undef ModifyMenu
#define ModifyMenu u_ModifyMenu
#undef GetMenuString
#define GetMenuString u_GetMenuString
#undef DrawText
#define DrawText u_DrawText
#undef TextOut
#define TextOut u_TextOut
#undef ExtTextOut
#define ExtTextOut u_ExtTextOut
#undef GetTextExtentPoint32
#define GetTextExtentPoint32 u_GetTextExtentPoint32
#undef GetTextExtentPoint
#define GetTextExtentPoint u_GetTextExtentPoint32
#undef GetModuleFileName
#define GetModuleFileName u_GetModuleFileName
#undef GetFullPathName
#define GetFullPathName u_GetFullPathName
#undef GetFileAttributes
#define GetFileAttributes u_GetFileAttributes
#undef SetFileAttributes
#define SetFileAttributes u_SetFileAttributes
#undef CreateDirectory
#define CreateDirectory u_CreateDirectory
#undef DeleteFile
#define DeleteFile u_DeleteFile
#undef CopyFile
#define CopyFile u_CopyFile
#undef FindFirstFile
#define FindFirstFile u_FindFirstFile
#undef FindNextFile
#define FindNextFile u_FindNextFile
#undef GetTempPath
#define GetTempPath u_GetTempPath
#undef GetWindowsDirectory
#define GetWindowsDirectory u_GetWindowsDirectory
#undef GetSystemDirectory
#define GetSystemDirectory u_GetSystemDirectory
#undef GetEnvironmentVariable
#define GetEnvironmentVariable u_GetEnvironmentVariable
#define WinExec u_WinExec
#undef CreateProcess
#define CreateProcess u_CreateProcess
#undef RegSetValueEx
#define RegSetValueEx u_RegSetValueEx
#undef RegQueryValueEx
#define RegQueryValueEx u_RegQueryValueEx
#endif

#endif
