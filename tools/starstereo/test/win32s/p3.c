/* Win32s probe 3: probe 1 built as STAR93.EXE is (-fpc -ox), with the engine linked in and some of the C
   library STAR93 uses (sprintf, fopen, realloc through data_new) */
#include <windows.h>
#include <stdio.h>
#include "net.h"
int PASCAL WinMain(HINSTANCE i, HINSTANCE p, LPSTR c, int s)
{
    char t[120];
    FILE *f;
    (void)i; (void)p; (void)c; (void)s;
    MessageBox(NULL, "Probe 3: WinMain (engine linked).", "Win32s probe", MB_OK);
    data_new();
    f = fopen("C:\\STAR93\\FIELD94.DAT", "r");
    sprintf(t, "Probe 3: data_new done, fopen %s, %ld rows.", f ? "ok" : "failed", nrows);
    if (f) fclose(f);
    MessageBox(NULL, t, "Win32s probe", MB_OK);
    return 0;
}
