/* RUNNER.EXE -- a Win16 shell (SYSTEM.INI shell=) that times programs inside Windows 3.1, unattended.
 * Reads C:\BENCH\RUN.TXT, one test a line:   label|CLASS|command line
 *   CLASS: the window class of the program's main window (StarStereoFrame, Progman), or - for none expected.
 * For each: WinExec, then the times (GetTickCount, ms, from the launch) at which
 *   win   -- the main window exists
 *   ready -- the program is idle: it gave the CPU back and kept it given for 750 ms (Windows 3.1 is cooperative:
 *            the runner only runs when every other task has nothing to do, its paints included)
 *   gone  -- the program's task is gone (if it is still there when ready, WM_CLOSE is posted; a "save changes?"
 *            box is answered No)
 * appended to C:\BENCH\TIMES.TXT as "W label win ready gone". Then ExitWindows: back to DOS.
 * The first line written is "W shell <ms since Windows started>". */
#include <windows.h>
#include <toolhelp.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dos.h>

#define LOG "C:\\BENCH\\TIMES.TXT"
#define LIMIT 900000UL                                   /* (15 min of the machine's time a test, at most) */

static void logs(const char *s)
{
    FILE *f = fopen(LOG, "a");
    if (f) { fputs(s, f); fclose(f); }
}
static void pump(void)
{
    MSG m;
    while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }
}
static int task_alive(HTASK t)
{
    TASKENTRY te;
    te.dwSize = sizeof te;
    if (!TaskFirst(&te)) return 0;
    do { if (te.hTask == t) return 1; } while (TaskNext(&te));
    return 0;
}
static int ntasks(void)
{
    TASKENTRY te;
    int n = 0;
    te.dwSize = sizeof te;
    if (!TaskFirst(&te)) return 0;
    do n++; while (TaskNext(&te));
    return n;
}
static HTASK newest_task(HTASK *before, int nb)    /* a task not in the list from before the launch */
{
    TASKENTRY te;
    int i;
    te.dwSize = sizeof te;
    if (!TaskFirst(&te)) return 0;
    do {
        for (i = 0; i < nb; i++) if (before[i] == te.hTask) break;
        if (i == nb) return te.hTask;
    } while (TaskNext(&te));
    return 0;
}
static HWND box_of(HTASK t)                        /* a dialog box (a MessageBox) of that task's, if one is up */
{
    HWND w = GetWindow(GetDesktopWindow(), GW_CHILD);
    char cls[32];
    while (w) {
        if (IsWindowVisible(w) && GetWindowTask(w) == t && GetClassName(w, cls, sizeof cls) && !strcmp(cls, "#32770")) return w;
        w = GetWindow(w, GW_HWNDNEXT);
    }
    return 0;
}

static DWORD bios_ticks(void)                      /* the BIOS clock (0040:006C), DOS's TICK's clock */
{
    WORD sel = LOWORD((DWORD)GetProcAddress(GetModuleHandle("KERNEL"), "__0040H"));
    return sel ? *(DWORD far *)MK_FP(sel, 0x6C) : 0;
}
static void tasks_said(const char *label, UINT hinst)
{
    TASKENTRY te;
    char out[400];
    sprintf(out, "D %s hinst=%04X:", label, hinst);
    te.dwSize = sizeof te;
    if (TaskFirst(&te)) do { char m[24]; sprintf(m, " %s/%04X/%04X", te.szModule, te.hTask, te.hInst); if (strlen(out) + strlen(m) < sizeof out - 2) strcat(out, m); } while (TaskNext(&te));
    strcat(out, "\n");
    logs(out);
}

static void one(char *line)
{
    char *label = line, *cls, *cmd, out[200];
    HTASK before[64], t = 0;
    int nb = 0, closed = 0;
    TASKENTRY te;
    DWORD t0, now, win = 0, ready = 0, gone = 0, last, calm, maxgap = 0;
    long loops = 0;
    DWORD hold = 0;
    int first = 1, rdy = 0;
    HWND fw = 0;
    UINT r;
    if (!(cls = strchr(label, '|'))) return;
    *cls++ = 0;
    if (!(cmd = strchr(cls, '|'))) return;
    *cmd++ = 0;
    {   char *h = strrchr(cmd, '|'); if (h) { *h++ = 0; hold = (DWORD)atol(h); } }   /* label|class|cmd|hold: kept up hold ms (to be seen) */
    te.dwSize = sizeof te;
    if (TaskFirst(&te)) do { if (nb < 64) before[nb++] = te.hTask; } while (TaskNext(&te));
    t0 = GetTickCount();
    r = WinExec(cmd, SW_SHOWNORMAL);
    if (r < 32) { sprintf(out, "W %s failed %u\n", label, r); logs(out); return; }
    last = calm = GetTickCount();
    for (;;) {
        pump();
        now = GetTickCount();
        loops++;
        if (first) { tasks_said(label, r); first = 0; }
        if (!t) t = newest_task(before, nb);
        if (!win && strcmp(cls, "-") && (fw = FindWindow(cls, NULL)) != 0) win = now - t0;
        if (t && !task_alive(t)) { gone = now - t0; break; }
        if (!t && loops > 1) { gone = now - t0; break; }                /* (never seen as a task: over before the runner ran) */
        /* calm: the runner has run with no gap over 100 ms since `calm` began */
        if (now - last > 100) { calm = now; if (now - last > maxgap) maxgap = now - last; }
        last = now;
        if (!rdy && (win || !strcmp(cls, "-")) && now - calm >= 750) { ready = calm - t0; rdy = 1; }
        if (rdy && !closed && now - t0 >= ready + 750 + hold) {
            if (fw && IsWindow(fw)) { PostMessage(fw, WM_CLOSE, 0, 0); closed = 1; }
        }
        if (closed) { HWND b = t ? box_of(t) : 0; if (b) PostMessage(b, WM_COMMAND, IDNO, 0); }
        if (now - t0 > LIMIT) { sprintf(out, "W %s timeout\n", label); logs(out); return; }
    }
    sprintf(out, "W %s %lu %lu %lu %ld %lu\n", label, win, ready, gone, loops, maxgap);
    logs(out);
}

int PASCAL WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR args, int show)
{
    char out[80], line[300];
    FILE *f;
    (void)inst; (void)prev; (void)args; (void)show;
    sprintf(out, "W shell %lu %d %lu\n", GetTickCount(), ntasks(), bios_ticks());
    logs(out);
    if ((f = fopen("C:\\BENCH\\RUN.TXT", "r")) != 0) {
        while (fgets(line, sizeof line, f)) {
            size_t k = strlen(line);
            while (k && (line[k - 1] == '\n' || line[k - 1] == '\r' || line[k - 1] == ' ')) line[--k] = 0;
            if (!k || line[0] == ';') continue;
            one(line);
        }
        fclose(f);
    }
    logs("W done\n");
    ExitWindows(0, 0);
    return 0;
}
