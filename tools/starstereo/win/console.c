/*
 * CONSOLE.C -- the command line, as a panel of the workspace: GCS 1, the GCU Command System -- STAR30's language
 * (COMMAND.H, CMDLINE.H -- the
 * same parser, the same verbs, the same answers), typed at a prompt in a transcript, as MATLAB 4's command window
 * had it. One edit control: what is above the prompt is the record and can't be changed (typing there goes to the
 * end of the line, Backspace stops at the prompt); Enter runs the line -- or the lines, pasted, a script at once;
 * Up and Down bring back the last ones. An account goes to its tab, as from the menus; the line says where.
 *
 * Its memory is bounded: the record is trimmed from the top past KEEP characters (Win32s's edit control holds
 * about 32 KB -- it is Windows 3.1's), the history is a ring of NHIST lines. A long session costs what a short one does.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fileio.h"
#include "app.h"
#include "resource.h"
#include "data.h"
#include "cmdline.h"
#include "command.h"
#include "report.h"
#include "result.h"
#include "ssd.h"
#include "gcs.h"

void net_look(const dvec *d);                            /* NETWIN.C: the view turned to look down d (0: north up) */

#define PROMPT "> "
#define KEEP   20000
#define NHIST  50

HWND conwin = 0;
static HWND ed;
static WNDPROC edit_proc;
static HFONT mono;
static int inpos;                          /* where the line being typed starts (after the prompt) */
static int live;                           /* a prompt is showing (not while a line runs) */
static char hist[NHIST][512];                     /* (a line as long as a pipe's: a deep folder's path and its
                                                     script's parameters -- at 128 a /RUN in OneDrive's Documents lost them) */
static int nhist = 0, hpos = -1;
static char cmsg[200];
static int depth = 0;                      /* (scripts running scripts) */
static int running = 0;                    /* (a line running: what it does isn't echoed as a menu's) */

/* positions in the control are its own (NT: UTF-16 units); the text read back is UTF-8 -- uni_offset / uni_units
   between the two (UNI.C; on 3.1 and 95 both are bytes) */
static int tlen(void) { return GetWindowTextLength(ed); }
static void sel(int a, int b) { SendMessage(ed, EM_SETSEL, (WPARAM)a, (LPARAM)b); }
static int sel_start(void) { DWORD a = 0, b = 0; SendMessage(ed, EM_GETSEL, (WPARAM)&a, (LPARAM)&b); return (int)a; }
static int sel_end(void) { DWORD a = 0, b = 0; SendMessage(ed, EM_GETSEL, (WPARAM)&a, (LPARAM)&b); return (int)b; }

/* the whole text (Windows 3.1's control: under 32 KB), malloc'd */
static char *all_text(void)
{
    int n = 3 * tlen() + 1;                              /* (a unit: at most 3 bytes of UTF-8 -- a pair of them, 4) */
    char *t = (char *)malloc((size_t)n);
    if (!t) return 0;
    GetWindowText(ed, t, n);
    return t;
}

/* the record trimmed from the top, whole lines, when it grows past KEEP */
static void trim(void)
{
    int n = tlen(), cut, b, nb;
    char *t;
    if (n <= KEEP) return;
    if (!(t = all_text())) return;
    nb = (int)strlen(t);
    b = uni_offset(t, n - KEEP * 3 / 4);
    while (b < nb && t[b] != '\n') b++;
    if (b < nb) b++;
    cut = uni_units(t, b);
    free(t);
    sel(0, cut); SendMessage(ed, EM_REPLACESEL, FALSE, (LPARAM)"");
    inpos -= cut;
}

/* s with its line ends as an edit control wants them (\r\n), and ending in one */
static char *crlf(const char *s)
{
    size_t k = strlen(s), i;
    char *o = (char *)malloc(2 * k + 3), *q = o;
    if (!o) return 0;
    for (i = 0; i < k; i++) {
        if (s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) *q++ = '\r';
        *q++ = s[i];
    }
    if (q == o || q[-1] != '\n') { *q++ = '\r'; *q++ = '\n'; }
    *q = 0;
    ui_text(o);                                          /* (a name in UTF-8: the screen's code page) */
    return o;
}

/* a line (or lines) into the record: above the prompt and what is being typed, which stay as they were */
/* ---- /PIPE: commands on stdin, replies on stdout (STAR30's protocol): what the console would show, a line that starts
   with a dot given another, then ok or error: why ---- */
