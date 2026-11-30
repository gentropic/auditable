/*
 * LIVE.C -- this window, driven by another program (an AI assistant through mcp/starstereo_mcp.py, a script): a
 * named pipe, \\.\pipe\starstereo-PID, that takes the console's lines and answers as /PIPE does -- what was said,
 * then ok or error: why. Each line also shows in the console, so whoever sits at the window sees what was done to it.
 *
 * Off unless asked: Tools > Let other programs drive this window, for the session, or STAR93 /LISTEN as it starts.
 * Local only (remote clients refused) and this user's only (the pipe's access list names this user and no one else;
 * if that list can't be made, the window doesn't listen). No thread: a timer looks at the pipe every 50 ms, between
 * the window's other messages, as a click would come -- and not while a dialog, a menu or a cell being edited has the
 * window. Windows NT on: every call here is found at run time, so Windows 3.1 and 95 run the program as ever, and
 * simply don't offer it.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "app.h"

#ifndef PIPE_REJECT_REMOTE_CLIENTS
#define PIPE_REJECT_REMOTE_CLIENTS 0x00000008
#endif
#define LIVE_TIMER 7701

typedef HANDLE (WINAPI *cnp_fn)(LPCSTR, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, LPSECURITY_ATTRIBUTES);
typedef BOOL (WINAPI *conn_fn)(HANDLE, LPOVERLAPPED);
typedef BOOL (WINAPI *disc_fn)(HANDLE);
typedef BOOL (WINAPI *peek_fn)(HANDLE, LPVOID, DWORD, LPDWORD, LPDWORD, LPDWORD);
typedef BOOL (WINAPI *state_fn)(HANDLE, LPDWORD, LPDWORD, LPDWORD);
typedef BOOL (WINAPI *opt_fn)(HANDLE, DWORD, PHANDLE);
typedef BOOL (WINAPI *gti_fn)(HANDLE, int, LPVOID, DWORD, PDWORD);
typedef BOOL (WINAPI *sidstr_fn)(PSID, LPSTR *);
typedef BOOL (WINAPI *sdstr_fn)(LPCSTR, DWORD, PSECURITY_DESCRIPTOR *, PULONG);

static cnp_fn p_create; static conn_fn p_connect; static disc_fn p_disconnect; static peek_fn p_peek; static state_fn p_state;
static opt_fn p_optok; static gti_fn p_tokinfo; static sidstr_fn p_sidstr; static sdstr_fn p_sdstr;
static HANDLE pipe = INVALID_HANDLE_VALUE;
static int connected, busy;
static char name[64], line[1024];
static int nline;

int live_supported(void)
{
    static int v = -1;
    HMODULE k, a;
    if (v >= 0) return v;
    v = 0;
    if (!wide_on()) return 0;                            /* (NT on: 3.1's and 95's named pipes are clients' only) */
    k = GetModuleHandle("KERNEL32.DLL"); a = LoadLibrary("ADVAPI32.DLL");
    if (!k || !a) return 0;
    p_create = (cnp_fn)GetProcAddress(k, "CreateNamedPipeA"); p_connect = (conn_fn)GetProcAddress(k, "ConnectNamedPipe");
    p_disconnect = (disc_fn)GetProcAddress(k, "DisconnectNamedPipe"); p_peek = (peek_fn)GetProcAddress(k, "PeekNamedPipe");
    p_state = (state_fn)GetProcAddress(k, "SetNamedPipeHandleState");
    p_optok = (opt_fn)GetProcAddress(a, "OpenProcessToken"); p_tokinfo = (gti_fn)GetProcAddress(a, "GetTokenInformation");
    p_sidstr = (sidstr_fn)GetProcAddress(a, "ConvertSidToStringSidA");
    p_sdstr = (sdstr_fn)GetProcAddress(a, "ConvertStringSecurityDescriptorToSecurityDescriptorA");
    v = p_create && p_connect && p_disconnect && p_peek && p_state && p_optok && p_tokinfo && p_sidstr && p_sdstr;
    return v;
}
int live_on(void) { return pipe != INVALID_HANDLE_VALUE; }

static void mode(DWORD m) { p_state(pipe, &m, NULL, NULL); }    /* PIPE_NOWAIT to look; PIPE_WAIT to answer */

