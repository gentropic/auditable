/* Win32s probe 6: Program Manager's DDE from a Win32s program -- each command sent on its own, and what came back
   (DdeGetLastError: 0 is done, 4009 is "not processed"), in one box at the end */
#include <windows.h>
#include <ddeml.h>
#include <stdio.h>
#include <string.h>
static HDDEDATA CALLBACK cb(UINT t, UINT f, HCONV c, HSZ a, HSZ b, HDDEDATA d, DWORD x, DWORD y)
{ (void)t; (void)f; (void)c; (void)a; (void)b; (void)d; (void)x; (void)y; return 0; }
int PASCAL WinMain(HINSTANCE i, HINSTANCE p, LPSTR c, int s)
{
    static const char *const cmds[] = {
        "[CreateGroup(Probe)]",
        "[AddItem(C:\\WINDOWS\\NOTEPAD.EXE,Plain)]",
        "[AddItem(\"C:\\WINDOWS\\NOTEPAD.EXE\",Quoted)]",
        "[AddItem(\"C:\\WINDOWS\\NOTEPAD.EXE C:\\AUTOEXEC.BAT\",With an argument)]",
        "[AddItem(C:\\WINDOWS\\NOTEPAD.EXE,Icon 0,C:\\WINDOWS\\NOTEPAD.EXE,0)]",
        "[CreateGroup(Probe2)][AddItem(C:\\WINDOWS\\NOTEPAD.EXE,Two in one)]",
    };
    char out[1200], t[200];
    DWORD inst = 0;
    HSZ hs;
    HCONV conv;
    int k;
    (void)i; (void)p; (void)c; (void)s;
    out[0] = 0;
    if (DdeInitialize(&inst, (PFNCALLBACK)cb, APPCMD_CLIENTONLY, 0) != DMLERR_NO_ERROR) { MessageBox(NULL, "no DDEML", "probe 6", MB_OK); return 1; }
    hs = DdeCreateStringHandle(inst, "PROGMAN", CP_WINANSI);
    for (k = 0; k < (int)(sizeof cmds / sizeof *cmds); k++) {
        HDDEDATA r;
        conv = DdeConnect(inst, hs, hs, NULL);
        if (!conv) { sprintf(t, "%d: no connect %04X\n", k, DdeGetLastError(inst)); strcat(out, t); continue; }
        r = DdeClientTransaction((LPBYTE)cmds[k], (DWORD)strlen(cmds[k]) + 1, conv, 0, 0, XTYP_EXECUTE, 15000, NULL);
        sprintf(t, "%d: %s %04X  %.40s\n", k, r ? "ok" : "NO", DdeGetLastError(inst), cmds[k]);
        strcat(out, t);
        DdeDisconnect(conv);
    }
    DdeFreeStringHandle(inst, hs);
    DdeUninitialize(inst);
    MessageBox(NULL, out, "probe 6", MB_OK);
    return 0;
}
