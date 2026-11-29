/* SMOOTH.H -- the net drawn antialiased into a 24-bit buffer (see SMOOTH.C) */
#ifndef SMOOTH_H
#define SMOOTH_H

#include <windows.h>
#include "net.h"

int smooth_picture(HDC dc, const RECT *rc, int u, const char *name, const char *hint, const COLORREF *pal, canvas *out);

#endif
