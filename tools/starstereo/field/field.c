/*
 * FIELD.C -- StarStereo 1.9, the Field Edition (1991): the last of the 1.x
 * line, small enough for any PC that goes into the field -- an 8086 with CGA,
 * a Hercules portable, DOS 2 -- and kept alive by the developers inside
 * StarStereo 93 for Windows as its DOS part: run STAR93.EXE on a PC without
 * Windows and this is what answers.
 *
 * The net is always on the screen; you talk to it on the command line at the
 * bottom (as on AutoCAD's), any unambiguous beginning of a command will do:
 *
 *   open FILE   add 045/30 120/60 l 200/40   list   del N   save FILE
 *   net schmidt|wulff   poles on|off   circles on|off|auto   contour kamb|1%|off
 *   stats on|off   screen cga|herc|ega|mcga|vga|text   eps|pdf|dxf|hpgl FILE   print
 *   run SCRIPT   dir   help   quit
 *
 * The same engine as STARSTER.EXE and STAR93.EXE, compiled for 16-bit real
 * mode: the same numbers to the last bit (test/engine16.mjs).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <conio.h>
#include <dos.h>
#include "video.h"
#include "export.h"

#define PRODUCT "StarStereo 1.9 - Field Edition"
static char msg[120], last[80];
static int screen_on = 0, want_mode = -1, as_stub = 0, timing = 0;
/* the clock in 18.2ths of a second: the IBM BIOS's own count, or (another machine) DOS's time of day, so converted */
static long ticks(void)
{
    union REGS r;
    if (video_machine() == M_IBM) return *(volatile long __far *)MK_FP(0x40, 0x6C);
    r.h.ah = 0x2C; intdos(&r, &r);
    return (((r.h.ch * 60L + r.h.cl) * 60 + r.h.dh) * 100 + r.h.dl) * 182 / 1000;
}
/* the keyboard through DOS, on every machine (the C library's getch may ask the IBM BIOS): a key, or 0 and a scan
   code for an IBM PC's extended keys; is one waiting */
static int key(void) { union REGS r; r.h.ah = 8; intdos(&r, &r); return r.h.al; }
static int key_ready(void) { union REGS r; r.h.ah = 0x0B; intdos(&r, &r); return r.h.al != 0; }

/* ---------------------------------------------------------------- the picture */
static const char *base(void)
{
    const char *b = strrchr(fname, '\\');
    if (!b) b = strrchr(fname, ':');
    return fname[0] ? (b ? b + 1 : fname) : nplanes + nlines ? "(untitled)" : "(no data)";
}
static void auto_circles(void) { if (show_gc < 0 || show_gc == 2) show_gc = nplanes && nplanes <= 60 ? 2 : -1; }

static const char *HINT = "open add list del save net poles circles contour screen eps print help (all)";