static int piping = 0, script_failed = 0;
static char script_err[160];
static HANDLE pipe_out;
/* diary FILE: the record so far written there, and what follows too, as it comes -- MATLAB's diary -- until diary off.
   A line at a time, flushed: a session that ends badly is in it to the last line */
static FILE *diary_f;
static void diary_put(const char *s)
{
    size_t n;
    if (!diary_f || !*s) return;
    for (n = 0; s[n]; n++) { if (s[n] == '\r') continue; if (s[n] == '\n') fputs("\r\n", diary_f); else fputc(s[n], diary_f); }
    if (s[n - 1] != '\n') fputs("\r\n", diary_f);
    fflush(diary_f);
}
static void diary_cmd(const char *line) { char t[160]; if (diary_f) { sprintf(t, "%s%.150s", PROMPT, line); diary_put(t); } }
static void pipe_write(const char *s)
{
    int start = 1;
    DWORD w;
    diary_put(s);                                        /* (a pipe's or a live session's: kept in the diary here) */
    for (; *s; s++) {
        if (*s == '\r') continue;
        if (start && cl_pipe_dot(s)) WriteFile(pipe_out, ".", 1, &w, NULL);   /* (a line that could be taken for the end) */
        if (*s == '\n') WriteFile(pipe_out, "\r\n", 2, &w, NULL); else WriteFile(pipe_out, s, 1, &w, NULL);
        start = *s == '\n';
    }
    if (!start) WriteFile(pipe_out, "\r\n", 2, &w, NULL);
}
int con_piping(void) { return piping; }
/* a reply's last line, as it is: ok, or error: and why (its first line) */
static void pipe_status(const char *why)
{
    DWORD w;
    if (!why) { WriteFile(pipe_out, "ok\r\n", 4, &w, NULL); return; }
    WriteFile(pipe_out, "error: ", 7, &w, NULL);
    WriteFile(pipe_out, why, (DWORD)strcspn(why, "\r\n"), &w, NULL);
    WriteFile(pipe_out, "\r\n", 2, &w, NULL);
}

/* the console is made the first time it is shown (STAR93 starts sooner for it); what is said to it before then waits
   here, its record, and goes in when it is made */
static char *early;
static size_t nearly;
void con_print(const char *s)
{
    char *o, *t, *in = 0;
    int n, ps;
    if (piping) { pipe_write(s); if (piping == 1) return; }   /* (live: in the record too) */
    else diary_put(s);                                   /* (a pipe's went to the diary through pipe_write) */
    if (!ed) {
        if ((o = crlf(s)) != 0) {
            size_t k = strlen(o);
            char *e = nearly + k < 30000 ? (char *)realloc(early, nearly + k + 1) : 0;
            if (e) { early = e; memcpy(early + nearly, o, k + 1); nearly += k; }
            free(o);
        }
        return;
    }
    if (!(o = crlf(s))) return;
    n = tlen();
    if (live) {
        ps = inpos - (int)strlen(PROMPT);
        if ((t = all_text()) != 0) { const char *tail = t + uni_offset(t, inpos); in = (char *)malloc(strlen(tail) + 1); if (in) strcpy(in, tail); free(t); }
        sel(ps, n);
        {   char *r = (char *)malloc(strlen(o) + strlen(PROMPT) + (in ? strlen(in) : 0) + 1);
            if (r) {
                sprintf(r, "%s%s%s", o, PROMPT, in ? in : "");
                SendMessage(ed, EM_REPLACESEL, FALSE, (LPARAM)r);
                inpos = tlen() - (in ? uni_units(in, -1) : 0);
                free(r);
            }
        }
        free(in);
    } else { sel(n, n); SendMessage(ed, EM_REPLACESEL, FALSE, (LPARAM)o); }
    free(o);
    trim();
    if (live) { n = tlen(); sel(n, n); }
    SendMessage(ed, EM_SCROLLCARET, 0, 0);
}

static void prompt(void)
{
    int n = tlen();
    sel(n, n); SendMessage(ed, EM_REPLACESEL, FALSE, (LPARAM)PROMPT);
    inpos = tlen(); live = 1;
    SendMessage(ed, EM_SCROLLCARET, 0, 0);
}

