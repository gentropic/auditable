/*
 * SETUP.C -- SETUP.EXE on the disks: what a Windows user of 1993 types (A:\SETUP, in Program Manager's File > Run),
 * and nothing more than a way in -- it runs STAR93.EXE /INSTALL from beside itself (INSTALL.C does the work). A
 * 32-bit program, so Win32s runs it on Windows 3.1 and any Windows since does; under DOS its stub says so. No C
 * runtime (a few KB, not fifty, on a disk with none to spare): it starts at setup_start, and uses Windows' own lstr.
 */
#include <windows.h>

void __cdecl setup_start(void)
{
    char dir[MAX_PATH], me[MAX_PATH + 24];
    int k, sp = 0;
    if (!GetModuleFileName(NULL, dir, MAX_PATH)) ExitProcess(1);
    for (k = lstrlen(dir); k > 0 && dir[k - 1] != '\\'; k--) ;
    dir[k] = 0;                                           /* (the folder, with its \) */
    for (k = 0; dir[k]; k++) if (dir[k] == ' ') sp = 1;
    lstrcpy(me, sp ? "\"" : "");                          /* a folder with a space: quoted (Windows 95 on); */
    lstrcat(me, dir);                                     /* Windows 3.1 knows no quotes, and has no spaces */
    lstrcat(me, sp ? "STAR93.EXE\" /INSTALL" : "STAR93.EXE /INSTALL");
    if (WinExec(me, SW_SHOWNORMAL) <= 31) {
        MessageBox(NULL, "STAR93.EXE isn't beside SETUP.EXE: Setup needs the whole disk.", "StarStereo Setup", MB_OK | MB_ICONSTOP);
        ExitProcess(1);
    }
    ExitProcess(0);
}