static void bottom(const char *cmd)
{
    char t[90];
    video_fill(0, scr.h - 19, scr.w - 1, scr.h - 1, C_BG);
    if (scr.mode != V_TEXT && scr.mode != V_TTY) video_fill(0, scr.h - 20, scr.w - 1, scr.h - 20, C_INK);
    video_text(4, scr.h - 18, msg[0] ? msg : HINT, msg[0] ? C_POLE : C_DIM);
    sprintf(t, "Command: %s_", cmd);
    video_text(4, scr.h - 9, t, C_INK);
    video_flush();
}
static void draw(const char *cmd)
{
    canvas c;
    int avail = scr.h - 20 - 16, ry, rx, lim = (scr.w - 260) / 2;
    video_clear();
    ry = avail / 2 - 2;
    rx = (int)((long)ry * scr.asp_num / scr.asp_den);
    if (rx > lim) { rx = lim; ry = (int)((long)rx * scr.asp_den / scr.asp_num); }
    video_canvas(&c);
    c.cx = rx + 16; c.cy = 14 + ry; c.r = rx; c.ry = ry;
    if (n && contour && cdirty) { strcpy(msg, "counting..."); bottom(cmd); }
    net_draw(&c);
    if ((scr.mode == V_TEXT || scr.mode == V_TTY) && n && contour) {             /* text mode: the density as shades, cell by cell (the nearest node) */
        int r, col, i, j, lv;
        long dx, dy, cnt;
        s32 thr[4];
        for (lv = 0; lv < 4; lv++) thr[lv] = net_threshold(contour, lv);
        for (r = 0; r < 25; r++) for (col = 0; col < 80; col++) {
            dx = (long)(col * 8 + 4) - c.cx; dy = (long)(r * 16 + 8) - c.cy;
            if (dx * dx * ry * ry + dy * dy * rx * rx > (long)rx * rx * ry * ry) continue;
            i = (int)(((dx + rx) * (G - 1) + rx) / (2L * rx));
            j = (int)(((dy + ry) * (G - 1) + ry) / (2L * ry));
            if (i < 0 || j < 0 || i >= G || j >= G || (cnt = counts[j * G + i]) < 0) continue;
            for (lv = 0; lv < 4 && (s32)(cnt << 16) >= thr[lv]; lv++) ;
            video_shade(r, col, lv);
        }
    }
    net_panel(&c, 2 * rx + 40, scr.mode == V_TEXT || scr.mode == V_TTY ? 0 : 10, base(), "type: open FILE");   /* (text: on the character rows) */
    {   char t[60]; sprintf(t, "%s  %s", PRODUCT, scr.name); video_text(scr.w - 8 * (int)strlen(t) - 4, scr.h - 21 - c.lh, t, C_DIM); }
    if (!strcmp(msg, "counting...")) msg[0] = 0;
    bottom(cmd);
}

/* ---------------------------------------------------------------- the printer (an Epson 9-pin, or any that speaks ESC/P)
   120 dots an inch across (ESC L), 72 down: dots 5/3 as tall as wide, so the net is drawn 5/3 as wide in dots
   to come out round. No page in memory: the picture is drawn again for each band of 8 rows, into 960 bytes */
static unsigned char band[960];
static int printer_ready(void)                    /* LPT1, by the BIOS: selected, and no error, no paper-out, no time-out */
{
    union REGS r;
    r.h.ah = 2; r.w.dx = 0; int86(0x17, &r, &r);
    return (r.h.ah & 0x10) && !(r.h.ah & 0x29);
}
static int print_net(const char *dest)
{
    screen keep = scr;
    canvas c;
    FILE *f;
    int y, k, last, rx = 330, ry = 198, h;
    if (!dest && video_machine() != M_IBM) { strcpy(msg, "here: print FILE (Epson codes), then COPY /B it to the printer"); return 0; }
    if (!dest && !printer_ready()) { strcpy(msg, "the printer isn't ready (LPT1) -- or: print FILE"); return 0; }
    if (!(f = fopen(dest ? dest : "PRN", "wb"))) { sprintf(msg, "can't write %s", dest ? dest : "PRN"); return 0; }
    if (n && contour && cdirty) data_count(contour, proj, 0, 0);          /* (once, not once a band) */
    scr.mode = V_PRN; scr.w = 960; scr.h = h = 2 * ry + 40; scr.asp_num = 5; scr.asp_den = 3; scr.colour = 2; scr.name = "Epson";
    fputs("\x1B@\x1B" "3\x18", f);                                     /* reset; lines 24/216 inch apart = 8 dots */
    for (y = 0; y < h; y += 8) {
        memset(band, 0, sizeof band);
        video_band(y, band);
        video_canvas(&c);
        c.cx = rx + 20; c.cy = 16 + ry; c.r = rx; c.ry = ry;
        net_draw(&c);
        net_panel(&c, 2 * rx + 60, 12, base(), "");
        for (last = 960; last > 0 && !band[last - 1]; last--) ;
        if (last) { fputs("\x1BL", f); fputc(last & 255, f); fputc(last >> 8, f); for (k = 0; k < last; k++) fputc(band[k], f); }
        fputs("\r\n", f);
    }
    fprintf(f, "\x1B" "2\r\n%s -- %s\r\n\r\n", PRODUCT, base());
    k = ferror(f);
    fclose(f);
    scr = keep;
    if (k) { strcpy(msg, "the printer stopped"); return 0; }
    sprintf(msg, "printed%s%s", dest ? " to " : "", dest ? dest : "");
    return 1;
}

