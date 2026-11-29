/*
 * MODLOAD.C -- loading STAR19's modules (MODAPI.H): find the directory at the
 * end of our own file, read the module's EXE image into memory DOS gives us,
 * apply its relocations as DOS's own loader would (each listed word gets the
 * load segment added), and far-call its entry with the table of services.
 *
 * Read with DOS's own calls (open, seek, read into a far buffer): they work the
 * same on an IBM PC, a PC-98 and an Olivetti.
 */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include "net.h"
#include "modapi.h"
#include "modload.h"

#define MAXMOD 8
static char self[80];
static struct { char name[9]; unsigned seg; mod_entry entry; } loaded[MAXMOD];
static int nloaded;

void mod_init(const char *argv0)
{
    static const char *const names[] = { "STAR19.EXE", "STAR93.EXE", 0 };
    int i, h;
    self[0] = 0;
    if (argv0 && argv0[0] && strlen(argv0) < sizeof self) strcpy(self, argv0);   /* (DOS 2 gives no argv[0]) */
    else for (i = 0; names[i]; i++)
        if (!_dos_open(names[i], 0, &h)) { _dos_close(h); strcpy(self, names[i]); break; }
}

/* a DOS file handle: seek (whence 0 start, 2 end), read into far memory */
static long seek(int h, long at, int whence)
{
    union REGS r;
    r.h.ah = 0x42; r.h.al = (unsigned char)whence; r.w.bx = (unsigned)h;
    r.w.cx = (unsigned)((unsigned long)at >> 16); r.w.dx = (unsigned)(at & 0xFFFF);
    intdos(&r, &r);
    return r.w.cflag ? -1L : ((long)r.w.dx << 16) | r.w.ax;
}
static int readfar(int h, unsigned seg, unsigned long len)   /* len bytes to seg:0, in pieces under 64 KB */
{
    unsigned got, piece;
    while (len) {
        piece = len > 0x8000UL ? 0x8000U : (unsigned)len;
        if (_dos_read(h, MK_FP(seg, 0), piece, &got) || got != piece) return 0;
        seg += piece >> 4;
        len -= piece;
    }
    return 1;
}

static void svc_puts(const char __far *s)
{
    char line[100];
    int k = 0;
    while (*s && k < (int)sizeof line - 1) line[k++] = *s++;
    line[k] = 0;
    fputs(line, stdout);
}
static int svc_key(void) { union REGS r; r.h.ah = 8; intdos(&r, &r); return r.h.al; }

static mod_svc svc;
static int (*run_command)(char *line);
void mod_commands(int (*run)(char *line)) { run_command = run; }
static int svc_command(const char __far *s)
{
    char line[100];
    int k = 0;
    while (*s && k < (int)sizeof line - 1) line[k++] = *s++;
    line[k] = 0;
    return run_command ? run_command(line) : 0;
}
/* MS_OPEN .. MS_CLOSE: one file being written, for a module (it has no C library) */
static FILE *of;
static int of_bad;
static int mx_out_open(const char __far *path)
{
    char p[80];
    int k = 0;
    while (*path && k < (int)sizeof p - 1) p[k++] = *path++;
    p[k] = 0;
    of_bad = 0;
    return (of = fopen(p, "wb")) != 0;
}
static void mx_out_write(const char __far *s, unsigned n)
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
static long mx_out_tell(void) { return of ? ftell(of) : -1L; }
static int mx_out_close(void)
{
    int ok = of && !of_bad && !ferror(of);
    if (of) fclose(of);
    of = 0;
    return ok;
}

/* MS_FIGURE, the bridge: the net drawn by the engine (net_figure) on a canvas that hands each mark to the module's
   sink -- so a module that writes a figure (EXPORT; a printer's, later) holds none of the drawing */
static const mod_sink __far *sink;
static void b_line(canvas *c, int x0, int y0, int x1, int y1, int col) { (void)c; sink->line(x0, y0, x1, y1, col); }
static void b_dline(canvas *c, int x0, int y0, int x1, int y1, int col, int on, int off) { (void)c; sink->dline(x0, y0, x1, y1, col, on, off); }
static void b_circle(canvas *c, int x, int y, int r, int col) { (void)c; sink->circle(x, y, r, col); }
static void b_fill(canvas *c, int x0, int y0, int x1, int y1, int col) { (void)c; sink->fill(x0, y0, x1, y1, col); }
static void b_rect(canvas *c, int x0, int y0, int x1, int y1, int col) { (void)c; sink->rect(x0, y0, x1, y1, col); }
static void b_text(canvas *c, int x, int y, const char *s, int col, int tall) { (void)c; (void)tall; sink->text(x, y, s, col); }
static void mx_figure(const void __far *k, long w, long h, int u, int th, const char __far *name)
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


/* the one way in: MODAPI.H's services, by number (one __loadds, one relocation) */
static long __far __loadds svc_call(int op, const void __far *p, const void __far *q, long a, long b, long c, long d)
{
    switch (op) {
    case MS_PUTS: svc_puts((const char __far *)p); return 0;
    case MS_KEY: return svc_key();
    case MS_COMMAND: return svc_command((const char __far *)p);
    case MS_OPEN: return mx_out_open((const char __far *)p);
    case MS_WRITE: mx_out_write((const char __far *)p, (unsigned)a); return 0;
    case MS_TELL: return mx_out_tell();
    case MS_CLOSE: return mx_out_close();
    case MS_FIGURE: mx_figure(p, a, b, (int)c, (int)d, (const char __far *)q); return 0;
    }
    return -1;
}

