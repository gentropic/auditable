/*
 * MOD_HELP.C -- STAR19's help screen, as a module (MODAPI.H): the first one,
 * and the plainest -- text out, a key in -- so the loader, the far calls and
 * the data segments are proved on something that can't hide a mistake.
 * Compiled -mc -zu -s, with no C library: a module has no C runtime.
 */
#include "modapi.h"

static const char *const HELP[] = {      /* (78 columns: the 80-column screen without a wrap) */
    "  (c) 1989-1991 Geoscientific Chaos Union.",
    "",
    "  open FILE           measurements: DAT, CSV, TXT (dip direction/dip, or",
    "                      trend/plunge)",
    "  add 045/30 l 200/40 type them in: planes; after l, lines (trend/plunge);",
    "                      p back to planes; 30->120 is a line anywhere",
    "  list  del N         the data: list it, delete row N",
    "  save FILE           save it (wuffle's field-log columns)",
    "  net schmidt|wulff   equal-area or equal-angle",
    "  poles on|off   circles on|off|auto   stats on|off      what is drawn",
    "  contour kamb|1%|off contours (counting takes a while on an 8086)",
    "  screen MODE         cga herc ega mcga vga text (text: any PC at all)",
    "  eps|pdf|dxf|hpgl F  the figure: a journal, a CAD drawing, a plotter",
    "  print [FILE]        the dot-matrix printer (LPT1, Epson), or into FILE",
    "  com [1|2]           readings down a cable (9600 8N1), a line each;",
    "                      Ctrl+Z or Esc ends",
    "  run SCRIPT          these commands from a file, a line each (# a remark;",
    "                      a first line gcs 1 asks for whole commands)",
    "  dir  help  quit     any beginning of a command will do; Up repeats",
    "",
    "  On a 386, STARSTER.EXE is the full DOS program; under Windows, STAR93.EXE.",
    0 };

static void line(const mod_svc __far *svc, const char __far *s) { S_PUTS(svc, s); S_PUTS(svc, "\n"); }

int __far __loadds mod_main(const mod_svc __far *svc, int op, void __far *arg)
{
    int i;
    (void)arg;
    if (svc->version != MOD_VERSION || op != 0) return -1;
    S_PUTS(svc, "\n  "); line(svc, svc->product);
    for (i = 0; HELP[i]; i++) line(svc, HELP[i]);
    return 0;
}