/* ---------------------------------------------------------------- text screens (list, help, dir) */
static void text_screen(void) { if (screen_on) video_close(); screen_on = 0; }
static void wait_key(void) { printf("\n  -- press a key --"); if (key() == 0) key(); }
static void back(void) { if (!video_open(want_mode)) { want_mode = video_detect(); video_open(want_mode); } screen_on = 1; }

static void list(void)
{
    long i;
    char t1[16], t2[16];
    text_screen();
    printf("\n  %s -- %s: %ld planes, %ld lines\n\n", PRODUCT, base(), nplanes, nlines);
    for (i = 0; i < nrows; i++) {
        if (!data_valid(&rows[i])) continue;
        fval(t1, rows[i].a1); fval(t2, rows[i].a2);
        printf("  %4ld  %-5s %6s/%-5s %s\n", i + 1, rows[i].kind ? "line" : "plane", t1, t2, rows[i].label);
        if ((i + 1) % 20 == 0 && i + 1 < nrows) { printf("  -- more: a key --"); if (key() == 0) key(); printf("\r                  \r"); }
    }
    wait_key();
}
static void help(void)
{
    text_screen();
    printf("\n  %s\n  (c) 1989-1991 Geoscientific Chaos Union.\n\n", PRODUCT);
    printf("  open FILE                  read measurements (DAT, CSV, TXT: dip direction/dip, trend/plunge)\n");
    printf("  add 045/30 120/60 l 200/40 type them in: planes; after 'l', lines; 'p' back to planes\n");
    printf("  list   del N   save FILE   the data: list it, delete row N, save it (wuffle's field-log columns)\n");
    printf("  net schmidt|wulff          equal-area or equal-angle\n");
    printf("  poles on|off  circles on|off|auto  stats on|off   what is drawn\n");
    printf("  contour kamb|1%%|off        contours (counting takes a while on an 8086)\n");
    printf("  screen cga|herc|ega|mcga|vga|text   another mode (text: any PC at all)\n");
    printf("  eps|pdf|dxf|hpgl FILE      the figure for a journal, a CAD drawing, a plotter\n");
    printf("  print [FILE]               on the dot-matrix printer (LPT1, Epson codes), or into FILE\n");
    printf("  com [1|2]                  measurements down a cable (9600 8N1), a line each; Ctrl+Z or Esc ends\n");
    printf("  run SCRIPT                 these commands from a file, one a line\n");
    printf("  dir   help   quit          any beginning of a command will do; up-arrow repeats\n\n");
    printf("  On a 386, STARSTER.EXE is the full DOS program; under Windows, STAR93.EXE.\n");
    wait_key();
}
static void dir(void)
{
    struct find_t f;
    int k = 0;
    text_screen();
    printf("\n");
    if (!_dos_findfirst("*.*", _A_NORMAL, &f)) do { printf("  %-13s%8ld%s", f.name, f.size, ++k % 3 ? "" : "\n"); } while (!_dos_findnext(&f));
    printf("\n");
    wait_key();
}