/* ---- the host's part (COMMAND.H): an account to its tab, the program's own verbs ---- */
static int in_gcs = 0;                                   /* a GCS script running: its accounts kept, not put in the record
                                                            (what a script says is what it prints -- STAR30 the same) */
static void host_text(const char *title, const char *text)
{
    report_add(title, text);                             /* (kept: a result -- RESULT.H; its tab a double-click on its row) */
    if (!in_gcs) con_print(text);                        /* (the record has it all: diary writes the session whole) */
}
static void host_columns(void) { table_refresh(); }
static void host_replaced(void) { app_refresh(); }

static const char HELP[] =
    "open FILE   new   list   save [FILE]         the data (open: an .SSD too)\n"
    "add 045/30 120/60 l 30->090   del N          rows: planes, then lines\n"
    "net schmidt|wulff   contour kamb|1%|kalsbeek|dihedra|off\n"
    "poles|circles|stats on|off (circles: auto)   what is drawn\n"
    "of planes|lines                              which the statistics are of\n"
    "select all|none|invert|EXPR  (dip > 60)      rows\n"
    "report [save FILE]   rtf IN [OUT]   sets [auto | em N | kmeans N]   cone   kent   bingham\n"
    "compare COLUMN A B   spacing SETCOL DISTCOL LINE\n"
    "fold   weights terzaghi LINE [CAP] | COLUMN | none\n"
    "rotate axis LINE ANGLE | untilt PLANE | level LINE | north DECL\n"
    "core [top] [lines] [AZI/PLUNGE | SURVEY]     a core log made planes\n"
    "blind AZI/PLUNGE ALPHA                       a hole's blind zone\n"
    "faults   stress [N | optimise]   phases [K]   tendency [S1 S3 [PF]]\n"
    "mohr on|off   slip on|off   pt on|off\n"
    "kinematic FACE [PHI [LAT [TLAT]]] [nolimits] [planar|wedge|toppling|off]\n"
    "rose [strike|dipdir|trend] [W [OFF]] [both|one] ... | histogram [dip|plunge|rake]\n"
    "uncertainty AZ DIP [DRAWS] [clouds|all|none] | off\n"
    "results   result N show|hide|remove|notes TEXT\n"
    "angle A B   meet P Q   plane L M   truedip A B   apparent PLANE TREND\n"
    "rake PLANE RAKE   rakeof PLANE LINE   cone3 L M N   points E,N,H x3\n"
    "clear                                        the constructions off\n"
    "eps|pdf|dxf|hpgl FILE                        the picture (the net)\n"
    "png FILE [W H]                               ... as a picture (1000 x 700; FILE.bmp: a bitmap)\n"
    "figures   eps|pdf|dxf|hpgl|png FILE figure N the figures, numbered; one\n"
    "undo   redo   table   run SCRIPT [name=value]   diary FILE   cls   quit\n"
    "help [NAME | functions]   ? EXPR (a value: ? sqrt(2))\n"
    "\n"
    "STAR30's commands: any beginning of one will do (s is save, se select).\n"
    "A script whose first line is gcs 1 is GCS 1, the GCU Command System:\n"
    "these commands spelled out, and variables, if, for, functions (help\n"
    "functions). Up and Down bring back the last lines; pasted lines run in\n"
    "turn.\n"
    "# begins a remark; \"quoted names\" keep spaces and case.";

static int run_line(char *line);
static void host_init(void);
/* ---- scripts: an old command script (a command a line, each shown as if typed), or a GCS script (`gcs 1` first: GCS.H),
   run by the language -- its commands shown as typed, its braces filled in, what it prints in the record ---- */
