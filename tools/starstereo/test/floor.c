/* FLOOR.C -- the least a Windows program can do to be there: one class, one window with a one-item menu, shown,
   painted, its message loop. startup.mjs times it beside STAR93 on the same machine, in the same minute, as the
   floor STAR93's start is held to (built 32-bit, as STAR93 is). */
#include <windows.h>
static LRESULT CALLBACK P(HWND w, UINT m, WPARAM a, LPARAM b)
{
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(w, m, a, b);
}
int WINAPI WinMain(HINSTANCE i, HINSTANCE p, LPSTR c, int s)
{
    WNDCLASSA wc;
    MSG m;
    HWND w;
    HMENU menu = CreateMenu(), sub = CreatePopupMenu();
    (void)p; (void)c;
    AppendMenuA(sub, MF_STRING, 1, "&Open");
    AppendMenuA(menu, MF_POPUP, (UINT_PTR)sub, "&File");
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = P; wc.hInstance = i; wc.lpszClassName = "Floor";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassA(&wc);
    w = CreateWindowA("Floor", "Floor", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, NULL, menu, i, NULL);
    ShowWindow(w, s);
    UpdateWindow(w);
    while (GetMessageA(&m, NULL, 0, 0)) { TranslateMessage(&m); DispatchMessageA(&m); }
    return 0;
}
