/*
 * CONSOLE.C -- the command line, as a panel of the workspace: GCS 1, the GCU Command System -- STARSTER's language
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
#include "app.h"
#include "resource.h"
#include "data.h"
#include "cmdline.h"
#include "command.h"
#include "report.h"
#include "result.h"
#include "ssd.h"

#define PROMPT "> "
#define KEEP   20000
#define NHIST  50

HWND conwin = 0;
static HWND ed;
static WNDPROC edit_proc;
static HFONT mono;
static int inpos;                          /* where the line being typed starts (after the prompt) */
static int live;                           /* a prompt is showing (not while a line runs) */
static char hist[NHIST][128];
static int nhist = 0, hpos = -1;
static char cmsg[200];
static int depth = 0;                      /* (scripts running scripts) */
static int running = 0;                    /* (a line running: what it does isn't echoed as a menu's) */

static int tlen(void) { return GetWindowTextLength(ed); }
static void sel(int a, int b) { SendMessage(ed, EM_SETSEL, (WPARAM)a, (LPARAM)b); }
static int sel_start(void) { DWORD a = 0, b = 0; SendMessage(ed, EM_GETSEL, (WPARAM)&a, (LPARAM)&b); return (int)a; }
static int sel_end(void) { DWORD a = 0, b = 0; SendMessage(ed, EM_GETSEL, (WPARAM)&a, (LPARAM)&b); return (int)b; }

/* the whole text (Windows 3.1's control: under 32 KB), malloc'd */
static char *all_text(void)
{
    int n = tlen();
    char *t = (char *)malloc((size_t)n + 1);
    if (!t) return 0;
    GetWindowText(ed, t, n + 1);
    return t;
}

/* the record trimmed from the top, whole lines, when it grows past KEEP */
static void trim(void)
{
    int n = tlen(), cut;
    char *t;
    if (n <= KEEP) return;
    if (!(t = all_text())) return;
    cut = n - KEEP * 3 / 4;
    while (cut < n && t[cut] != '\n') cut++;
    if (cut < n) cut++;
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
    return o;
}