static void gcs_print(const char *line)
{
    char *t = (char *)malloc(strlen(line) + 1);
    if (!t) return;
    strcpy(t, line);
    if (!piping) ui_text(t);                             /* (UTF-8 made the code page's: the record is an 8-bit edit control;
                                                            a pipe gets the UTF-8, as STAR30 writes it) */
    con_print(t);
    free(t);
}
static int gcs_command(char *line, char *why, int size)
{
    int r;
    if (!piping) { char e[320]; sprintf(e, "%s%.300s", PROMPT, line); gcs_print(e); }
    host_init();
    cmsg[0] = 0;
    app_sync(0);
    running = 1;
    r = cmd_run(line);
    running = 0;
    app_sync(1);
    app_refresh();
    if (cmd_failed || cl_refused) { strncpy(why, cmsg, (size_t)size - 1); why[size - 1] = 0; cmsg[0] = 0; return r < 0 ? -1 : 1; }
    if (cmsg[0]) gcs_print(cmsg);
    cmsg[0] = 0;
    return r < 0 ? -1 : 0;
}
static void gcs_changed(void) { app_refresh(); }
static int run_script(const char *path, const char *const *params, int np)
{
    FILE *f;
    char *text, *p, err[1200];
    long len;
    int r = 0, strict = cl_strict, g;
    if (depth >= 4) { cmd_no("scripts run scripts four deep at most"); return 0; }
    if (!(f = file_open(path, "rb"))) { sprintf(cmsg, "can't open %.60s", path); cmd_failed = 1; return 0; }
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    if (!(text = (char *)malloc((size_t)len + 1))) { fclose(f); cmd_no("no memory for the script"); return 0; }
    len = (long)fread(text, 1, (size_t)len, f); text[len] = 0;
    fclose(f);
    g = gcs_is_script(text, err);
    if (g < 0) { free(text); cmd_no(err); return 0; }
    if (g) {
        if (in_gcs) { free(text); cmd_no("a script is running: another is used (use \"x.gcs\" as x), not run"); return 0; }
        gcsh.command = gcs_command; gcsh.print = gcs_print; gcsh.ask = 0; gcsh.changed = gcs_changed; gcsh.replaced = host_replaced; gcsh.form = win_form;
        in_gcs = 1;
        r = gcs_run(text, path, params, np, !np && !cmdh.batch && !getenv("STAR93_NOFORM"), err, sizeof err);   /* (nothing
                                                    given: the form -- not in a pipe, which has no one to answer it
                                                    (its defaults, as /BATCH); STAR93_NOFORM for the tests) */
        in_gcs = 0;
        free(text);
        if (r == 1) {
            char *nl = strchr(err, '\n');
            gcs_print(err);
            script_failed = 1;
            sprintf(script_err, "%.*s", nl ? (int)(nl - err < 150 ? nl - err : 150) : 150, err);
        }
        if (r == 2) gcs_print("(not run)");
        host_init();
        cmsg[0] = 0;
        return r < 0 ? -1 : 0;
    }
    depth++;
    cl_strict = 0;
    for (p = text; *p; ) {
        char l[160], *e = p;
        size_t k;
        while (*e && *e != '\n' && *e != '\r') e++;
        k = (size_t)(e - p) < sizeof l - 1 ? (size_t)(e - p) : sizeof l - 1;
        memcpy(l, p, k); l[k] = 0;
        p = e; while (*p == '\r' || *p == '\n') p++;
        if (!l[0] || l[0] == ';' || l[0] == '#' || l[0] == 0x1A) continue;
        if (!piping) { char e2[170]; sprintf(e2, "%s%s", PROMPT, l); con_print(e2); }   /* (shown as if typed) */
        r = run_line(l);
        if (r < 0) break;
    }
    depth--;
    free(text);
    cl_strict = strict;
    cmsg[0] = 0;
    return r < 0 ? -1 : 0;
}

extern char msg[160];                                   /* (MAIN.C's: a message being put together) */
static int png_out(const char *f, int w, int h)         /* png's writer: FIGURE.C's, and its why (no memory for that size,
                                                           on a 4 MB Windows 3.1) said instead of "couldn't write" */
{
    int ok;
    msg[0] = 0;
    ok = picture_wh(f, w, h);
    if (!ok && msg[0]) cmd_say(msg);
    return ok;
}

