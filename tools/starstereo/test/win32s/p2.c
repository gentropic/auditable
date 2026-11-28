/* Win32s probe 2: no C runtime at all -- the program starts here, says so, and ends. */
#include <windows.h>
void __stdcall probe_start(void)
{
    MessageBoxA(NULL, "Probe 2: no C runtime.", "Win32s probe", MB_OK);
    ExitProcess(0);
}
