/* Win32s probe 1: Open Watcom's ordinary Windows startup (the C runtime), then a message box. */
#include <windows.h>
int PASCAL WinMain(HINSTANCE i, HINSTANCE p, LPSTR c, int s)
{
    (void)i; (void)p; (void)c; (void)s;
    MessageBox(NULL, "Probe 1: the C runtime started.", "Win32s probe", MB_OK);
    return 0;
}