static int host_verb(int stage, const char *w, char **pp)
{
    char *p = *pp, *a;
    if (stage == 0) {
        if (cl_is(w, "open")) {                          /* (the status line said, as STAR30 says it; refused if not opened) */
            if (!(a = cl_word(&p))) { cmd_say("open FILE"); return 0; }
            if (app_open(a)) cmd_say(app_status_text()); else cmd_no(app_status_text());
            return 0;
        }
        if (cl_is(w, "list")) {                          /* the table; through a pipe, the rows (as STAR30's batch runs) */
            long i;
            char t1[16], t2[16], l[120];
            if (!piping) { table_open(); return 0; }
            sprintf(l, "%.60s: %ld planes, %ld lines", cl_base(), nplanes, nlines); con_print(l);
            for (i = 0; i < nrows; i++) {
                if (!data_valid(&rows[i])) continue;
                fval(t1, rows[i].a1); fval(t2, rows[i].a2);
                sprintf(l, "%5ld  %-5s %6s/%-5s %s", i + 1, rows[i].kind ? "line" : "plane", t1, t2, rows[i].label); con_print(l);
            }
            return 0;
        }
        if (cl_is(w, "save")) {                          /* save X.SSD, or save with a document open: the document (else: the data, CMDLINE.C's) */
            const char *dot;
            a = cl_word(&p);
            dot = a ? strrchr(a, '.') : 0;
            if (a ? dot && !lstrcmpi(dot, ".ssd") : ssd_path[0] != 0) { app_save_doc(a ? a : ssd_path, cmsg); return 0; }
            return CMD_NOT;
        }
        return CMD_NOT;
    }
    if (stage == 1) {
        if (cl_is(w, "new")) { SendMessage(frame, WM_COMMAND, IDM_NEW, 0); return 0; }
        if (cl_is(w, "table")) { table_open(); return 0; }
        if (cl_is(w, "look")) {                          /* look 30->120 | look 120/40 (its pole) | look home: the view turned */
            s32 a1, a2;
            dvec d;
            char *sl;
            if (!(a = cl_word(&p))) { cmd_say("look 30->120 (down a line), look 120/40 (down a plane's pole), look home (north up)"); return 0; }
            if (lower_eq(a, "home")) { net_look(0); cmd_say("the view: north up, the centre straight down"); return 0; }
            if ((sl = strstr(a, "->")) != 0) { *sl = 0; if (!st_parse_deg(a, &a2) || !st_parse_deg(sl + 2, &a1)) { cmd_no("look PLUNGE->TREND, e.g. look 30->120"); return 0; } st_line(a1, a2, &d); }
            else if ((sl = strchr(a, '/')) != 0) { *sl = 0; if (!st_parse_deg(a, &a1) || !st_parse_deg(sl + 1, &a2)) { cmd_no("look DIPDIR/DIP, e.g. look 120/40"); return 0; } st_pole(a1, a2, &d); }
            else { cmd_no("look 30->120, look 120/40, or look home"); return 0; }
            net_look(&d);
            cmd_say(app_status_text());
            return 0;
        }
        if (cl_is(w, "png")) return cmd_png(p, png_out, 1);   /* png FILE [figure N] [W H] (FILE.bmp: a bitmap) */
        if (cl_is(w, "pcx")) { cmd_say("pcx is STAR30's: here png FILE (or eps, pdf, dxf, hpgl) -- or File > Save picture"); return 0; }
        return CMD_NOT;
    }
    if (cl_is(w, "screen")) { cmd_say("screen is STAR30's (its video modes): a window is any size"); return 0; }
    if (cl_is(w, "run")) {                               /* run SCRIPT [name=value ...] */
        const char *pv[GCS_MAXPARAM];
        char *b;
        int np = 0;
        if (!(a = cl_word(&p))) { cmd_no("run SCRIPT [name=value ...]"); return 0; }
        while ((b = cl_word(&p)) != 0) { if (!strchr(b, '=') || np == GCS_MAXPARAM) { cmd_no("run SCRIPT [name=value ...]: a script's parameters, each name=value"); return 0; } pv[np++] = b; }
        return run_script(a, pv, np);
    }
    if (cl_is(w, "cls")) { SetWindowText(ed, ""); live = 0; inpos = 0; return 0; }
    if (cl_is(w, "diary")) {                             /* the record to a file, and what follows (MATLAB's diary) */
        FILE *f;
        char *t;
        if (!(a = cl_word(&p))) { cmd_say(diary_f ? "diary FILE: the record there, and what follows (diary off: no more)" : "diary FILE: the console's record written to a file, and what follows until diary off"); return 0; }
        if (lower_eq(a, "off")) {
            if (!diary_f) { cmd_say("no diary is being kept"); return 0; }
            fclose(diary_f); diary_f = 0;
            strcpy(cmsg, "the diary closed");
            return 0;
        }
        if (diary_f) { fclose(diary_f); diary_f = 0; }   /* (another file: the one before closed) */
        if (!(f = file_open(a, "wb"))) { sprintf(cmsg, "can't write %.60s", a); cmd_failed = 1; return 0; }
        if ((t = all_text()) != 0) {                     /* (the record so far -- an empty prompt at its end left off) */
            size_t n = strlen(t), pl = strlen(PROMPT);
            if (n >= pl && !strcmp(t + n - pl, PROMPT)) n -= pl;
            fwrite(t, 1, n, f); free(t);
        }
        fflush(f);
        diary_f = f;
        sprintf(cmsg, "the record written to %.60s, and what follows (diary off: no more)", a);
        return 0;
    }
    if (cl_is(w, "help") || !strcmp(w, "?")) {           /* help: the commands; help NAME: GCS's function or keyword */
        char h[700];
        if ((a = cl_word(&p)) != 0 && lower_eq(a, "functions")) { char *t = gcs_help_text(); if (t) { gcs_print(t); free(t); } return 0; }
        if (a) { if (gcs_help(a, h, sizeof h)) gcs_print(h); else { sprintf(h, "no help for %.40s (help alone: the commands)", a); cmd_no(h); } return 0; }
        con_print(HELP); return 0;
    }
    if (cl_is(w, "quit") || cl_is(w, "exit")) { if (piping) return -1; PostMessage(frame, WM_CLOSE, 0, 0); return 0; }
    return CMD_NOT;
}

