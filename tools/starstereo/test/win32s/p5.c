/* Win32s probe 5: one 32-bit DLL loaded at run time -- v VERSION.DLL, r CRTDLL.DLL, c COMDLG32.DLL -- and a
   box saying whether it loaded (a box first, so a hang inside LoadLibrary is told from one before it) */
#include <windows.h>
#include <stdio.h>
int PASCAL WinMain(HINSTANCE i, HINSTANCE p, LPSTR c, int s)
{
    const char *dll = "VERSION.DLL";
    char t[120];
    HMODULE m;
    (void)i; (void)p; (void)s;
    while (c && *c == ' ') c++;
    if (c && (*c == 'r' || *c == 'R')) dll = "CRTDLL.DLL";
    if (c && (*c == 'c' || *c == 'C')) dll = "COMDLG32.DLL";
    sprintf(t, "Probe 5: loading %s ...", dll);
    MessageBox(NULL, t, "Win32s probe", MB_OK);
    m = LoadLibrary(dll);
    sprintf(t, "Probe 5: %s %s.", dll, m ? "loaded" : "did NOT load");
    MessageBox(NULL, t, "Win32s probe", MB_OK);
    return 0;
}
