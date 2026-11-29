/*
 * EXPORTMOD.C -- StarStereo 1.9's figures (eps, pdf, dxf, hpgl), by the EXPORT
 * module: core/export.c compiled as a module (field/modapi.h). This is the
 * core's side, net_export as everything else calls it; the file the module
 * writes to and the figure it draws into are services every module has
 * (MODLOAD.C). 5.6 KB of the exporters is in memory only while a figure is
 * written.
 */
#include <stdio.h>
#include <string.h>
#include "data.h"
#include "export.h"
#include "modapi.h"
#include "modload.h"

int net_export(const char *path, int fmt, const char *name, char *msg)
{
    mod_export e;
    int r;
    /* the contours' counts first, before the module takes its memory: a figure is whole or not written (asked for
       contours, it never comes out without them -- `contour off` writes the rest) */
    if (n && contour && cdirty) data_count(contour, proj, 0, 0);
    if (n && contour && !HAVE_COUNTS) { strcpy(msg, "no memory left for the contours (6 KB): contour off writes the rest"); return 0; }
    e.path = MOD_DATA(path); e.name = MOD_DATA(name);
    r = mod_call("EXPORT", fmt, MOD_DATA(&e));
    if (r < 0) { sprintf(msg, "%s: %s", path, mod_why(r)); return 0; }
    if (r == 3) { strcpy(msg, "no such format"); return 0; }
    if (r == 1) { sprintf(msg, "can't write %s", path); return 0; }
    if (r == 2) { sprintf(msg, "couldn't write %s", path); return 0; }
    sprintf(msg, "the net is in %s", path);
    return 1;
}