/* ---------------------------------------------------------------- the commands */
static int is(const char *w, const char *name) { size_t k = strlen(w); return k && k <= strlen(name) && !strncmp(w, name, k); }
static char *word(char **p)
{
    char *s = *p, *w;
    while (*s == ' ') s++;
    if (!*s) { *p = s; return 0; }
    w = s;
    while (*s && *s != ' ') { if (*s >= 'A' && *s <= 'Z' && w[0] != '"') *s = (char)(*s + 32); s++; }
    if (*s) *s++ = 0;
    *p = s;
    return w;
}
/* "045/30" (or 45,30) into a row */
static int add_one(const char *t, int kind)
{
    char a[16], *sl;
    s32 a1, a2;
    long r;
    strncpy(a, t, sizeof a - 1); a[sizeof a - 1] = 0;
    sl = strchr(a, '/'); if (!sl) sl = strchr(a, ',');
    if (!sl) return 0;
    *sl = 0;
    if (!st_parse_deg(a, &a1) || !st_parse_deg(sl + 1, &a2)) return 0;
    r = data_insert(nrows - 1, kind);
    if (r < 0) return 0;
    data_set(r, a1, a2);
    return 1;
}
static int onoff(const char *w, int *v, int autov)
{
    if (!w) return 0;
    if (is(w, "on")) *v = 1; else if (is(w, "off")) *v = 0; else if (autov && is(w, "auto")) { *v = -1; auto_circles(); } else return 0;
    return 1;
}
static int run_file(const char *path);
static int command(char *line);

/* ---- measurements down a cable from a field computer (an HP-48, a Psion, a laptop): COM1 or COM2 at 9600 8N1,
   one measurement a line as `add` takes them. An 8250 keeps one character, so nothing slow may happen while they
   arrive: the lines are kept as they come, and only read when the sender is done (Ctrl+Z) or you are (Esc) */
static char rx[6000];
static void com_receive(int port)
{
    union REGS r;
    unsigned len = 0, i, from;
    int k = 0, lines = 0;
    char cmd[90];
    if (video_machine() != M_IBM) { strcpy(msg, "com: an IBM PC's serial ports only"); return; }
    r.h.ah = 0; r.h.al = 0xE3; r.w.dx = (unsigned)(port - 1); int86(0x14, &r, &r);   /* 9600, no parity, 1 stop, 8 bits */
    sprintf(msg, "receiving on COM%d, 9600 8N1 -- Esc or Ctrl+Z ends", port);
    bottom("");
    for (;;) {
        if (key_ready()) { int c = key(); if (c == 0) key(); else if (c == 27) break; }
        r.h.ah = 3; r.w.dx = (unsigned)(port - 1); int86(0x14, &r, &r);
        if (!(r.h.ah & 1)) continue;                       /* no character waiting */
        r.h.ah = 2; r.w.dx = (unsigned)(port - 1); int86(0x14, &r, &r);
        if (r.h.ah & 0x80) continue;                       /* (a time-out, or a line error) */
        if (r.h.al == 26) break;
        if (len < sizeof rx - 1) rx[len++] = (char)r.h.al;
        else break;
    }
    rx[len] = 0;
    for (i = from = 0; i <= len; i++) {                    /* now the lines, at leisure */
        if (i < len && rx[i] != '\r' && rx[i] != '\n') continue;
        rx[i] = 0;
        if (i > from && rx[from] != ';' && rx[from] != '#') {
            sprintf(cmd, "add %.80s", rx + from);
            if (command(cmd) > 0) lines++;
        }
        from = i + 1;
    }
    k = (int)(nplanes + nlines);
    sprintf(msg, "%d lines received%s: %d measurements now", lines, len >= sizeof rx - 1 ? " (the buffer filled)" : "", k);
}