/* a module's memory, from the TOP of free memory. Our heap grows by enlarging the program's own block in place, which
   needs the memory just after it free -- and DOS gives first fit, which is exactly there: a module put there walls the
   heap in (the contour counts, made while a figure is written, found no room). DOS 3 could be asked for "last fit",
   DOS 2 can't; so, on any DOS: ask for the impossible to learn the largest free block, take all of it but the module's
   share as a spacer (first fit: just after us), the module then lands after the spacer, and the spacer goes back */
static unsigned top_alloc(unsigned paras, unsigned *seg)
{
    unsigned largest = 0, spacer = 0, e;
    _dos_allocmem(0xFFFF, &largest);                      /* (fails, and says how much there is) */
    if (largest > paras + 1 && _dos_allocmem(largest - paras - 1, &spacer)) spacer = 0;   /* (-1: a block costs a paragraph more, its header) */
    e = _dos_allocmem(paras, seg);
    if (spacer) _dos_freemem(spacer);
    return e;
}

static int load(const char *name)                     /* its index in loaded[], or a MOD_ error */
{
    unsigned seg, got, rel[2];
    int h;
    unsigned char foot[8], dir[16], hdr[28];
    long end, at = -1L;
    unsigned long image, total;
    int i, n, cnt;
    unsigned crlc, minalloc, cparhdr;
    if (nloaded >= MAXMOD) return MOD_NOMEM;
    if (!self[0] || _dos_open(self, 0, &h)) return MOD_NOFILE;
    if ((end = seek(h, -8L, 2)) < 0 || _dos_read(h, foot, 8, &got) || got != 8 || memcmp(foot, "S19M", 4)) { _dos_close(h); return MOD_NONE; }
    end += 8;
    cnt = foot[4] | foot[5] << 8;
    for (i = 0; i < cnt && at < 0; i++) {                 /* the directory, just before the footer: 16 bytes an entry */
        if (seek(h, end - 8 - 16L * (cnt - i), 0) < 0 || _dos_read(h, dir, 16, &got) || got != 16) break;
        for (n = 0; n < 8 && dir[n] && dir[n] == (unsigned char)(name[n] >= 'a' && name[n] <= 'z' ? name[n] - 32 : name[n]); n++) ;
        if ((n == 8 || (!dir[n] && !name[n])))
            at = end - ((long)dir[8] | (long)dir[9] << 8 | (long)dir[10] << 16 | (long)dir[11] << 24);
    }
    if (at < 0 || seek(h, at, 0) < 0 || _dos_read(h, hdr, 28, &got) || got != 28 || hdr[0] != 'M' || hdr[1] != 'Z') { _dos_close(h); return MOD_NONE; }
    total = (unsigned long)(hdr[4] | hdr[5] << 8) * 512UL - ((hdr[2] | hdr[3] << 8) ? 512UL - (hdr[2] | hdr[3] << 8) : 0UL);
    crlc = hdr[6] | hdr[7] << 8; cparhdr = hdr[8] | hdr[9] << 8; minalloc = hdr[10] | hdr[11] << 8;
    image = total - cparhdr * 16UL;
    if (top_alloc((unsigned)((image + 15) >> 4) + minalloc, &seg)) { _dos_close(h); return MOD_NOMEM; }
    if (seek(h, at + cparhdr * 16L, 0) < 0 || !readfar(h, seg, image)) { _dos_freemem(seg); _dos_close(h); return MOD_NOFILE; }
    {   unsigned __far *z = (unsigned __far *)MK_FP(seg, (unsigned)image);   /* (the uninitialised data: zeroed) */
        unsigned long k;
        for (k = image; k < image + minalloc * 16UL && k < 0xFFF0UL; k += 2) *z++ = 0;
    }
    if (seek(h, at + (long)(hdr[0x18] | hdr[0x19] << 8), 0) < 0) { _dos_freemem(seg); _dos_close(h); return MOD_NOFILE; }
    for (i = 0; i < (int)crlc; i++) {                     /* the relocations: segment words, each + the load segment */
        if (_dos_read(h, rel, 4, &got) || got != 4) { _dos_freemem(seg); _dos_close(h); return MOD_NOFILE; }
        *(unsigned __far *)MK_FP(seg + rel[1], rel[0]) += seg;
    }
    _dos_close(h);
    n = nloaded++;
    for (i = 0; i < 8 && name[i]; i++) loaded[n].name[i] = name[i];
    loaded[n].name[i] = 0;
    loaded[n].seg = seg;
    loaded[n].entry = (mod_entry)MK_FP(seg + (hdr[0x16] | hdr[0x17] << 8), hdr[0x14] | hdr[0x15] << 8);
    return n;
}

int mod_call(const char *name, int op, void __far *arg)
{
    int i;
    svc.version = MOD_VERSION;                           /* (far pointers made from the registers: MODLOAD.H) */
    svc.call = MOD_CODE(svc_call);
    svc.product = MOD_DATA("StarStereo 1.9 - Field Edition");
    for (i = 0; i < nloaded; i++) if (!strcmp(loaded[i].name, name)) break;
    if (i == nloaded && (i = load(name)) < 0) return i;
    return loaded[i].entry((const mod_svc __far *)MOD_DATA(&svc), op, arg);
}

const char *mod_why(int r)
{
    return r == MOD_NOFILE ? "can't read the program's own file (is its disk in the drive?)"
         : r == MOD_NONE ? "that part isn't in this copy of the program"
         : r == MOD_NOMEM ? "not enough memory for that part" : "";
}
