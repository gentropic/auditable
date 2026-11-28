/* Win32s probe 4: probe 1, importing COMDLG32 (GetOpenFileName referenced, called only with an argument) */
#include <windows.h>
#include <commdlg.h>
#include <string.h>
int PASCAL WinMain(HINSTANCE i, HINSTANCE p, LPSTR c, int s)
{
    OPENFILENAME of;
    char path[260] = "";
    (void)p; (void)s;
    MessageBox(NULL, "Probe 4: WinMain (COMDLG32 imported).", "Win32s probe", MB_OK);
    if (c && *c) {
        memset(&of, 0, sizeof of);
        of.lStructSize = sizeof of; of.hInstance = i; of.lpstrFile = path; of.nMaxFile = sizeof path;
        of.lpstrFilter = "All\0*.*\0";
        GetOpenFileName(&of);
    }
    return 0;
}