static void host_init(void)
{
    cmdh.msg = cmsg; cmdh.msgsz = sizeof cmsg;
    cmdh.text = host_text; cmdh.columns = host_columns; cmdh.replaced = host_replaced; cmdh.verb = host_verb;
    cmdh.product = "StarStereo 93"; cmdh.engine = "for Windows"; cmdh.who = "StarStereo 93 for Windows";
    cmdh.batch = 0;
}

/* one line through the language; its answer printed; -1: quit */
static int run_line(char *line)
{
    int r;
    char *q = line;
    host_init();
    cmsg[0] = 0;
    while (*q == ' ') q++;
    if (q[0] == '?' && q[1] && q[1] != '?') {             /* ? EXPR: a GCS expression's value -- the console a calculator */
        char out[600];
        gcs_query(q + 1, out, sizeof out);
        gcs_print(out);
        return 0;
    }
    app_sync(0);                                         /* (the current layer's poles, circles, contours: the language's) */
    running = 1;
    r = cmd_run(line);
    running = 0;
    app_sync(1);
    if (cmsg[0]) con_print(cmsg);
    app_refresh();
    if (ed && IsWindowVisible(conwin)) SetFocus(ed);     /* (a chart's or an account's new tab took the keyboard: back here) */
    return r;
}

/* Enter: the line (or the pasted lines) run, each kept in the history */
static void enter(void)
{
    char *t = all_text(), *in, *p, *q;
    if (!t) return;
    in = t + uni_offset(t, inpos);
    { int n = tlen(); sel(n, n); SendMessage(ed, EM_REPLACESEL, FALSE, (LPARAM)"\r\n"); }
    live = 0;
    for (p = in; *p; p = q) {
        char line[512];
        size_t k;
        for (q = p; *q && *q != '\r' && *q != '\n'; q++) ;
        k = (size_t)(q - p); if (k > sizeof line - 1) k = sizeof line - 1;
        memcpy(line, p, k); line[k] = 0;
        ui_trunc(line);                                  /* (a long line cut: never inside a character) */
        while (*q == '\r' || *q == '\n') q++;
        if (p != in) con_print(line);                    /* (a pasted line after the first: shown as it runs) */
        else diary_cmd(line);                            /* (the line typed: in the window already, in the diary now) */
        while (k && line[k - 1] == ' ') line[--k] = 0;
        if (!line[0]) continue;
        if (!nhist || strcmp(hist[(nhist - 1) % NHIST], line)) { strcpy(hist[nhist % NHIST], line); nhist++; }
        if (line[0] == ';' || line[0] == '#') continue;
        if (run_line(line) < 0) break;
        if (!ed) break;
    }
    free(t);
    hpos = -1;
    if (ed) prompt();
}