/* one command; 1: the picture changed */
static int command(char *line)
{
    char *p = line, *w = word(&p), *a;
    msg[0] = 0;
    if (!w) return 0;
    a = word(&p);
    if (is(w, "open")) {
        if (!a) { strcpy(msg, "open what? (dir lists the files)"); return 0; }
        if (data_load(a, -1, msg)) { auto_circles(); sprintf(msg, "%s: %ld planes, %ld lines", base(), nplanes, nlines); }
        return 1;
    }
    if (is(w, "add")) {
        int kind = 0, k = 0;
        while (a) { if (is(a, "l")) kind = 1; else if (is(a, "p")) kind = 0; else k += add_one(a, kind); a = word(&p); }
        data_refresh(); changed = 1; auto_circles();
        sprintf(msg, "%d added: %ld planes, %ld lines", k, nplanes, nlines);
        return 1;
    }
    if (is(w, "list")) { list(); back(); return 1; }
    if (is(w, "del")) {
        long r = a ? atol(a) : 0;
        if (r < 1 || r > nrows) { strcpy(msg, "del N: a row of the list"); return 0; }
        data_delete(r - 1); data_refresh(); changed = 1;
        sprintf(msg, "row %ld deleted", r);
        return 1;
    }
    if (is(w, "save")) { if (!a) a = fname; if (!*a) { strcpy(msg, "save FILE"); return 0; } data_save(a, msg); return 1; }
    if (is(w, "net")) {
        if (a && is(a, "wulff")) proj = ST_EQUAL_ANGLE; else if (a && is(a, "schmidt")) proj = ST_EQUAL_AREA;
        else { strcpy(msg, "net schmidt | net wulff"); return 0; }
        cdirty = 1; return 1;
    }
    if (is(w, "poles")) { if (!onoff(a, &show_data, 0)) strcpy(msg, "poles on|off"); return 1; }
    if (is(w, "circles")) { if (!onoff(a, &show_gc, 1)) strcpy(msg, "circles on|off|auto"); return 1; }
    if (is(w, "stats")) { if (!onoff(a, &show_stats, 0)) strcpy(msg, "stats on|off"); return 1; }
    if (is(w, "contour")) {
        if (a && is(a, "kamb")) contour = 1; else if (a && (is(a, "1%") || is(a, "1"))) contour = 2;
        else if (a && is(a, "off")) contour = 0; else { strcpy(msg, "contour kamb | 1% | off"); return 0; }
        cdirty = 1; return 1;
    }
    if (is(w, "screen")) {
        int m = !a ? -1 : is(a, "cga") ? V_CGA : is(a, "herc") ? V_HERC : is(a, "ega") ? V_EGA : is(a, "mcga") ? V_MCGA : is(a, "vga") ? V_VGA : is(a, "text") ? V_TEXT : is(a, "pc98") ? V_PC98 : is(a, "tty") ? V_TTY : is(a, "oli") ? V_OLI : is(a, "ams") ? V_AMS : is(a, "jr") ? V_JR : -1;
        if (m < 0) { strcpy(msg, "screen cga|herc|ega|mcga|vga|text|pc98|tty|oli|ams|jr"); return 0; }
        if (screen_on) video_close();
        if (!video_open(m)) { video_open(want_mode); strcpy(msg, "this card can't"); return 1; }
        want_mode = m; return 1;
    }
    if (is(w, "eps") || is(w, "pdf") || is(w, "dxf") || is(w, "hpgl")) {
        int f = is(w, "eps") ? EXP_EPS : is(w, "pdf") ? EXP_PDF : is(w, "dxf") ? EXP_DXF : EXP_HPGL;
        if (!a) { sprintf(msg, "%s FILE", w); return 0; }
        net_export(a, f, base(), msg);
        return 0;
    }
    if (is(w, "com")) { com_receive(a && a[0] == '2' ? 2 : 1); return 1; }
    if (is(w, "print")) { print_net(a); return 0; }
    if (is(w, "run")) { if (!a) strcpy(msg, "run SCRIPT"); else if (run_file(a) < 0) return -1; return 1; }   /* (a script may end with quit) */
    if (is(w, "dir")) { dir(); back(); return 1; }
    if (is(w, "help") || !strcmp(w, "?")) { help(); back(); return 1; }
    if (is(w, "quit") || is(w, "exit")) return -1;
    sprintf(msg, "%s? -- help lists the commands", w);
    return 0;
}
static int run_file(const char *path)                    /* -1: the script said quit */
{
    FILE *f = fopen(path, "r");
    char line[128];
    int r = 0;
    if (!f) { sprintf(msg, "can't open %s", path); return 0; }
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == ';' || line[0] == '#') continue;
        if ((r = command(line)) < 0) break;
    }
    fclose(f);
    return r < 0 ? -1 : 0;
}

