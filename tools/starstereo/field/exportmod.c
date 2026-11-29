/*
 * EXPORTMOD.C -- StarStereo 1.9's figures (eps, pdf, dxf, hpgl), by the EXPORT
 * module: core/export.c compiled as a module (field/modapi.h). This is the
 * core's side -- net_export as everything else calls it, the file the module
 * writes to, and the bridge: a canvas whose drawing calls go on to the
 * module's far functions, so the engine's net_figure draws into the module.
 * 5.6 KB of the exporters is then in memory only while a figure is written.
 */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include "data.h"
#include "export.h"
#include "modapi.h"
#include "modload.h"

static FILE *of;
static int of_bad;
int mx_out_open(const char __far *path)
{
    char p[80];
    int k = 0;
    while (*path && k < (int)sizeof p - 1) p[k++] = *path++;
    p[k] = 0;
    of_bad = 0;
    return (of = fopen(p, "wb")) != 0;
}
void mx_out_write(const char __far *s, unsigned n)
{
    char t[64];
    unsigned k;
    if (!of) return;
    while (n) {                                          /* (far bytes, through a near buffer) */
        for (k = 0; k < n && k < sizeof t; k++) t[k] = s[k];
        if (fwrite(t, 1, k, of) != k) of_bad = 1;
        s += k; n -= k;
    }
}
long mx_out_tell(void) { return of ? ftell(of) : -1L; }
int mx_out_close(void)
{
    int ok = of && !of_bad && !ferror(of);
    if (of) fclose(of);
    of = 0;
    return ok;
}

/* the bridge: the canvas net_figure draws on hands each mark to the sink */
static const mod_sink __far *sink;
static void b_line(canvas *c, int x0, int y0, int x1, int y1, int col) { (void)c; sink->line(x0, y0, x1, y1, col); }
static void b_dline(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off) { (void)c; sink->dline(x0, y0, x1, y1, col, on, off); }
static void b_circle(canvas *c, int x, int y, int r, int col) { (void)c; sink->circle(x, y, r, col); }
static void b_fill(canvas *c, int x0, int y0, int x1, int y1, int col) { (void)c; sink->fill(x0, y0, x1, y1, col); }
static void b_rect(canvas *c, int x0, int y0, int x1, int y1, int col) { (void)c; sink->rect(x0, y0, x1, y1, col); }
static void b_text(canvas *c, int x, int y, const char *s, int col, int tall) { (void)c; (void)tall; sink->text(x, y, s, col); }
void mx_figure(const void __far *k, long w, long h, int u, int th, const char __far *name)
{
    canvas c;
    char nm[64];
    int i = 0;
    while (*name && i < (int)sizeof nm - 1) nm[i++] = *name++;
    nm[i] = 0;
    sink = (const mod_sink __far *)k;
    memset(&c, 0, sizeof c);
    c.u = u; c.lh = th + 4 * u; c.cw = 8 * u;
    c.line = b_line; c.dline = b_dline; c.circle = b_circle; c.fill = b_fill; c.rect = b_rect; c.text = b_text;
    net_figure(&c, 0, 0, (int)w, (int)h, nm, 0);
}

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