/* Up / Down: the history in place of the line being typed */
static void recall(int up)
{
    int n = nhist < NHIST ? nhist : NHIST;
    const char *s;
    if (!n) return;
    if (up) { if (hpos < n - 1) hpos++; else return; }
    else { if (hpos > 0) hpos--; else { hpos = -1; sel(inpos, tlen()); SendMessage(ed, EM_REPLACESEL, FALSE, (LPARAM)""); return; } }
    s = hist[(nhist - 1 - hpos) % NHIST];
    sel(inpos, tlen()); SendMessage(ed, EM_REPLACESEL, FALSE, (LPARAM)s);
}

/* the edit control, held to a console's rules */
static LRESULT CALLBACK ConEdit(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_KEYDOWN:
        if (wp == VK_UP || wp == VK_DOWN) { if (live) recall(wp == VK_UP); return 0; }
        if (wp == VK_HOME && GetKeyState(VK_SHIFT) >= 0 && GetKeyState(VK_CONTROL) >= 0) { sel(inpos, inpos); return 0; }
        if (wp == VK_DELETE && sel_start() < inpos) return 0;
        break;
    case WM_CHAR:
        if (!live) return 0;
        if (wp == '\r') { enter(); return 0; }
        if (wp == 3 || wp == 1) break;                   /* (Ctrl+C copies, Ctrl+A selects: anywhere) */
        if (wp == 26) return 0;                          /* (Ctrl+Z: no undo -- it could bring back the record's lines) */
        if (wp == 24) { if (sel_start() < inpos) { SendMessage(w, WM_COPY, 0, 0); return 0; } break; }   /* (Ctrl+X above the prompt: a copy) */
        if (wp == 8) { int a = sel_start(), b = sel_end(); if (a == b ? a <= inpos : a < inpos) { if (b > inpos) { sel(inpos, b); break; } return 0; } break; }
        if (sel_start() < inpos) { int n = tlen(); sel(n, n); }   /* (typing above the prompt: at the end of the line) */
        break;
    case WM_PASTE:
        if (!live) return 0;
        if (sel_start() < inpos) { int n = tlen(); sel(n, n); }
        break;
    case WM_CUT: if (sel_start() < inpos) { SendMessage(w, WM_COPY, 0, 0); return 0; } break;
    case WM_CLEAR: if (sel_start() < inpos) return 0; break;
    case WM_UNDO: case EM_UNDO: return 0;
    }
    return CallWindowProc(edit_proc, w, m, wp, lp);
}

static LRESULT CALLBACK ConsoleProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_SIZE: if (ed) MoveWindow(ed, 0, 0, LOWORD(lp), HIWORD(lp), TRUE); return 0;
    case WM_SETFOCUS: if (ed) SetFocus(ed); return 0;
    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)wp, GetSysColor(COLOR_WINDOW)); SetTextColor((HDC)wp, GetSysColor(COLOR_WINDOWTEXT));
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_DESTROY: ed = 0; conwin = 0; return 0;
    }
    return DefWindowProc(w, m, wp, lp);
}

int con_register(void)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = ConsoleProc; wc.hInstance = hinst;
    wc.hCursor = LoadCursor(NULL, IDC_IBEAM); wc.lpszClassName = "StarStereoConsole";
    return RegisterClass(&wc) != 0;
}

/* the console's panel made (not shown): kept from the start, so a layout that has it finds it */
void con_make(void)
{
    if (conwin) return;
    conwin = CreateWindow("StarStereoConsole", "Console", WS_CHILD | WS_CLIPSIBLINGS | WS_BORDER, 0, 0, 0, 0, workwin, NULL, hinst, NULL);
    if (!conwin) return;
    ed = CreateWindow("EDIT", "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_NOHIDESEL,
                      0, 0, 100, 100, conwin, (HMENU)1, hinst, NULL);
    if (!mono) mono = CreateFont(-DPX(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), FIXED_PITCH | FF_MODERN, "Courier New");
    SendMessage(ed, WM_SETFONT, (WPARAM)mono, 0);
    SendMessage(ed, EM_LIMITTEXT, (WPARAM)30000, 0);
    edit_proc = (WNDPROC)SetWindowLong(ed, GWL_WNDPROC, (LONG)ConEdit);
    SetWindowText(ed, "StarStereo 93 -- GCS 1, the GCU Command System. help lists the commands.\r\n");
    if (early) { int n = tlen(); sel(n, n); SendMessage(ed, EM_REPLACESEL, FALSE, (LPARAM)early); free(early); early = 0; nearly = 0; }
    prompt();
    work_panel(TAB_CONSOLE, conwin, "Console", 1);
}

