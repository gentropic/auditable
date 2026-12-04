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

/* ---- steps: a test that is driven, not only timed (label|CLASS|cmd|!step;step;...), each step's outcome logged as
 * "A label ..." lines. A step that waits and doesn't see what it waits for stops the rest ("A label stuck ...").
 *   wait=CLASS        the window of that class (120 s at most); the one later steps send to
 *   calm=MS           the runner left to run, no gap over 100 ms, for MS (the program idle)
 *   cmd=ID            WM_COMMAND ID posted to the window (a menu's item)
 *   exec=COMMAND      WinExec, not followed (Program Manager, for Setup's group)
 *   save=PATH,TYPE    the save dialog (common dialog's edt1/cmb1): the name, the type's place in the list, OK
 *   box=ID            the next dialog box anyone shows: its words logged, ID pressed (1 OK, 2 Cancel, 6 Yes, 7 No)
 *   nobox=MS          no dialog box for MS ("A label nobox" -- or the box's words, and OK pressed)
 *   close=CLASS       WM_CLOSE to that class's window if there is one, and its going waited for */
static HTASK me;
static void idle(DWORD ms)
{
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < ms) pump();
}
static HWND any_box(void)                          /* a dialog box up, not the runner's */
{
    HWND w = GetWindow(GetDesktopWindow(), GW_CHILD);
    char cls[32];
    while (w) {
        if (IsWindowVisible(w) && GetWindowTask(w) != me && GetClassName(w, cls, sizeof cls) && !strcmp(cls, "#32770")) return w;
        w = GetWindow(w, GW_HWNDNEXT);
    }
    return 0;
}
static void words_of(HWND b, char *out, int n)     /* a box's title, then its static texts */
{
    HWND c;
    char cls[16], t[200], *p;
    GetWindowText(b, out, n);
    for (c = GetWindow(b, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        if (!GetClassName(c, cls, sizeof cls) || lstrcmpi(cls, "Static")) continue;
        t[0] = 0; GetWindowText(c, t, sizeof t);
        if (t[0] && (int)(strlen(out) + strlen(t) + 3) < n) { strcat(out, " | "); strcat(out, t); }
    }
    for (p = out; *p; p++) if (*p == '\r' || *p == '\n') *p = ' ';
}
static HWND wait_box(DWORD ms)
{
    DWORD t0 = GetTickCount();
    HWND b;
    while (!(b = any_box())) { if (GetTickCount() - t0 > ms) return 0; pump(); }
    idle(300);                                     /* (drawn and settled) */
    return any_box();
}
static int wait_gone(HWND w, DWORD ms)
{
    DWORD t0 = GetTickCount();
    while (IsWindow(w) && IsWindowVisible(w)) { if (GetTickCount() - t0 > ms) return 0; pump(); }
    return 1;
}
static void press(HWND d, int id)                  /* a box's button: the one with that id, or (OK asked for, none with
                                                      IDOK) its only button -- whatever id Windows gave it */
{
    HWND c = GetDlgItem(d, id), k;
    char cls[16], out[80];
    int n = 0;
    if (!c && id == IDOK) {
        for (k = GetWindow(d, GW_CHILD); k; k = GetWindow(k, GW_HWNDNEXT))
            if (GetClassName(k, cls, sizeof cls) && !lstrcmpi(cls, "Button")) { c = k; n++; }
        if (n == 1) { id = GetDlgCtrlID(c); sprintf(out, "A - the only button's id is %d\n", id); logs(out); }
        else c = 0;
    }
    PostMessage(d, WM_COMMAND, id, MAKELONG(c, BN_CLICKED));
}
static void steps(const char *label, char *s, HWND *fw)
{
    char out[400], words[300], *nx, *arg;
    HWND b, c;
    DWORD t0;
    int k = 0;
    for (; s && *s; s = nx, k++) {
        if ((nx = strchr(s, ';')) != 0) *nx++ = 0;
        if ((arg = strchr(s, '=')) != 0) *arg++ = 0; else arg = "";
        if (!strcmp(s, "wait")) {
            t0 = GetTickCount();
            while (!(*fw = FindWindow(arg, NULL))) { if (GetTickCount() - t0 > 120000UL) goto stuck; pump(); }
        } else if (!strcmp(s, "calm")) {
            DWORD last = GetTickCount(), calm = last, now;
            t0 = last;
            for (;;) { pump(); now = GetTickCount(); if (now - last > 100) calm = now; last = now; if (now - calm >= (DWORD)atol(arg)) break; if (now - t0 > 300000UL) goto stuck; }
        } else if (!strcmp(s, "cmd")) {
            if (!*fw || !IsWindow(*fw)) goto stuck;
            PostMessage(*fw, WM_COMMAND, atoi(arg), 0);
        } else if (!strcmp(s, "exec")) {
            UINT r = WinExec(arg, SW_SHOWNORMAL);
            sprintf(out, "A %s exec %u\n", label, r); logs(out);
            idle(2000);
        } else if (!strcmp(s, "save")) {
            char *ty = strrchr(arg, ',');
            HWND e;
            if (ty) *ty++ = 0;
            t0 = GetTickCount();
            for (;;) { b = any_box(); if (b && GetDlgItem(b, 0x480)) break; if (GetTickCount() - t0 > 120000UL) goto stuck; pump(); }
            idle(1500);
            e = GetDlgItem(b, 0x480);
            if (ty && (c = GetDlgItem(b, 0x470)) != 0) {
                SendMessage(c, CB_SETCURSEL, atoi(ty), 0);
                SendMessage(b, WM_COMMAND, 0x470, MAKELONG(c, CBN_SELCHANGE));
                idle(1500);                                /* (the list redone for the type: what it posts itself, done) */
            }
            {   const char *q;                             /* the name TYPED, as a person types it: the focus in the box,
                                                              what is there selected, each letter a WM_CHAR. A name only
                                                              SetWindowText'd (even marked modified) Windows 3.1's dialog
                                                              under Win32s ignores: it saved as its own NET.PNG, though the
                                                              box read back the name -- and a typed one reads back empty
                                                              from here: what the box says, from another task, is no guide */
                SetFocus(e);
                SendMessage(e, EM_SETSEL, 0, MAKELONG(0, -1));
                idle(200);
                for (q = arg; *q; q++) { PostMessage(e, WM_CHAR, (WPARAM)(unsigned char)*q, 1L); idle(30); }
                idle(1000);
                sprintf(out, "A %s save %s %s\n", label, arg, ty ? ty : "-"); logs(out);
            }
            press(b, IDOK);
            if (!wait_gone(b, 30000UL)) goto stuck;
        } else if (!strcmp(s, "box")) {
            if (!(b = wait_box(120000UL))) goto stuck;
            words_of(b, words, sizeof words);
            sprintf(out, "A %s box %s: %s\n", label, arg, words); logs(out);
            press(b, atoi(arg));
            if (!wait_gone(b, 30000UL)) goto stuck;
            idle(500);
        } else if (!strcmp(s, "nobox")) {
            if ((b = wait_box((DWORD)atol(arg))) != 0) {
                words_of(b, words, sizeof words);
                sprintf(out, "A %s unexpected: %s\n", label, words); logs(out);
                press(b, IDOK); wait_gone(b, 10000UL);
            } else { sprintf(out, "A %s nobox\n", label); logs(out); }
        } else if (!strcmp(s, "close")) {
            HWND w = FindWindow(arg, NULL);
            if (w) { PostMessage(w, WM_CLOSE, 0, 0); if (!wait_gone(w, 30000UL)) goto stuck; idle(500); }
            sprintf(out, "A %s closed %s %s\n", label, arg, w ? "yes" : "none"); logs(out);
        }
        continue;
stuck:
        sprintf(out, "A %s stuck at step %d (%s=%s)\n", label, k, s, arg); logs(out);
        return;
    }
    sprintf(out, "A %s steps done\n", label); logs(out);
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
    char *drive = 0;
    int first = 1, rdy = 0;
    HWND fw = 0;
    UINT r;
    if (!(cls = strchr(label, '|'))) return;
    *cls++ = 0;
    if (!(cmd = strchr(cls, '|'))) return;
    *cmd++ = 0;
    {   char *h = strrchr(cmd, '|');                    /* label|class|cmd|hold: kept up hold ms (to be seen); |!steps: driven */
        if (h) { *h++ = 0; if (*h == '!') drive = h + 1; else hold = (DWORD)atol(h); } }
    te.dwSize = sizeof te;
    if (TaskFirst(&te)) do { if (nb < 64) before[nb++] = te.hTask; } while (TaskNext(&te));
    t0 = GetTickCount();
    r = WinExec(cmd, SW_SHOWNORMAL);
    if (r < 32) { sprintf(out, "W %s failed %u\n", label, r); logs(out); return; }
    if (drive) {
        steps(label, drive, &fw);
        if (!strcmp(cls, "-")) {                   /* (no window of its own: done when its steps are -- not waiting on
                                                      what a step started, Program Manager for Setup's group) */
            sprintf(out, "W %s driven %lu\n", label, GetTickCount() - t0); logs(out);
            return;
        }
    }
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
    char out[80], line[1200];
    FILE *f;
    (void)inst; (void)prev; (void)args; (void)show;
    me = GetCurrentTask();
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