/* ---------------------------------------------------------------- the report (batch) */
static void report(void)
{
    char s[24], t[16];
    int k;
    printf("%s\n%s: %ld planes, %ld lines\n", PRODUCT, base(), nplanes, nlines);
    if (n < 2) return;
    analyse();
    for (k = 0; k < 3; k++) { fdec(t, E.val[k], 30, 4); fatt(s, &E.vec[k], 0); printf(" S%d %s  axis %s\n", k + 1, t, s); }
    if (Kinf) strcpy(t, "inf"); else fdec(t, K, 16, 3);
    printf(" K  %s  %s\n", t, E.shape == ST_GIRDLE ? "girdle" : E.shape == ST_CLUSTER ? "cluster" : "no preferred orientation");
    fatt(s, &mean, akind == 0); fdec(t, rbar, 30, 4);
    printf(" mean %s  R %s\n", s, t);
}

/* is Windows running under us (a DOS prompt in Windows 3.x enhanced mode, or 9x)? The multiplex interrupt says:
   AL 0 or 80h -- no; 1 or FFh -- Windows/386 2.x; anything else, its major version */
static int windows_running(void)
{
    union REGS r;
    r.w.ax = 0x1600; int86(0x2F, &r, &r);
    return r.h.al != 0 && r.h.al != 0x80;
}

/* are we STAR93.EXE's DOS part? Then our own file has a Windows program in it: its header points at "PE" */
static int inside_star93(const char *self)
{
    FILE *f;
    unsigned char h[64], sig[4];
    long at;
    int pe = 0;
    if (!self || !*self || !(f = fopen(self, "rb"))) return 0;
    if (fread(h, 1, 64, f) == 64 && h[0] == 'M' && h[1] == 'Z') {
        at = h[0x3C] | (long)h[0x3D] << 8 | (long)h[0x3E] << 16 | (long)h[0x3F] << 24;
        if (at > 0 && !fseek(f, at, SEEK_SET) && fread(sig, 1, 4, f) == 4) pe = sig[0] == 'P' && sig[1] == 'E' && !sig[2] && !sig[3];
    }
    fclose(f);
    return pe;
}