static void CALLBACK tick(HWND w, UINT m, UINT id, DWORD t)
{
    DWORD avail = 0, got = 0, e;
    char buf[512];
    (void)w; (void)m; (void)id; (void)t;
    if (busy || pipe == INVALID_HANDLE_VALUE) return;
    if (!IsWindowEnabled(frame) || GetCapture() || table_editor()) return;   /* (a dialog, a menu, a cell: not now) */
    busy = 1;
    if (!connected) {
        if (p_connect(pipe, NULL) || (e = GetLastError()) == ERROR_PIPE_CONNECTED) {
            connected = 1; nline = 0;
            con_make(); work_show(TAB_CONSOLE);          /* (the console in view: what the program does shows there) */
            con_print("(a program is driving this window)");
            app_status("a program is driving this window: what it does shows in the console");
        } else if (e == ERROR_NO_DATA) p_disconnect(pipe);           /* (it came and went) */
        busy = 0;
        return;
    }
    if (!p_peek(pipe, NULL, 0, NULL, &avail, NULL)) {              /* gone: the next one may come */
        p_disconnect(pipe); connected = 0;
        con_print("(the program driving this window let go)");
        busy = 0;
        return;
    }
    while (avail > 0 && ReadFile(pipe, buf, avail < sizeof buf ? avail : sizeof buf, &got, NULL) && got > 0) {
        DWORD i;
        avail -= got;
        for (i = 0; i < got; i++) {
            char c = buf[i];
            if (c == '\r') continue;
            if (c != '\n') { if (nline < (int)sizeof line - 1) line[nline++] = c; continue; }
            line[nline] = 0; nline = 0;
            mode(PIPE_READMODE_BYTE | PIPE_WAIT);
            if (con_live(line, pipe) < 0) {                          /* quit: this session over, the window stays */
                FlushFileBuffers(pipe);
                p_disconnect(pipe); connected = 0;
                con_print("(the program driving this window said quit)");
                mode(PIPE_READMODE_BYTE | PIPE_NOWAIT);
                busy = 0;
                return;
            }
            mode(PIPE_READMODE_BYTE | PIPE_NOWAIT);
        }
    }
    busy = 0;
}

/* the access list: this user, all access; no one else at all ("P": nothing inherited). 0 if it can't be made */
static PSECURITY_DESCRIPTOR this_user_only(void)
{
    HANDLE tok;
    BYTE tu[256];
    DWORD n;
    LPSTR sid = NULL;
    char sddl[200];
    PSECURITY_DESCRIPTOR sd = NULL;
    if (!p_optok(GetCurrentProcess(), TOKEN_QUERY, &tok)) return NULL;
    if (p_tokinfo(tok, 1 /* TokenUser */, tu, sizeof tu, &n) && p_sidstr(((TOKEN_USER *)tu)->User.Sid, &sid)) {
        sprintf(sddl, "D:P(A;;GA;;;%.150s)", sid);
        if (!p_sdstr(sddl, 1 /* SDDL_REVISION_1 */, &sd, NULL)) sd = NULL;
        LocalFree(sid);
    }
    CloseHandle(tok);
    return sd;
}

int live_start(char *msg)
{
    SECURITY_ATTRIBUTES sa;
    PSECURITY_DESCRIPTOR sd;
    if (live_on()) { sprintf(msg, "other programs can drive this window: %s", name); return 1; }
    if (!live_supported()) { strcpy(msg, "other programs can drive a window from Windows NT, 2000 and since"); return 0; }
    if (!(sd = this_user_only())) { strcpy(msg, "couldn't make the pipe yours alone, so it isn't made"); return 0; }
    sa.nLength = sizeof sa; sa.lpSecurityDescriptor = sd; sa.bInheritHandle = FALSE;
    sprintf(name, "\\\\.\\pipe\\starstereo-%lu", (unsigned long)GetCurrentProcessId());
    pipe = p_create(name, PIPE_ACCESS_DUPLEX | 0x00080000 /* FILE_FLAG_FIRST_PIPE_INSTANCE */,
                    PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 65536, 65536, 0, &sa);
    LocalFree(sd);
    if (pipe == INVALID_HANDLE_VALUE) { sprintf(msg, "couldn't make %s", name); return 0; }
    connected = 0; nline = 0;
    SetTimer(frame, LIVE_TIMER, 50, (TIMERPROC)tick);
    sprintf(msg, "other programs can drive this window, from this computer and this user only: %s", name);
    return 1;
}
void live_stop(void)
{
    if (!live_on()) return;
    KillTimer(frame, LIVE_TIMER);
    if (connected) p_disconnect(pipe);
    CloseHandle(pipe);
    pipe = INVALID_HANDLE_VALUE; connected = 0;
}