/* a line (or lines) into the record: above the prompt and what is being typed, which stay as they were */
void con_print(const char *s)
{
    char *o, *t, *in = 0;
    int n, ps;
    if (!ed || !(o = crlf(s))) return;
    n = tlen();
    if (live) {
        ps = inpos - (int)strlen(PROMPT);
        if ((t = all_text()) != 0) { in = (char *)malloc((size_t)(n - inpos) + 1); if (in) strcpy(in, t + inpos); free(t); }
        sel(ps, n);
        {   char *r = (char *)malloc(strlen(o) + strlen(PROMPT) + (in ? strlen(in) : 0) + 1);
            if (r) {
                sprintf(r, "%s%s%s", o, PROMPT, in ? in : "");
                SendMessage(ed, EM_REPLACESEL, FALSE, (LPARAM)r);
                inpos = tlen() - (in ? (int)strlen(in) : 0);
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
static void host_text(const char *title, const char *text)
{
    int i;
    char t[120];
    report_add(title, text);                             /* (kept: a result -- RESULT.H) */
    for (i = nres - 1; i >= 0; i--) if (results[i].text && !strcmp(results[i].text, text)) {
        app_refresh(); text_open(i);
        sprintf(t, "%.60s: in its tab", results[i].name);
        con_print(t);
        if (conwin) SetFocus(ed);                        /* (the typing stays here) */
        return;
    }
    con_print(text);                                     /* (not a result: here) */
}
static void host_columns(void) { table_refresh(); }
static void host_replaced(void) { app_refresh(); }

static const char HELP[] =
    "open FILE   new   list   save [FILE]         the data (open: an .SSD too)\n"
    "add 045/30 120/60 l 30->090   del N          rows: planes, then lines\n"
    "net schmidt|wulff   contour kamb|1%|dihedra|off\n"
    "poles|circles|stats on|off (circles: auto)   what is drawn\n"
    "of planes|lines                              which the statistics are of\n"
    "select all|none|invert|EXPR  (dip > 60)      rows\n"
    "report [save FILE]   sets [auto | em N | kmeans N]   cone   kent   bingham\n"
    "compare COLUMN A B   spacing SETCOL DISTCOL LINE\n"
    "fold   weights terzaghi LINE [CAP] | COLUMN | none\n"
    "rotate axis LINE ANGLE | untilt PLANE | level LINE | north DECL\n"
    "core [top] [lines] [AZI/PLUNGE | SURVEY]     a core log made planes\n"
    "blind AZI/PLUNGE ALPHA                       a hole's blind zone\n"
    "faults   stress [N | optimise]   phases [K]   tendency [S1 S3 [PF]]\n"
    "mohr on|off   slip on|off   pt on|off\n"
    "kinematic FACE [PHI [LAT]] [nolimits] [planar|wedge|toppling|off]\n"
    "rose [strike|dipdir|trend] [W [OFF]] [both|one] ... | histogram [dip|plunge|rake]\n"
    "uncertainty AZ DIP [DRAWS] [clouds|all|none] | off\n"
    "results   result N show|hide|remove|notes TEXT\n"
    "angle A B   meet P Q   plane L M   truedip A B   apparent PLANE TREND\n"
    "rake PLANE RAKE   rakeof PLANE LINE   cone3 L M N   points E,N,H x3\n"
    "clear                                        the constructions off\n"
    "eps|pdf|dxf|hpgl FILE                        the picture\n"
    "undo   redo   table   run SCRIPT   diary FILE   cls   help   quit\n"
    "\n"
    "GCS 1, the GCU Command System -- STARSTER's language: any beginning of\n"
    "a command will do (s is save, se select); a script whose first line is\n"
    "gcs 1 spells them out. Up and Down bring back the last lines; pasted\n"
    "lines run in turn.\n"
    "# begins a remark; \"quoted names\" keep spaces and case.";

static int run_line(char *line);
static int run_script(const char *path)
{
    FILE *f;
    char l[160];
    int r = 0, strict = cl_strict;
    if (depth >= 4) { cmd_say("scripts run scripts four deep at most"); return 0; }
    if (!(f = fopen(path, "r"))) { sprintf(cmsg, "can't open %.60s", path); return 0; }
    depth++;
    cl_strict = 0;
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (!l[0] || l[0] == ';' || l[0] == '#') continue;
        { char e[170]; sprintf(e, "%s%s", PROMPT, l); con_print(e); }   /* (shown as if typed) */
        r = run_line(l);
        if (r < 0) break;
    }
    depth--;
    fclose(f);
    cl_strict = strict;
    cmsg[0] = 0;
    return r < 0 ? -1 : 0;
}

static int host_verb(int stage, const char *w, char **pp)
{
    char *p = *pp, *a;
    if (stage == 0) {
        if (cl_is(w, "open")) { if (!(a = cl_word(&p))) { cmd_say("open FILE"); return 0; } app_open(a); return 0; }
        if (cl_is(w, "list")) { table_open(); return 0; }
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
        if (cl_is(w, "pcx")) { cmd_say("pcx is STARSTER's: here eps, pdf, dxf or hpgl -- or File > Save picture"); return 0; }
        return CMD_NOT;
    }
    if (cl_is(w, "screen")) { cmd_say("screen is STARSTER's (its video modes): a window is any size"); return 0; }
    if (cl_is(w, "run")) { if (!(a = cl_word(&p))) { cmd_say("run SCRIPT"); return 0; } return run_script(a); }
    if (cl_is(w, "cls")) { SetWindowText(ed, ""); live = 0; inpos = 0; return 0; }
    if (cl_is(w, "diary")) {                             /* the record to a file (MATLAB's word for it) */
        FILE *f;
        char *t;
        if (!(a = cl_word(&p))) { cmd_say("diary FILE: the console's record, written to a file"); return 0; }
        if (!(f = fopen(a, "wb")) || !(t = all_text())) { if (f) fclose(f); sprintf(cmsg, "can't write %.60s", a); return 0; }
        fwrite(t, 1, strlen(t), f); fclose(f); free(t);
        sprintf(cmsg, "the record written to %.60s", a);
        return 0;
    }
    if (cl_is(w, "help") || !strcmp(w, "?")) { con_print(HELP); return 0; }
    if (cl_is(w, "quit") || cl_is(w, "exit")) { PostMessage(frame, WM_CLOSE, 0, 0); return 0; }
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
    host_init();
    cmsg[0] = 0;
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
    in = t + inpos;
    { int n = tlen(); sel(n, n); SendMessage(ed, EM_REPLACESEL, FALSE, (LPARAM)"\r\n"); }
    live = 0;
    for (p = in; *p; p = q) {
        char line[128];
        size_t k;
        for (q = p; *q && *q != '\r' && *q != '\n'; q++) ;
        k = (size_t)(q - p); if (k > sizeof line - 1) k = sizeof line - 1;
        memcpy(line, p, k); line[k] = 0;
        while (*q == '\r' || *q == '\n') q++;
        if (p != in) con_print(line);                    /* (a pasted line after the first: shown as it runs) */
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
    prompt();
    work_panel(TAB_CONSOLE, conwin, "Console", 1);
}

/* STAR93 /RUN SCRIPT: the script run in the console, as if typed (run "SCRIPT") */
void con_run(const char *path)
{
    char line[300];
    con_open();
    if (!ed) return;
    sprintf(line, "run \"%.280s\"", path);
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