int main(int argc, char **argv)
{
    char line[80];
    int i, k, batch = 0, c;
    as_stub = inside_star93(argv[0]);
    data_new();
    for (i = 1; i < argc; i++) {
        char *a = argv[i];
        if (a[0] == '/') {
            a++;
            for (k = 0; a[k]; k++) if (a[k] >= 'A' && a[k] <= 'Z') a[k] = (char)(a[k] + 32);
            if (!strcmp(a, "batch")) batch = 1;
            else if (!strcmp(a, "time")) { timing = 1; batch = 1; }
            else if (!strcmp(a, "wulff")) proj = ST_EQUAL_ANGLE;
            else if (!strcmp(a, "kamb")) contour = 1;
            else if (!strcmp(a, "pct")) contour = 2;
            else if (!strcmp(a, "cga")) want_mode = V_CGA; else if (!strcmp(a, "herc")) want_mode = V_HERC;
            else if (!strcmp(a, "ega")) want_mode = V_EGA; else if (!strcmp(a, "mcga")) want_mode = V_MCGA; else if (!strcmp(a, "vga")) want_mode = V_VGA; else if (!strcmp(a, "text")) want_mode = V_TEXT; else if (!strcmp(a, "pc98")) want_mode = V_PC98; else if (!strcmp(a, "tty")) want_mode = V_TTY; else if (!strcmp(a, "oli")) want_mode = V_OLI; else if (!strcmp(a, "ams")) want_mode = V_AMS; else if (!strcmp(a, "jr")) want_mode = V_JR;
            else if ((!strcmp(a, "eps") || !strcmp(a, "pdf") || !strcmp(a, "dxf") || !strcmp(a, "hpgl") || !strcmp(a, "print") || !strcmp(a, "run")) && i + 1 < argc) {
                batch = batch || strcmp(a, "run");
                sprintf(line, "%s %s", a, argv[++i]);
                if (batch) { command(line); if (msg[0]) printf("%s\n", msg); }
                else strcpy(last, line);
            }
            else if (!strcmp(a, "?")) { printf("%s\nSTAR19 [file] [/CGA|/HERC|/EGA|/MCGA|/VGA|/TEXT] [/WULFF] [/KAMB|/PCT] [/RUN script] [/EPS|/PDF|/DXF|/HPGL|/PRINT out /BATCH]\n", PRODUCT); return 0; }
        } else {
            if (!data_load(argv[i], -1, msg)) { printf("%s\n", msg); return 1; }
            auto_circles();
            sprintf(msg, "%s: %ld planes, %ld lines", base(), nplanes, nlines);
        }
    }
    if (batch) {
        if (timing && contour) { long t0 = ticks(); data_count(contour, proj, 0, 0); printf("counting: %ld ticks (%d x %d nodes, %ld points)\n", ticks() - t0, G, G, n); }
        report();
        return 0;
    }
    if (want_mode < 0) want_mode = video_detect();
    if (!video_open(want_mode)) { printf("no graphics\n"); return 1; }
    screen_on = 1;
    if (last[0]) {                                        /* /RUN: the script first -- one that quits leaves its picture and goes */
        strcpy(line, last);
        if (command(line) < 0) { draw(""); if (scr.mode == V_TTY) video_tty_show(scr.h / 16 - 2); video_close(); return 0; }
    }
    if (as_stub) strcpy(msg, windows_running() ? "StarStereo 93: start it from Windows (3.1x: with Win32s) -- this is 1.9"
                                               : "StarStereo 93 needs Windows -- on this PC, 1.9, the field edition (help)");
    else if (!msg[0]) strcpy(msg, "help lists the commands");
    line[0] = 0; k = 0;
    if (scr.mode == V_TTY) {                              /* plain DOS: the picture printed, a command a line, like a teletype */
        for (;;) {
            draw("");
            video_tty_show(scr.h / 16 - 2);
            printf("%s\nCommand: ", msg[0] ? msg : HINT);
            if (!fgets(line, sizeof line, stdin)) break;
            line[strcspn(line, "\r\n")] = 0;
            msg[0] = 0;
            if (!line[0]) continue;
            strcpy(last, line);
            if (command(line) < 0) break;
        }
        printf("%s\n", PRODUCT);
        return 0;
    }
    draw(line);
    for (;;) {
        c = key();
        if (c == 0 || c == 0x0B) {                       /* up: the last command (IBM: 0 then 72; PC-98: 0Bh) */
            if (c == 0x0B || key() == 72) { strcpy(line, last); k = (int)strlen(line); bottom(line); }
            continue;
        }
        if (c == 27) { line[0] = 0; k = 0; msg[0] = 0; bottom(line); continue; }
        if (c == 8) { if (k) line[--k] = 0; bottom(line); continue; }
        if (c == 13) {
            int r;
            char run[80];
            if (!k) continue;
            strcpy(last, line); strcpy(run, line);
            r = command(run);
            line[0] = 0; k = 0;
            if (r < 0) break;
            if (r > 0) draw(line); else bottom(line);
            continue;
        }
        if (c >= 32 && c < 127 && k < 60) {
            if (!k) msg[0] = 0;                           /* typing a command: the line above goes back to the hints */
            line[k++] = (char)c; line[k] = 0; bottom(line);
        }
    }
    video_close();
    printf("%s\n", PRODUCT);
    return 0;
}
