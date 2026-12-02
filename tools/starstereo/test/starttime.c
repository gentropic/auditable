/* STARTTIME.C -- how soon STAR93 is there, timed from outside as a user's double click meets it, WITHOUT disturbing it:
   no polling. A poller (EnumWindows in a loop, SendMessageTimeout) holds the window manager's lock that every window,
   menu and paint call of the program being timed needs too, and made STAR93's start look three to five times slower
   than it is. Here:
     - visible: a WinEvent hook (out of context, on a thread of its own) told when the program's first top-level
       window is shown -- Windows calls it, nothing asks;
     - ready: WaitForInputIdle, which the system signals when the program's thread first waits for input with none
       waiting -- its message loop running, a click taken at once.
   The program is started suspended so that the hook is in place before it runs; the clock starts as it is resumed.
   The median of N runs, each closed by its PID afterwards.
     starttime STAR93.EXE [N] [arguments...] */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static LARGE_INTEGER f, t0;
static volatile LONG shown_at = -1;                      /* microseconds after t0 (-1: not yet) */
static DWORD want;
static HANDLE hooked;
static void CALLBACK on_show(HWINEVENTHOOK h, DWORD ev, HWND w, LONG obj, LONG child, DWORD th, DWORD ms)
{
    LARGE_INTEGER t;
    (void)h; (void)ev; (void)child; (void)th; (void)ms;
    if (obj != OBJID_WINDOW || !w || GetParent(w) || shown_at >= 0) return;
    QueryPerformanceCounter(&t);
    shown_at = (LONG)(1000000.0 * (t.QuadPart - t0.QuadPart) / f.QuadPart);
}
static DWORD WINAPI hook_thread(LPVOID p)
{
    MSG m;
    HWINEVENTHOOK h = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, NULL, on_show, (DWORD)(DWORD_PTR)p, 0,
                                      WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    PeekMessage(&m, NULL, 0, 0, PM_NOREMOVE);            /* (a queue, before saying it's ready) */
    SetEvent(hooked);
    while (GetMessage(&m, NULL, 0, 0)) DispatchMessage(&m);
    UnhookWinEvent(h);
    return 0;
}
static int cmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }

int main(int argc, char **argv)
{
    int n = argc > 2 ? atoi(argv[2]) : 7, r, i;
    double vis[64], ready[64];
    char line[2048];
    if (argc < 2) { printf("starttime STAR93.EXE [N] [arguments...]\n"); return 2; }
    if (n > 64) n = 64;
    snprintf(line, sizeof line, "\"%s\"", argv[1]);
    for (i = 3; i < argc; i++) { strncat(line, " ", sizeof line - strlen(line) - 1); strncat(line, argv[i], sizeof line - strlen(line) - 1); }
    QueryPerformanceFrequency(&f);
    hooked = CreateEvent(NULL, FALSE, FALSE, NULL);
    for (r = 0; r < n; r++) {
        STARTUPINFOA si; PROCESS_INFORMATION pi; LARGE_INTEGER t; HANDLE th; DWORD tid;
        memset(&si, 0, sizeof si); si.cb = sizeof si;
        shown_at = -1;
        if (!CreateProcessA(NULL, line, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, NULL, &si, &pi)) { printf("can't start it\n"); return 1; }
        want = pi.dwProcessId;
        th = CreateThread(NULL, 0, hook_thread, (LPVOID)(DWORD_PTR)want, 0, &tid);
        WaitForSingleObject(hooked, 5000);
        QueryPerformanceCounter(&t0);
        ResumeThread(pi.hThread);
        WaitForInputIdle(pi.hProcess, 10000);
        QueryPerformanceCounter(&t);
        ready[r] = 1000.0 * (t.QuadPart - t0.QuadPart) / f.QuadPart;
        Sleep(300);                                      /* (the hook's news, if it came late) */
        vis[r] = shown_at >= 0 ? shown_at / 1000.0 : -1;
        PostThreadMessage(tid, WM_QUIT, 0, 0); WaitForSingleObject(th, 2000); CloseHandle(th);
        TerminateProcess(pi.hProcess, 0);
        WaitForSingleObject(pi.hProcess, 2000);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        printf("run %d: visible %.0f ms, ready %.0f ms\n", r + 1, vis[r], ready[r]);
        Sleep(200);
    }
    qsort(vis, n, sizeof *vis, cmp); qsort(ready, n, sizeof *ready, cmp);
    printf("median: visible %.0f ms, ready %.0f ms\n", vis[n / 2], ready[n / 2]);
    return 0;
}