/* STAR93 /PIPE: the window hidden, a line read from stdin at a time and run as the console runs it, its reply written
   to stdout -- what it said, then ok or error: why -- until stdin ends or a line says quit */
/* one line from another program, run as the console runs it, its reply to pipe_out: what it said, then ok or error */
static int pipe_line(char *line)
{
    int r;
    char *q = line;
    host_init();
    cmdh.batch = 1;                                      /* (nothing asked: no one to answer) */
    cmsg[0] = 0; cmd_failed = 0; cl_refused = 0; script_failed = 0;
    while (*q == ' ') q++;
    if (piping == 1) diary_cmd(q);                       /* (a /PIPE line, with its prompt; a live one's echo reaches the
                                                            diary through pipe_write) */
    if (q[0] == '?' && q[1] && q[1] != '?') {            /* ? EXPR */
        char out[600];
        if (gcs_query(q + 1, out, sizeof out)) { pipe_write(out); pipe_status(0); }
        else pipe_status(out);
        return 0;
    }
    app_sync(0);
    running = 1;
    r = cmd_run(line);
    running = 0;
    app_sync(1);
    if (script_failed) pipe_status(script_err);
    else if (cmd_failed || cl_refused) pipe_status(cmsg[0] ? cmsg : "refused");
    else { if (cmsg[0]) pipe_write(cmsg); pipe_status(0); }
    return r;
}
void con_pipe(void)
{
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    char line[512], c;
    DWORD got;
    int k = 0, r = 0, more = 1;
    pipe_out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (in == INVALID_HANDLE_VALUE || pipe_out == INVALID_HANDLE_VALUE) return;
    piping = 1;
    while (more && r >= 0) {
        more = ReadFile(in, &c, 1, &got, NULL) && got == 1;
        if (more && c != '\n') { if (c != '\r' && k < (int)sizeof line - 1) line[k++] = c; continue; }
        if (!more && !k) break;
        line[k] = 0; k = 0;
        r = pipe_line(line);
        {   MSG m; while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); } }
    }
    piping = 0;
}
/* LIVE.C's: a line from the program driving this window, answered down its pipe -- and shown in the console, the
   command and what it said, so whoever sits at the window sees what was done to it. -1: it said quit (the session
   ends; the window stays) */
int con_live(char *line, HANDLE out)
{
    int r;
    char e[600];
    sprintf(e, "%s%.500s", PROMPT, line);
    gcs_print(e);
    pipe_out = out;
    piping = 2;
    r = pipe_line(line);
    piping = 0;
    app_refresh();
    return r;
}
int con_live_running(void) { return piping == 2; }

/* STAR93 /RUN SCRIPT [name=value ...]: the script run in the console, as if typed (run "SCRIPT" name=value) -- args: the
   script's name, quoted, and its parameters */
void con_run(const char *args)
{
    char line[600];
    con_open();
    if (!ed) return;
    sprintf(line, "run %.580s", args);
    sel(inpos, tlen()); SendMessage(ed, EM_REPLACESEL, FALSE, (LPARAM)line);
    enter();
}

/* Window > Console, or ':' on the net: shown, the typing there */
void con_open(void)
{
    con_make();
    if (!conwin) return;
    work_show(TAB_CONSOLE);
    SetFocus(ed);
}

/* a menu's action said as the command that does the same (so the language is learnt by using the menus); only when
   the console is there -- a line in the record, the prompt and any typing kept below it */
void con_echo(const char *cmd)
{
    char t[160];
    if (!ed || running || !IsWindowVisible(conwin)) return;
    sprintf(t, "%s%.150s", PROMPT, cmd);
    con_print(t);
}

/* the window on a monitor of another scale (WM_DPICHANGED, MAIN.C): the console's font again, at it */
void con_rescale(void)
{
    HFONT n;
    if (!mono || !ed) return;
    n = CreateFont(-DPX(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, app_quality(), FIXED_PITCH | FF_MODERN, "Courier New");
    SendMessage(ed, WM_SETFONT, (WPARAM)n, TRUE);
    DeleteObject(mono); mono = n;
}
