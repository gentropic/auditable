/*
 * STAR30.C -- StarStereo 93, the DOS edition (STAR30.EXE is
 * its 8.3 name).
 *
 *   STAR30 [file] [/X | /12] [/P | /L] [/WULFF] [/KAMB | /PCT] [/PCX out.pcx | /PNG out.png] [/BATCH] [/NOLOGO]
 *
 * Planes and lines from text -- wuffle's CSVs, plain pairs -- on an equal-area
 * (Schmidt) or equal-angle (Wulff) net, lower hemisphere: the orientation
 * tensor's axes, Woodcock's K, Kamb or 1% contours; a table to edit them in, a
 * cursor to read the net with (and to add what it points at); PCX pictures,
 * and batch runs for the night shift.
 *
 * Design fiction: StarStereo is wuffle's imagined ancestor, written in 2026 as
 * if it shipped in 1993. MIT licence. The arithmetic is integers only (STEREO.C).
 */
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "edit.h"
#include "select.h"
#include "ocdata.h"
#include "doc.h"
#include "lattice.h"
#include "geotool.h"
#include "entry.h"
#include "layerops.h"
#include "statdata.h"
#include "fault.h"
#include "export.h"
#include "cmdline.h"
#include "ui.h"
#include "report.h"
#include "mdrtf.h"
#include "result.h"
#include "command.h"
#include "gcs.h"
#include "fileio.h"
#include "png.h"

#define CFG "STAR30.CFG"

/* ---- STAR30.CFG: what was shown last time ---- */
static char lastdir[80] = "";
static void cfg_read(void)
{
    FILE *f = fopen(CFG, "r");
    char line[120], *v;
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        v = strchr(line, '='); if (!v) continue;
        *v++ = 0; v[strcspn(v, "\r\n")] = 0;
        if (lower_eq(line, "screen")) vmode = lower_eq(v, "x") ? VM_X : VM_12;
        else if (lower_eq(line, "net")) proj = lower_eq(v, "wulff") ? ST_EQUAL_ANGLE : ST_EQUAL_AREA;
        else if (lower_eq(line, "contours")) contour = lower_eq(v, "kamb") ? 1 : lower_eq(v, "pct") ? 2 : lower_eq(v, "dihedra") ? 3 : lower_eq(v, "modified") ? 4 : lower_eq(v, "kernel") ? 5 : 0;
        else if (lower_eq(line, "faults")) show_faults = atoi(v) & 3;
        else if (lower_eq(line, "points")) show_data = atoi(v) != 0;
        else if (lower_eq(line, "circles")) show_gc = lower_eq(v, "auto") ? -1 : atoi(v) != 0;
        else if (lower_eq(line, "stats")) show_stats = atoi(v) != 0;
        else if (lower_eq(line, "dir")) { strncpy(lastdir, v, sizeof lastdir - 1); lastdir[sizeof lastdir - 1] = 0; }
        else if (lower_eq(line, "template")) { strncpy(report_tpl, v, sizeof report_tpl - 1); report_tpl[sizeof report_tpl - 1] = 0; }
    }
    fclose(f);
}
static void cfg_write(void)
{
    FILE *f = fopen(CFG, "w");
    char d[80];
    const char *p = strrchr(fname, '\\');
    if (!f) return;
    if (p) { memcpy(d, fname, (size_t)(p - fname + 1)); d[p - fname + 1] = 0; } else strcpy(d, lastdir);
    fprintf(f, "; StarStereo 3.0 - what was on the screen last time\nscreen=%s\nnet=%s\ncontours=%s\npoints=%d\ncircles=%s\nstats=%d\nfaults=%d\ndir=%s\n",
        vmode == VM_X ? "x" : "12", proj ? "wulff" : "schmidt", contour == 1 ? "kamb" : contour == 2 ? "pct" : contour == 3 ? "dihedra" : contour == 4 ? "modified" : contour == 5 ? "kernel" : "off", show_data,
        show_gc == 0 || show_gc == 1 ? (show_gc ? "1" : "0") : "auto", show_stats, show_faults, d);
    if (report_tpl[0]) fprintf(f, "template=%s\n", report_tpl);   /* (the template reports are made by) */
    fclose(f);
}

/* ---- the screen: what is shown, and a copy underneath for the menus and dialogs ---- */
static gfx scr, base;
static int screen(int m)
{
    if (scr.px) g_close(&scr);
    if (base.px) g_close(&base);
    if (!g_open(&scr, m == VM_X ? 320 : 640, m == VM_X ? 240 : 480) || !g_open(&base, scr.w, scr.h)) return 0;
    if (!vga_mode(m)) return 0;
    vga_palette(m == VM_X ? palx : pal12, 16);
    return 1;
}

static void auto_circles(void) { if (show_gc < 0 || show_gc == 2) show_gc = nplanes && nplanes <= 60 ? 2 : -1; }   /* 2 / -1: on / off by themselves */

/* the status line over the frame: a message, or what the cursor points at (else the base's own key hints) */
static void status_line(void)
{
    char s[120];
    if (msg[0]) ui_status(&scr, msg);
    else if (cur_on && !view_table) { cursor_status(s); ui_status(&scr, s); }
}
/* the status line alone, from the base again, to the screen (the moved cursor's readout) */
static void status_rows(void)
{
    layout L = lay_of(&scr);
    long off = (long)L.bottom * scr.w;
    memcpy(scr.px + off, base.px + off, (size_t)(scr.h - L.bottom) * scr.w);
    status_line();
    vga_show_rows(&scr, L.bottom, scr.h - 1);
}

FILE *klog = 0;                                          /* STARLOG: the developers' timing log */
int ui_checked(int cmd)
{
    switch (cmd) {
    case CMD_POINTS: return show_data;
    case CMD_CIRCLES: return show_gc > 0;
    case CMD_STATS: return show_stats;
    case CMD_TABLE: return view_table;
    case CMD_CURMODE: return cur_on && cur_mode;
    case CMD_SCR12: return vmode == VM_12;
    case CMD_SCRX: return vmode == VM_X;
    case CMD_SCHMIDT: return proj == ST_EQUAL_AREA;
    case CMD_WULFF: return proj == ST_EQUAL_ANGLE;
    case CMD_COFF: return contour == 0;
    case CMD_CKAMB: return contour == 1;
    case CMD_CPCT: return contour == 2;
    case CMD_CDIH: return contour == 3;
    case CMD_CMOD: return contour == 4;
    case CMD_CKER: return contour == 5;
    case CMD_CFILL: return cnt_fill;
    case CMD_CSPH: return cnt_lattice != 0;
    case CMD_SLIP: return (show_faults & 1) != 0;
    case CMD_PTAX: return (show_faults & 2) != 0;
    case CMD_MOHR: return show_mohr;
    case CMD_ROSE: return res_chart() >= 0 && results[res_chart()].kind == RK_ROSE;
    case CMD_HIST: return res_chart() >= 0 && results[res_chart()].kind == RK_HIST;
    case CMD_OFPLANES: return akind == 0;
    case CMD_OFLINES: return akind == 1;
    }
    return 0;
}

static const char *const HELP[] = {      /* lines: a C89 string literal may be 509 characters at most */
    "F1  these keys\n",
    "F2  open a file\n",
    "F3  Schmidt or Wulff\n",
    "F4  points on, off\n",
    "F5  great circles on, off\n",
    "F6  contours: Kamb, 1%, off\n",
    "F7  statistics on, off\n",
    "F8  export the picture (PCX; a name ending .PNG: PNG)\n",
    "F9  640x480, or 320x240\n",
    "F10 the menus (or Alt+letter)\n",
    ":   the command line (help)\n",
    "Tab the table, or the net\n",
    "Ctrl-S save    Alt-X exit\n",
    "\n",
    "ON THE NET\n",
    "Arrows  the cursor (Shift: x10)\n",
    "Space   projected / attitude\n",
    "Enter   add what it points at\n",
    "Esc     hide the cursor\n",
    "\n",
    "IN THE TABLE\n",
    "Arrows  move   Enter  edit\n",
    "Space   plane or line\n",
    "Ins     add a row\n",
    "Del     delete the row\n",
    "\n",
    "A FILE\n",
    "dipdir dip, a pair a line;\n",
    "/L for trend plunge; or a CSV\n",
    "from wuffle (by column name).",
    0 };
static const char *const ABOUT =
    "StarStereo 3.0\n"
    "for DOS\n"
    "STAR30.EXE\n"
    "\n"
    "(c) 1989-1993 Geoscientific\n"
    "Chaos Union. This copy is\n"
    "licensed to CORE SHED 2.\n"
    "\n"
    "386SX or better, 4 MB, VGA.\n"
    "Math coprocessor NOT required:\n"
    "every number here is an integer.\n"
    "\n"
    "A design fiction, written in\n"
    "2026: wuffle's imagined\n"
    "ancestor. gentropic.org/wuffle";

static int save_as(void);
static int save(void) { if (!fname[0]) return save_as(); return data_save(fname, msg); }
static int save_as(void)
{
    char p[80];
    strncpy(p, fname[0] ? fname : "FIELD.DAT", sizeof p - 1); p[sizeof p - 1] = 0;   /* (fname holds a Windows-length path) */
    if (!browse(&scr, &base, "Save data as", p, 1)) return 0;
    return data_save(p, msg);
}
/* the data changed: save it first? 1 to go on, 0 to stay */
static int keep_changes(void)
{
    int a;
    if (!changed) return 1;
    a = ui_ask(&scr, &base, PRODUCT, "The data has changed.\nSave it first?", "Yes|No|Cancel");
    if (a == 'y') return save();
    return a == 'n';
}
static int is_png(const char *p)                     /* the name ends .png, any case */
{
    size_t n = strlen(p);
    return n >= 4 && p[n - 4] == '.' && (p[n - 3] | 32) == 'p' && (p[n - 2] | 32) == 'n' && (p[n - 1] | 32) == 'g';
}
/* the picture, as it is on the screen (or would be: a batch run), into a file -- PNG (core/png.c: the screen's
   palette, cut to the colours used) or PCX; 1 written */
static int write_pic(const char *p, int png)
{
    gfx pic;
    FILE *f;
    int ok, w = vmode == VM_X ? 320 : 640;
    const unsigned char *pal = w >= 640 ? pal12 : palx;
    if (!g_open(&pic, w, w * 3 / 4)) { strcpy(msg, "no memory for the picture"); return 0; }
    render_plot(&pic, 0);
    f = file_open(p, "wb");
    ok = f && (png ? png_write8(f, pic.w, pic.h, pic.px, pic.w, pal, 256) : g_pcx(&pic, pal, f));
    if (f && fclose(f)) ok = 0;
    g_close(&pic);
    sprintf(msg, ok ? "the picture is in %.80s" : "couldn't write %.80s", p);
    return ok;
}
static int write_pcx(const char *p) { return write_pic(p, is_png(p)); }   /* (PCX, or PNG by the name) */
static void export_pcx(void)
{
    char p[80], *dot;
    const char *b = strrchr(fname, '\\');
    strcpy(p, fname[0] ? fname : "STAR30.PCX");
    if ((dot = strrchr(p, '.')) != 0 && (!b || dot > p + (b - fname))) strcpy(dot, ".PCX"); else strcat(p, ".PCX");
    if (!browse(&scr, &base, "Export the picture (PCX, or .PNG: PNG)", p, 1)) return;
    write_pcx(p);
}

/* a command, from a menu or a key; 1 to quit */
static int light = 0;                                     /* the last command drew only boxes, and they healed */
static int in_batch = 0;                                  /* a /BATCH run: no screen; what would be shown is printed */
static int in_gcs = 0;                                    /* a GCS script running: its accounts kept, not shown (print says
                                                             what a script says -- as STAR93's go to their tabs) */

/* what a batch run prints: text, ending its last line; in a /PIPE session a line that starts with a dot gets another
   (as SMTP does), so a reply's last line -- ok, or error: why -- can't be mistaken */
static int in_pipe = 0, script_failed = 0;
static char script_err[160];                              /* a GCS script's error, its first line (a /PIPE reply's error: line) */
static void bout(const char *t)
{
    int start = 1;
    for (; *t; t++) {
        if (*t == '\r') continue;
        if (in_pipe && start && cl_pipe_dot(t)) putchar('.');   /* (a line that could be taken for the reply's end) */
        putchar(*t);
        start = *t == '\n';
    }
    if (!start) putchar('\n');
}

/* a page of text: in a box, or (a batch run) on standard output */
static void show_text(const char *title, const char *text)
{
    report_add(title, text);                           /* (everything shown, kept for File > Save report) */
    if (in_gcs) return;
    if (!in_batch) { ui_textbox(&scr, &base, title, text); return; }
    bout(text);
}

/* Analysis > Oriented core: a core log's alpha/beta(/gamma) made planes (or lines) -- in place of the log in view (its
   columns carried along; the file on disk untouched). The columns by their names; the hole's direction from two
   columns of the log, or asked for: a survey file, or one straight hole's azimuth/plunge */
static void core_command(void)
{
    static char in[64] = "60";
    oc_spec sp;
    int k;
    if (!cmd_core_cols(&sp)) return;
    k = ui_ask(&scr, &base, "Oriented core", "Beta is measured from the bottom\nof the hole (the mark), or its top?", "Bottom|Top");
    if (!k) { light = 1; return; }
    sp.ref = k == 't' ? OC_TOP : OC_BOTTOM;
    if (sp.gamma >= 0) {
        k = ui_ask(&scr, &base, "Oriented core", "Make the planes, or the lines\non them (from gamma)?", "Planes|Lines");
        if (!k) { light = 1; return; }
        sp.lines = k == 'l';
    }
    if (sp.src != OC_COLS) {
        if (!ui_input(&scr, &base, "The hole's direction", "A survey file, or a straight hole's azi/plunge (225/60):", in, sizeof in - 1)) { light = 1; return; }
        if (!cmd_core_dir(&sp, in)) return;
    }
    cmd_core_make(&sp);
}

static void say(const char *s) { strncpy(msg, s, sizeof msg - 1); msg[sizeof msg - 1] = 0; }

/* Analysis > Geometry: each question asked a box at a time; the answer on the status line, the construction drawn */
static void geo_command(int op)
{
    static char in[3][48];
    const char *ip[3];
    int k, nin = GEOTOOL[op].in[2] ? 3 : 2;
    for (k = 0; k < nin; k++)
        if (!ui_input(&scr, &base, GEOTOOL[op].name, GEOTOOL[op].in[k], in[k], sizeof in[k] - 1)) { light = 1; return; }
    for (k = 0; k < 3; k++) ip[k] = in[k];
    cmd_geo(op, ip);
}

/* Analysis > Fold: the planes' poles (the selected ones, when some are) read as a pi diagram; the report, then the
   net redrawn with the constructions */
/* Analysis > Blind zone of a hole */
static void blind_command(void)
{
    static char h[24] = "000/60", al[12] = "15";
    if (!ui_input(&scr, &base, "Blind zone of a hole", "The hole's azimuth/plunge (down +):", h, sizeof h - 1)) { light = 1; return; }
    if (!ui_input(&scr, &base, "Blind zone of a hole", "Planes it meets at alpha below:", al, sizeof al - 1)) { light = 1; return; }
    cmd_blind(h, al);
}

/* Analysis > Find sets: EM with BIC choosing how many, EM or k-means with a number; each row's set in a column.
   how: 'a' (EM, BIC chooses), 'e' (EM), 'k' (k-means); want the number for the last two */
static void sets_command(void)
{
    static char kt[4] = "3";
    int how, want = 0;
    if (n < 5) { say("sets need five measurements or more"); return; }
    how = ui_ask(&scr, &base, "Find sets", "EM, with BIC choosing how many (Auto);\nEM with a number of sets; or k-means?", "Auto|EM|K-means");
    if (!how) { light = 1; return; }
    if (how != 'a') {
        if (!ui_input(&scr, &base, "Find sets", "How many sets (1 to 6):", kt, sizeof kt - 1)) { light = 1; return; }
        want = atoi(kt);
        if (want < 1 || want > 6) { say("from 1 to 6 sets"); return; }
    }
    say(how == 'a' ? "finding the sets: EM for 1 to 6 of them, a while on a slow machine ..." : "finding the sets ...");
    status_rows();                                       /* (now, not after: the sum takes a while) */
    cmd_sets(how, want);
}

/* Analysis > Weights: Terzaghi's for a scanline or hole, a number column's, or none */
static void weights_command(void)
{
    static char line[24] = "90->000", cap[12] = "10", col[CNAME] = "";
    char t[160];
    int k, kk;
    s32 a1, a2, c;
    dvec v;
    if (!nrows) { say("no data to weigh"); return; }
    k = ui_ask(&scr, &base, "Weights", "Weigh the statistics by Terzaghi's\nweights, by a column, or not at all?", "Terzaghi|Column|None");
    if (!k) { light = 1; return; }
    if (k == 'n') { stat_weight_by("", t); say(t); return; }
    if (k == 'c') {
        if (!ui_input(&scr, &base, "Weights", "The column (of numbers):", col, sizeof col - 1)) { light = 1; return; }
        stat_weight_by(col, t); say(t); return;
    }
    if (!ui_input(&scr, &base, "Terzaghi weights", "The scanline or hole, as a line (90->000):", line, sizeof line - 1)) { light = 1; return; }
    if (!att_parse(line, data_conv, 1, &kk, &a1, &a2) || !kk) { say("type the scanline or hole as a line: 90->000, 60->045"); return; }
    if (!ui_input(&scr, &base, "Terzaghi weights", "Weights capped at:", cap, sizeof cap - 1)) { light = 1; return; }
    if (!st_parse_deg(cap, &c) || c < FIX(1)) { say("a cap of 1 or more"); return; }
    st_line(a1, a2, &v);
    stat_terzaghi_column(&v, c, t);
    say(t);
}

/* Analysis > Rotate the data: turned in place of the data in view (the history on the status line) */
static void rotate_command(void)
{
    static char in[32], ang[16] = "30";
    rot_spec R;
    int k, kk, want;
    s32 a1, a2;
    memset(&R, 0, sizeof R);
    if (!nrows) { say("nothing to rotate"); return; }
    k = ui_ask(&scr, &base, "Rotate the data", "About an axis, untilt by the bedding,\nlevel a fold axis, or a declination?", "Axis|Untilt|Level|Declination");
    if (!k) { light = 1; return; }
    R.mode = k == 'a' ? ROT_AXIS : k == 'u' ? ROT_UNTILT : k == 'l' ? ROT_LEVEL : ROT_DECL;
    if (R.mode == ROT_LEVEL && cmd_have_fold) fatt(in, &cmd_fold_axis, 0);
    if (!ui_input(&scr, &base, "Rotate the data", R.mode == ROT_AXIS ? "The axis (a line, 30->045):" : R.mode == ROT_UNTILT ? "The bedding (a plane, 090/30):" :
                  R.mode == ROT_LEVEL ? "The fold axis (a line, 20->090):" : "The declination (east +):", in, sizeof in - 1)) { light = 1; return; }
    if (R.mode == ROT_DECL) { if (!st_parse_deg(in, &R.angle)) { say("type a declination: -21.5, or 12"); return; } }
    else {
        want = R.mode == ROT_UNTILT ? 0 : 1;
        if (!att_parse(in, data_conv, want, &kk, &a1, &a2) || kk != want) { say(want ? "type a line: 30->045" : "type a plane: 090/30"); return; }
        if (kk) st_line(a1, a2, &R.axis); else { R.dd = a1; R.dip = a2; }
        if (R.mode == ROT_AXIS) {
            if (!ui_input(&scr, &base, "Rotate the data", "The angle (right-handed):", ang, sizeof ang - 1)) { light = 1; return; }
            if (!st_parse_deg(ang, &R.angle)) { say("type an angle"); return; }
        }
    }
    cmd_rotate(&R);
}

/* ---- the command line: `:` on the net (or View > Command line), scripts (run FILE, /RUN), batch runs. The words
   and the verbs both DOS editions share are core/cmdline.c's; the rest are STAR30's, and say with arguments what
   the boxes ask. Tried in this order: any beginning of a verb will do, the first that fits wins ---- */
static const char CMDHELP[] =
    "open FILE   new   list   save [FILE]         the data\n"
    "add 045/30 120/60 l 30->090   del N          rows: planes, then lines\n"
    "net schmidt|wulff   contour kamb|1%|off\n"
    "poles|circles|stats on|off (circles: auto)   what is drawn\n"
    "of planes|lines                              which the statistics are of\n"
    "select all|none|invert|EXPR  (dip > 60)      rows\n"
    "report   rtf IN [OUT]   sets [auto | em N | kmeans N]   cone   kent   bingham\n"
    "compare COLUMN A B                           two groups: same mean? spread?\n"
    "spacing SETCOL DISTCOL LINE                  set spacing on a scanline\n"
    "fold   weights terzaghi LINE [CAP] | COLUMN | none\n"
    "rotate axis LINE ANGLE | untilt PLANE | level LINE | north DECL\n"
    "core [top] [lines] [AZI/PLUNGE | SURVEY]     a core log made planes\n"
    "blind AZI/PLUNGE ALPHA                       a hole's blind zone\n"
    "angle A B   meet P Q   plane L M   truedip A B\n"
    "apparent PLANE TREND   rake PLANE RAKE   rakeof PLANE LINE\n"
    "cone3 L M N   points E,N,H E,N,H E,N,H       the calculator\n"
    "clear                                        the constructions off\n"
    "pcx|png|eps|pdf|dxf|hpgl FILE                the picture\n"
    "figures   eps|pdf|dxf|hpgl FILE figure N     the figures, numbered; one\n"
    "undo   redo   screen x|12   table\n"
    "run SCRIPT [name=value]   help [NAME | functions]   quit\n"
    "? EXPR                                       a value: ? sqrt(2)\n"
    "\n"
    "Any beginning of a command will do (s is save, se select). Up and\n"
    "Down bring back the last ones; Enter alone repeats the last.\n"
    "# begins a remark; \"quoted names\" keep spaces and case.\n"
    "Scripts: these, a line each -- or, first line gcs 1, a GCS\n"
    "script: variables, if, for, functions (help functions).\n"
    "STAR30 file /RUN script /BATCH runs one with no screen at all.";

static int command(char *line);
/* ---- scripts: an old command script, a command a line; or a GCS script (its first line `gcs 1`: GCS.H), read whole and
   run by the language, its commands through command() as if typed. What it prints goes to standard output in a batch
   run, else into a box at its end ---- */
static const char *gparams[GCS_MAXPARAM]; static int ngparams;   /* /RUN script name=value ... */
static char *gout; static long goutn;                            /* what an interactive script printed */
static void gcs_print(const char *line)
{
    if (in_batch) { bout(line); return; }
    {   long k = (long)strlen(line);
        char *t = (char *)realloc(gout, (size_t)(goutn + k + 2));
        if (!t) return;
        gout = t; memcpy(gout + goutn, line, (size_t)k); goutn += k; gout[goutn++] = '\n'; gout[goutn] = 0; }
}
static int gcs_command(char *line, char *why, int size)
{
    int r;
    msg[0] = 0;
    r = command(line);
    if (cmd_failed || cl_refused) { strncpy(why, msg, (size_t)size - 1); why[size - 1] = 0; msg[0] = 0; return r < 0 ? -1 : 1; }
    if (msg[0]) gcs_print(msg);                    /* (a command's answer, with what the script prints: stdout, or the box) */
    msg[0] = 0;
    return r < 0 ? -1 : 0;
}
static int gcs_form(const char *title, gcs_field *f, int n) { return !in_batch && ui_form(&scr, &base, title, f, n); }
static int gcs_ask(const char *name, char *val, int size)
{
    char p[80];
    if (in_batch) return 0;
    val[0] = 0;
    sprintf(p, "The script's %.40s:", name);
    return ui_input(&scr, &base, "Script", p, val, size - 1);
}
static char *read_all(const char *path)
{
    FILE *f = file_open(path, "rb");
    long len;
    char *t;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    if ((t = (char *)malloc((size_t)len + 1)) != 0) { len = (long)fread(t, 1, (size_t)len, f); t[len] = 0; }
    fclose(f);
    return t;
}
static int run_script(const char *path)          /* -1: the script said quit */
{
    static int depth = 0;
    char *text, *p, err[1200];
    int r = 0, strict = cl_strict, g;
    if (depth >= 4) { cmd_no("scripts run scripts four deep at most"); return 0; }
    if (!(text = read_all(path))) { sprintf(msg, "can't open %.60s", path); cmd_failed = 1; return 0; }
    g = gcs_is_script(text, err);
    if (g < 0) { free(text); cmd_no(err); return 0; }
    if (g) {                                       /* GCS 1 */
        if (in_gcs) { free(text); cmd_no("a script is running: another is used (use \"x.gcs\" as x), not run"); return 0; }
        in_gcs = 1; goutn = 0;
        r = gcs_run(text, path, gparams, ngparams, !in_batch && !ngparams, err, sizeof err);   /* (someone there, nothing given: the form) */
        in_gcs = 0;
        free(text);
        ngparams = 0;
        if (r == 2) { sprintf(msg, "%.60s not run", path); return 0; }
        if (r == 1) {
            script_failed = 1;
            {   char *nl = strchr(err, '\n'); sprintf(script_err, "%.*s", nl ? (int)(nl - err < 150 ? nl - err : 150) : 150, err); }
            if (in_batch) bout(err);
            else { if (goutn) { gcs_print(""); gcs_print(err); show_text("Script stopped", gout); } else show_text("Script stopped", err); }
            strcpy(msg, "the script stopped: an error");
        } else if (!in_batch && goutn) show_text("Script", gout);
        if (!in_batch && r != 1) sprintf(msg, "%.60s run", path);
        if (in_batch) msg[0] = 0;
        return r < 0 ? -1 : 0;
    }
    depth++;
    cl_strict = 0;
    for (p = text; *p; ) {                         /* an old script: a command a line */
        char l[160], *e = p;
        size_t k;
        while (*e && *e != '\n' && *e != '\r') e++;
        k = (size_t)(e - p) < sizeof l - 1 ? (size_t)(e - p) : sizeof l - 1;
        memcpy(l, p, k); l[k] = 0;
        p = e; while (*p == '\r' || *p == '\n') p++;
        if (!l[0] || l[0] == ';' || l[0] == '#' || l[0] == 0x1A) continue;
        r = command(l);
        if (in_batch && msg[0]) { bout(msg); msg[0] = 0; }
        if (r < 0) break;
    }
    depth--;
    free(text);
    cl_strict = strict;
    return r < 0 ? -1 : 0;
}

static void list_rows(void)                      /* (a batch run's "list") */
{
    long i;
    char t1[16], t2[16], l[120];
    sprintf(l, "%.60s: %ld planes, %ld lines", cl_base(), nplanes, nlines); bout(l);
    for (i = 0; i < nrows; i++) {
        if (!data_valid(&rows[i])) continue;
        fval(t1, rows[i].a1); fval(t2, rows[i].a2);
        sprintf(l, "%5ld  %-5s %6s/%-5s %s", i + 1, rows[i].kind ? "line" : "plane", t1, t2, rows[i].label); bout(l);
    }
}

/* Analysis > Uncertainty, and "uncertainty AZ DIP [DRAWS] [clouds|all|none]" / "uncertainty off": the readings' error
   carried into the answers (UNC.H) */
static void unc_menu(void)
{
    char in[32], t1[16], t2[16];
    unc_spec s = cmd_uspec;
    int k;
    fdec(t1, s.saz, 16, 1); fdec(t2, s.sdip, 16, 1); sprintf(in, "%s %s", t1, t2);
    if (!ui_input(&scr, &base, "Uncertainty", "Errors, 1 sigma: azimuth and dip (2 3):", in, sizeof in - 1)) { light = 1; return; }
    {   char *p = in, *a = cl_word(&p), *b = cl_word(&p);
        if (!a || !b || !st_parse_deg(a, &s.saz) || !st_parse_deg(b, &s.sdip)) { say("the errors: two numbers, azimuth and dip (2 3)"); return; } }
    k = ui_ask(&scr, &base, "Uncertainty", "Draw on the net the answers' clouds,\nand each reading's too, or nothing?", "Clouds|All|None");
    if (!k) { light = 1; return; }
    cmd_unc(&s, k == 'a' ? 2 : k == 'n' ? 0 : 1);
}

/* View > Rose diagram, Histogram, and "rose ..." / "histogram ...": in the net's place (ROSE.H) */
#define rspec rose_spec_of[0]
#define hspec rose_spec_of[1]
#define kspec cmd_kspec
#define uspec cmd_uspec
static void rose_menu(int hist)
{
    rose_spec s = hist ? hspec : rspec;
    int k;
    if (res_chart() >= 0 && results[res_chart()].kind == (hist ? RK_HIST : RK_ROSE)) { res_hide_charts(); return; }   /* (checked: the net back) */
    k = hist ? ui_ask(&scr, &base, "Histogram", "A histogram of ...", "Dip|Plunge|Rake") : ui_ask(&scr, &base, "Rose diagram", "A rose of ...", "Strike|Dip direction|Trend");
    if (!k) { light = 1; return; }
    if (hist) s.what = k == 'p' ? HS_PLUNGE : k == 'r' ? HS_RAKE : HS_DIP;
    else { s.what = k == 'd' ? RS_DIPDIR : k == 't' ? RS_TREND : RS_STRIKE; s.bidir = s.what == RS_STRIKE; }
    cmd_rose(&s, hist);
}

/* Analysis > Kinematic, and "kinematic FACE [PHI [LAT [TLAT]]] [nolimits] [planar|wedge|toppling]": the active dataset's
   planes against a slope face (KIN.H); the analysis kept, one mode drawn */
static void kin_menu(void)
{
    char face[24] = "", fl[32] = "", t1[16], t2[16], t3[16];
    kin_spec s = cmd_kspec;
    int k, kd;
    s32 a1, a2;
    if (cmd_kspec.dip) { fdec(t1, cmd_kspec.dd, 16, 0); fdec(t2, cmd_kspec.dip, 16, 0); sprintf(face, "%s/%s", t1, t2); }
    if (!ui_input(&scr, &base, "Kinematic analysis", "The slope face, dip direction/dip (135/60):", face, sizeof face - 1)) { light = 1; return; }
    if (!att_parse(face, data_conv, 0, &kd, &a1, &a2) || kd != 0) { say("the slope face: a plane, dip direction/dip (135/60)"); return; }
    s.dd = a1; s.dip = a2;
    fdec(t1, s.phi, 16, 0); fdec(t2, s.lat, 16, 0); fdec(t3, s.tlat, 16, 0); sprintf(fl, "%s %s %s", t1, t2, t3);
    if (!ui_input(&scr, &base, "Kinematic analysis", "Friction angle, lateral limits, toppling's (30 20 30):", fl, sizeof fl - 1)) { light = 1; return; }
    {   char *p = fl, *a = cl_word(&p), *b = cl_word(&p), *c = cl_word(&p);
        if (!a || !st_parse_deg(a, &s.phi) || (b && !st_parse_deg(b, &s.lat)) || (c && !st_parse_deg(c, &s.tlat))) { say("friction angle, lateral limits, toppling's: numbers (30 20 30)"); return; } }
    k = ui_ask(&scr, &base, "Kinematic analysis", "Draw which on the net?", "Planar|Wedge|Toppling");
    if (!k) { light = 1; return; }
    cmd_kin(&s, k == 'w' ? KM_WEDGE : k == 't' ? KM_TOPPLE : KM_PLANAR);
}

/* STAR30's own verbs (COMMAND.H): open and list first, new table pcx after the shared ones, screen run help quit
   last -- each where it always stood, so the abbreviations hold */
static int host_verb(int stage, const char *w, char **pp)
{
    char *p = *pp, *a;
    int k;
    if (stage == 0) {
        if (cl_is(w, "open")) {
            if (!(a = cl_word(&p))) { say("open FILE"); return 0; }
            if (!in_batch && !keep_changes()) return 0;
            if (data_load(a, -1, msg)) { res_clear(); table_reset(); cur_on = 0; auto_circles(); }   /* (another file: the results were the last one's) */
            else cmd_failed = 1;
            return 0;
        }
        if (cl_is(w, "list")) { if (in_batch) list_rows(); else view_table = 1; return 0; }
        if (cl_is(w, "look")) { cmd_no("look is StarStereo 93's: this net is always seen from above, north up"); return 0; }
        return CMD_NOT;
    }
    if (stage == 1) {
        if (cl_is(w, "new")) { if (in_batch || keep_changes()) { data_new(); res_clear(); table_reset(); cur_on = 0; say("a new, empty data set"); } return 0; }
        if (cl_is(w, "table")) { view_table = !view_table; return 0; }
        if (cl_is(w, "pcx")) { if (!(a = cl_word(&p))) cmd_no("pcx FILE"); else if (!write_pcx(a)) cmd_failed = 1; return 0; }   /* (FILE.png: a PNG) */
        if (cl_is(w, "png")) {                       /* png FILE: the picture as PNG (no type given: .png added) */
            char q[84], *dot;
            if (!(a = cl_word(&p))) { cmd_no("png FILE"); return 0; }
            strncpy(q, a, sizeof q - 5); q[sizeof q - 5] = 0;
            dot = strrchr(q, '.');
            if (!dot || strchr(dot, '\\') || strchr(dot, '/')) strcat(q, ".png");
            if (!write_pic(q, 1)) cmd_failed = 1;
            return 0;
        }
        return CMD_NOT;
    }
    if (cl_is(w, "screen")) {
        a = cl_word(&p);
        if (!a || !(cl_is(a, "x") || cl_is(a, "12"))) { say("screen x (320x240) | screen 12 (640x480)"); return 0; }
        vmode = cl_is(a, "x") ? VM_X : VM_12;
        if (!in_batch && !screen(vmode)) return -1;
        return 0;
    }
    if (cl_is(w, "run")) {                               /* run SCRIPT [name=value ...] */
        char *b;
        if (!(a = cl_word(&p))) { cmd_no("run SCRIPT [name=value ...]"); return 0; }
        ngparams = 0;
        while ((b = cl_word(&p)) != 0) { if (!strchr(b, '=') || ngparams == GCS_MAXPARAM) { cmd_no("run SCRIPT [name=value ...]: a script's parameters, each name=value"); return 0; } gparams[ngparams++] = b; }
        k = run_script(a);
        if (in_batch) msg[0] = 0;                        /* (its lines have said their piece already) */
        return k;
    }
    if (cl_is(w, "help") || !strcmp(w, "?")) {           /* help: the commands; help NAME: a function or keyword of GCS's */
        char h[700];
        if ((a = cl_word(&p)) != 0 && lower_eq(a, "functions")) { char *t = gcs_help_text(); if (t) { show_text("Functions", t); free(t); } return 0; }
        if (a) { if (gcs_help(a, h, sizeof h)) show_text("Help", h); else { sprintf(h, "no help for %.40s (help alone: the commands)", a); cmd_no(h); } return 0; }
        show_text("Commands", CMDHELP); return 0;
    }
    if (cl_is(w, "quit") || cl_is(w, "exit")) return in_batch || keep_changes() ? -1 : 0;
    return CMD_NOT;
}
static void host_text(const char *title, const char *text) { show_text(title, text); }
static void host_replaced(void) { doc_detach(); table_reset(); cur_on = 0; }   /* (a new layer from the data in view: STAR30 shows the one) */
static void host_columns(void) { table_reset(); }
static void host_init(void)                      /* (COMMAND.H: lent once at the start; the batch flag at each line) */
{
    cmdh.msg = msg; cmdh.msgsz = sizeof msg;
    cmdh.text = host_text; cmdh.columns = host_columns; cmdh.replaced = host_replaced; cmdh.verb = host_verb;
    cmdh.product = PRODUCT; cmdh.engine = ENGINE; cmdh.who = PRODUCT " " ENGINE;
    gcsh.command = gcs_command; gcsh.print = gcs_print; gcsh.ask = gcs_ask; gcsh.changed = 0; gcsh.replaced = host_replaced; gcsh.form = gcs_form;
    cmdh.batch = in_batch;
}
static int command(char *line)
{
    char *q = line;
    cmdh.batch = in_batch;
    while (*q == ' ') q++;
    if (q[0] == '?' && q[1] && q[1] != '?') {             /* ? EXPR: a GCS expression's value (the console as a calculator) */
        char out[400];
        msg[0] = 0; cmd_failed = 0; cl_refused = 0;
        if (!gcs_query(q + 1, out, sizeof out)) { char *nl = strchr(out, '\n'); if (nl) *nl = 0; cmd_no(out); }
        else { strncpy(msg, out, sizeof msg - 1); msg[sizeof msg - 1] = 0; if (in_batch) { bout(out); msg[0] = 0; } }
        return 0;
    }
    return cmd_run(line);
}

/* `:`: the command line on the status line, with the last 16 to come back to */
static char hist[16][80];
static int nhist = 0;
static int cmdline(void)                         /* 1 to quit */
{
    char line[80];
    int k;
    line[0] = 0;
    if (!ui_cmdline(&scr, &base, line, sizeof line, hist, nhist)) { light = 1; return 0; }
    if (!line[0]) { if (!nhist) { light = 1; return 0; } strcpy(line, hist[0]); }
    if (!nhist || strcmp(hist[0], line)) {
        for (k = (nhist < 16 ? nhist : 15); k > 0; k--) strcpy(hist[k], hist[k - 1]);
        strcpy(hist[0], line);
        if (nhist < 16) nhist++;
    }
    return command(line) < 0;
}

/* the menus show what each item is on the command line */
const char *ui_command_of(int cmd)
{
    switch (cmd) {
    case CMD_OPEN: return "open FILE";       case CMD_SAVE: return "save";            case CMD_SAVEAS: return "save FILE";
    case CMD_NEW: return "new";              case CMD_PCX: return "pcx FILE";         case CMD_EXIT: return "quit";
    case CMD_TABLE: return "table";          case CMD_POINTS: return "poles on|off";  case CMD_CIRCLES: return "circles on|off|auto";
    case CMD_STATS: return "stats on|off";   case CMD_SCR12: return "screen 12";      case CMD_SCRX: return "screen x";
    case CMD_SCHMIDT: return "net schmidt";  case CMD_WULFF: return "net wulff";      case CMD_COFF: return "contour off";
    case CMD_CKAMB: return "contour kamb";   case CMD_CPCT: return "contour 1%";      case CMD_CDIH: return "contour dihedra";
    case CMD_CMOD: return "contour modified"; case CMD_CKER: return "contour kernel"; case CMD_CFILL: return cnt_fill ? "contour filled off" : "contour filled on";
    case CMD_CSPH: return cnt_lattice ? "contour grid square" : "contour grid lattice";
    case CMD_SLIP: return "slip";            case CMD_PTAX: return "pt";      case CMD_OFPLANES: return "of planes";
    case CMD_OFLINES: return "of lines";     case CMD_REPORT: return "report";        case CMD_UNDO: return "undo";
    case CMD_REDO: return "redo";            case CMD_SELALL: return "select all";    case CMD_SELNONE: return "select none";
    case CMD_SELINV: return "select invert"; case CMD_SELEXPR: return "select dip > 60";
    case CMD_CORE: return "core [top] [lines] [225/60 | SURVEY.CSV]";
    case CMD_FOLD: return "fold";            case CMD_BLIND: return "blind 000/60 15";
    case CMD_ROTATE: return "rotate axis|untilt|level|north ...";
    case CMD_CLEAROV: return "clear";        case CMD_WEIGHTS: return "weights terzaghi 90->000 10";
    case CMD_CONE: return "cone";            case CMD_SETS: return "sets auto | em N | kmeans N";
    case CMD_FAULTS: return "faults";
    case CMD_STRESS: return "stress";
    case CMD_TEND: return "tendency";
    case CMD_MOHR: return "mohr";
    case CMD_PHASES: return "phases";
    case CMD_KIN: return "kinematic";
    case CMD_ROSE: return "rose";
    case CMD_HIST: return "histogram";
    case CMD_UNC: return "uncertainty";
    case CMD_SAVEREP: return "report save";
    case CMD_RUNSCR: return "run SCRIPT [name=value ...]";
    case CMD_REPTPL: return "report template T.GCT | default | copy FILE";
    case CMD_KENT: return "kent";            case CMD_BINGHAM: return "bingham";
    case CMD_G0: return "angle 30->045 60->120"; case CMD_G1: return "angle 045/30 120/60";
    case CMD_G2: return "meet 045/30 120/60";    case CMD_G3: return "plane 30->045 60->120";
    case CMD_G4: return "truedip 20->045 30->120"; case CMD_G5: return "apparent 090/40 045";
    case CMD_G6: return "rake 090/40 30";        case CMD_G7: return "rakeof 090/40 30->150";
    case CMD_G8: return "cone3 L M N";           case CMD_G9: return "points E,N,H E,N,H E,N,H";
    case CMD_KEYS: case CMD_CMDLINE: return "help";
    }
    return 0;
}

static int run(int cmd)
{
    char p[80], text[2400];
    int i;
    switch (cmd) {
    case CMD_OPEN:
        strcpy(p, fname[0] ? fname : lastdir);           /* the file first; then, if the data has changed, the question */
        if (!browse(&scr, &base, "Open a file", p, 0)) { light = 1; break; }
        if (!keep_changes()) break;
        if (data_load(p, -1, msg)) res_clear();
        table_reset(); cur_on = 0; auto_circles();
        break;
    case CMD_SAVE: save(); break;
    case CMD_SAVEAS: save_as(); break;
    case CMD_NEW: if (keep_changes()) { data_new(); res_clear(); view_table = 1; table_reset(); cur_on = 0; strcpy(msg, "a new, empty data set: Ins adds a row"); } break;
    case CMD_PCX: export_pcx(); light = 1; break;
    case CMD_EXIT: return keep_changes();
    case CMD_UNDO: case CMD_REDO: {
        char what[40];
        if (cmd == CMD_UNDO ? ed_undo(what) : ed_redo(what)) sprintf(msg, "%s: %s", cmd == CMD_UNDO ? "undone" : "redone", what);
        else strcpy(msg, cmd == CMD_UNDO ? "nothing to undo" : "nothing to redo");
        break;
    }
    case CMD_SELALL: case CMD_SELNONE: case CMD_SELINV:
        if (cmd == CMD_SELALL) sel_all(); else if (cmd == CMD_SELNONE) sel_none(); else sel_invert();
        sprintf(msg, "%ld of %ld selected", sel_count(), nrows);
        break;
    case CMD_SELEXPR: {
        static char ex[64] = "dip > 60";
        long k;
        char err[100];
        if (!ui_input(&scr, &base, "Select by expression", "Rows where:", ex, sizeof ex - 1)) { light = 1; break; }
        if (sel_expr(ex, SEL_SET, &k, err)) sprintf(msg, "%s: %ld of %ld selected", ex, k, nrows); else strcpy(msg, err);
        break;
    }
    case CMD_SELDEL: {
        long k = sel_delete();
        if (k) sprintf(msg, "%ld row%s deleted (Ctrl+Z brings %s back)", k, k == 1 ? "" : "s", k == 1 ? "it" : "them"); else strcpy(msg, "nothing selected");
        break;
    }
    case CMD_TABLE: view_table = !view_table; break;
    case CMD_INSROW: view_table = 1; table_key(&scr, K_INS); break;
    case CMD_DELROW: view_table = 1; table_key(&scr, K_DEL); break;
    case CMD_CURMODE: view_table = 0; if (cur_on) cursor_key(' ', 0); else cur_on = 1; break;
    case CMD_CURADD: view_table = 0; if (cur_on) cursor_add(); else { cur_on = 1; strcpy(msg, "the cursor is out: Arrows move it, Enter adds"); } break;
    case CMD_POINTS: show_data = !show_data; break;
    case CMD_CIRCLES: show_gc = show_gc > 0 ? 0 : 1; if (!nplanes) strcpy(msg, "great circles are for planes"); break;
    case CMD_STATS: show_stats = !show_stats; break;
    case CMD_SCR12: case CMD_SCRX:
        vmode = cmd == CMD_SCRX ? VM_X : VM_12;
        if (!screen(vmode)) return 1;
        break;
    case CMD_SCHMIDT: proj = ST_EQUAL_AREA; cdirty = 1; break;
    case CMD_WULFF: proj = ST_EQUAL_ANGLE; cdirty = 1; break;
    case CMD_COFF: contour = 0; break;
    case CMD_CKAMB: contour = 1; cdirty = 1; break;
    case CMD_CPCT: contour = 2; cdirty = 1; break;
    case CMD_CDIH: contour = 3; cdirty = 1; break;
    case CMD_CMOD: contour = 4; cdirty = 1; break;
    case CMD_CKER: contour = 5; cdirty = 1; break;
    case CMD_CFILL: cnt_fill = !cnt_fill; break;
    case CMD_CSPH: cnt_lattice = cnt_lattice ? 0 : LAT_DEFAULT; cdirty = 1; doc_counts_stale(); break;   /* (LATTICE.H) */
    case CMD_SLIP: show_faults ^= 1; break;
    case CMD_PTAX: show_faults ^= 2; break;
    case CMD_MOHR: show_mohr = !show_mohr; if (show_mohr) res_hide_charts(); if (show_mohr && !fault_have) say("no stress held: \"stress\" on a dataset of faults first"); break;
    case CMD_OFPLANES: case CMD_OFLINES:
        akind = cmd == CMD_OFLINES;
        data_refresh();
        if (akind != (cmd == CMD_OFLINES)) sprintf(msg, "there are no %s", cmd == CMD_OFLINES ? "lines" : "planes");
        break;
    case CMD_CORE: core_command(); break;
    case CMD_FOLD: cmd_fold(); break;
    case CMD_BLIND: blind_command(); break;
    case CMD_ROTATE: rotate_command(); break;
    case CMD_CLEAROV: ov_clear(); cmd_have_fold = 0; say("the constructions wiped"); break;
    case CMD_WEIGHTS: weights_command(); break;
    case CMD_CONE: { char t[120]; stat_cone_overlays(t); say(t); break; }
    case CMD_KENT: { char t[120]; stat_kent_overlays(t); say(t); break; }
    case CMD_BINGHAM: { char t[120]; stat_bingham_overlays(t); say(t); break; }
    case CMD_SETS: sets_command(); break;
    case CMD_G0: case CMD_G1: case CMD_G2: case CMD_G3: case CMD_G4: case CMD_G5: case CMD_G6: case CMD_G7: case CMD_G8: case CMD_G9:
        geo_command(cmd - CMD_G0); break;
    case CMD_REPORT: cmd_report(text); show_text("Statistics", text); light = 1; break;
    case CMD_FAULTS: stat_faults(text, "\n"); show_text("Faults", text); light = 1; break;
    case CMD_STRESS: if (stat_stress(text, "\n", 500, 1, 0)) show_text("Stress", text); else say(text); light = 1; break;
    case CMD_TEND: if (stat_tendency(text, "\n")) show_text("Tendency", text); else say(text); light = 1; break;
    case CMD_PHASES: if (stat_phases(text, "\n", 0, 1)) { table_reset(); show_text("Phases", text); } else say(text); light = 1; break;
    case CMD_KIN: kin_menu(); light = 1; break;
    case CMD_ROSE: rose_menu(0); light = 1; break;
    case CMD_HIST: rose_menu(1); light = 1; break;
    case CMD_UNC: unc_menu(); light = 1; break;
    case CMD_SAVEREP: {
        char f[80] = "REPORT.TXT", *dot;
        if (!ui_input(&scr, &base, "Save the report", "Everything computed, into (.TXT, or .RTF for Word):", f, sizeof f - 1)) { light = 1; break; }
        dot = strrchr(f, '.');
        report_write(f, dot && lower_eq(dot, ".rtf"), PRODUCT " " ENGINE, msg);
        light = 1;
        break;
    }
    case CMD_REPTPL: {                                   /* File > Report template: what reports are made by (the command's) */
        char t[160], line[200];
        strcpy(t, report_tpl[0] ? report_tpl : "DEFAULT");
        if (!ui_input(&scr, &base, "Report template", "A template (.GCT) -- or DEFAULT, StarStereo's own:", t, sizeof t - 1)) { light = 1; break; }
        sprintf(line, "report template \"%s\"", lower_eq(t, "default") ? "default" : t);
        command(line);
        light = 1;
        break;
    }
    case CMD_RUNSCR: {                                   /* File > Run a script: picked, its form (a GCS script's), run */
        static char sp[160] = "";
        if (!browse(&scr, &base, "Run a script", sp, 0)) { light = 1; break; }
        ngparams = 0;
        if (run_script(sp) < 0) return 1;
        break;
    }
    case CMD_KEYS: for (text[0] = 0, i = 0; HELP[i]; i++) strcat(text, HELP[i]); ui_textbox(&scr, &base, "Keys", text); light = 1; break;
    case CMD_ABOUT: ui_textbox(&scr, &base, "About", ABOUT); light = 1; break;
    case CMD_CMDLINE: return cmdline();
    }
    return 0;
}

int main(int argc, char **argv)
{
    int i, want = -1, batch = 0, c, quit = 0, redraw = 1, nologo = 0, cmd, show, quick;
    const char *file = 0, *pcx = 0, *pngf = 0, *xfile = 0, *script = 0;
    int xfmt = 0;
    char text[2400];
    host_init();
    fontdir_init(argv[0]);                               /* (the figure files' letters past Helvetica: font files, where the disk has them) */
    scr.px = base.px = 0;
    for (i = 1; i < argc; i++) {                         /* a batch run reads no STAR30.CFG: its picture is the same every time */
        const char *a = argv[i] + 1;                     /* (a switch: / or - -- a Unix shell, Git Bash's, makes /PIPE a path) */
        if ((argv[i][0] == '/' || argv[i][0] == '-') && (lower_eq(a, "batch") || lower_eq(a, "pipe") || lower_eq(a, "pcx") || lower_eq(a, "png")
            || lower_eq(a, "eps") || lower_eq(a, "pdf") || lower_eq(a, "pdfa") || lower_eq(a, "dxf") || lower_eq(a, "hpgl") || lower_eq(a, "wmf"))) batch = 1;
    }
    if (!batch) cfg_read();
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a[0] == '/' || (a[0] == '-' && a[1])) {
            a++;
            if (lower_eq(a, "x")) vmode = VM_X;
            else if (lower_eq(a, "12")) vmode = VM_12;
            else if (lower_eq(a, "p")) want = 0;
            else if (lower_eq(a, "l")) want = 1;
            else if (lower_eq(a, "wulff")) proj = ST_EQUAL_ANGLE;
            else if (lower_eq(a, "schmidt")) proj = ST_EQUAL_AREA;
            else if (lower_eq(a, "kamb") || lower_eq(a, "contour")) contour = 1;
            else if (lower_eq(a, "pct")) contour = 2;
            else if (lower_eq(a, "batch")) batch = 1;
            else if (lower_eq(a, "pipe")) batch = in_pipe = 1;   /* commands on stdin, replies on stdout (PIPE.TXT in the manual) */
            else if (lower_eq(a, "nologo")) nologo = 1;
            else if (lower_eq(a, "strict")) gcs_strict = 1;   /* scripts strict from their first line (an inf or nan made: an error) */
            else if (lower_eq(a, "pcx") && i + 1 < argc) pcx = argv[++i];   /* (out.png: a PNG) */
            else if (lower_eq(a, "png") && i + 1 < argc) pngf = argv[++i];
            else if (lower_eq(a, "run") && i + 1 < argc) script = argv[++i];
            else if ((lower_eq(a, "eps") || lower_eq(a, "pdf") || lower_eq(a, "pdfa") || lower_eq(a, "dxf") || lower_eq(a, "hpgl") || lower_eq(a, "wmf")) && i + 1 < argc) {
                xfmt = lower_eq(a, "eps") ? EXP_EPS : lower_eq(a, "pdfa") ? EXP_PDFA : lower_eq(a, "pdf") ? EXP_PDF : lower_eq(a, "dxf") ? EXP_DXF : lower_eq(a, "wmf") ? EXP_WMF : EXP_HPGL;
                xfile = argv[++i];
            }
            else if (lower_eq(a, "rtf") && i + 1 < argc) {      /* /RTF IN [OUT]: Markdown made into RTF, and done (no screen) */
                const char *o = i + 2 < argc && argv[i + 2][0] != '/' ? argv[i + 2] : 0;
                int ok = md_file_to_rtf(argv[i + 1], o, msg);
                printf("STAR30: %s\n", msg);
                return ok ? 0 : 1;
            }
            else if (lower_eq(a, "?") || lower_eq(a, "h")) {
                printf("%s  %s\nSTAR30 /RTF in.txt [out.rtf]   (Markdown -- a saved report, notes -- as RTF)\nSTAR30 [file] [/X | /12] [/P | /L] [/WULFF] [/KAMB | /PCT] [/PCX out.pcx | /PNG out.png] [/EPS | /PDF | /DXF | /HPGL | /WMF out] [/RUN script] [/STRICT] [/BATCH | /PIPE] [/NOLOGO]\n", PRODUCT, ENGINE);
                return 0;
            } else { printf("STAR30: unknown switch %s (STAR30 /? for help)\n", argv[i]); return 1; }
        } else if (strchr(a, '=') && script && ngparams < GCS_MAXPARAM) gparams[ngparams++] = a;   /* (a script's parameter) */
        else file = a;
    }
    if (file && !data_load(file, want, msg)) { printf("STAR30: %s\n", msg); return 1; }
    if (!file) data_new();
    auto_circles();
    if (in_pipe) {                                       /* /PIPE: a line in, its reply out, until the end of stdin (or quit) */
        char line[512];
        int r = 0;
        in_batch = 1;
        if (script) { script_failed = 0; run_script(script); }
        while (r >= 0 && fgets(line, sizeof line, stdin)) {
            line[strcspn(line, "\r\n")] = 0;
            msg[0] = 0; cmd_failed = 0; cl_refused = 0; script_failed = 0;
            r = command(line);
            if (script_failed) printf("error: %s\n", script_err);
            else if (cmd_failed || cl_refused) { const char *e = msg[0] ? msg : "refused"; printf("error: %.*s\n", (int)strcspn(e, "\r\n"), e); }
            else { if (msg[0]) bout(msg); printf("ok\n"); }
            fflush(stdout);
        }
        return 0;
    }
    if (batch) {                                         /* the report, and the picture if asked */
        in_batch = 1;
        if (script) { run_script(script); if (msg[0]) printf("%s\n", msg); }   /* (a script says what to print: report, list ...; what refused it, left over) */
        else { cmd_report(text); fputs(text, stdout); }
        if (pcx) {
            if (!write_pcx(pcx)) { printf("STAR30: %s\n", msg); return 1; }
            printf("%s\n", msg);
        }
        if (pngf) {
            if (!write_pic(pngf, 1)) { printf("STAR30: %s\n", msg); return 1; }
            printf("%s\n", msg);
        }
        if (xfile) {                                     /* the figure for a journal, a CAD drawing or a plotter */
            const char *b = file ? strrchr(file, '\\') : 0;
            b = b ? b + 1 : (file ? file : "untitled");
            if (!net_export(xfile, xfmt, b, msg)) { printf("STAR30: %s\n", msg); return 1; }
            printf("%s\n", msg);
        }
        return 0;
    }
    if (!screen(vmode)) { vga_mode(VM_TEXT); printf("STAR30: no VGA, or no memory\n"); return 1; }
    msg[0] = 0;
    if (!file) { view_table = 0; strcpy(msg, "F2 opens a file, Tab a new table  -  F1 the keys  -  F10 the menus"); }
    render_base(&base, 1);
    if (!nologo) ui_splash(&scr, &base);
    if (script) { quit = run_script(script) < 0; render_base(&base, 1); }
    show = 1;
    klog = getenv("STARLOG") ? fopen(getenv("STARLOG"), "w") : 0;     /* timing, for the developers: key and BIOS ticks */
    while (!quit) {
        if (redraw) {
            if (klog) fprintf(klog, "base< %ld\n", vga_ticks());
            render_base(&base, 1); redraw = 0; show = 1;
            if (klog) fprintf(klog, "base> %ld\n", vga_ticks());
        }
        if (show) {                                      /* the whole frame: the base, the status line, the cursor */
            cursor_xor(0);                               /* (the XORed cursor off the screen before the frame goes) */
            ui_restore(&scr, &base);
            if (!vga_direct()) draw_cursor(&scr);
            status_line();
            if (klog) fprintf(klog, "vga< %ld\n", vga_ticks());
            vga_show(&scr);
            if (klog) fprintf(klog, "vga> %ld\n", vga_ticks());
            cursor_xor(1);
            show = 0;
        }
        if (klog) { fprintf(klog, "shown %ld\n", vga_ticks()); fflush(klog); }
        c = vga_key();
        if (klog) fprintf(klog, "key %d %ld\n", c, vga_ticks());
        msg[0] = 0;
        cmd = CMD_NONE;
        quick = !view_table && (c == K_UP || c == K_DOWN || c == K_LEFT || c == K_RIGHT || (cur_on && (c == ' ' || c == K_ESC)));
        if (!quick && !view_table) cursor_xor(0);        /* anything else may draw over it: off first */
        if (quick) {                                     /* the net's cursor: off the screen, moved, back on */
            cursor_xor(0);
            if (c == K_ESC) cur_on = 0;                  /* off: the screen under it is the base already */
            else if (c == ' ') cursor_key(' ', 0); else cursor_key(c, vga_shift());
            if (vga_direct()) { cursor_xor(1); status_rows(); } else show = 1;
            continue;
        }
        redraw = 1;
        if (c == K_F10) cmd = ui_menu(&scr, &base, 0);
        else if (alt_letter(c) == 'x') cmd = CMD_EXIT;
        else if (alt_letter(c) && ui_menu_of(alt_letter(c)) >= 0) cmd = ui_menu(&scr, &base, ui_menu_of(alt_letter(c)));
        else if (c == K_F1) cmd = CMD_KEYS;
        else if (c == K_F2) cmd = CMD_OPEN;
        else if (c == K_F3) cmd = proj ? CMD_SCHMIDT : CMD_WULFF;
        else if (c == K_F4) cmd = CMD_POINTS;
        else if (c == K_F5) cmd = CMD_CIRCLES;
        else if (c == K_F6) cmd = contour == 0 ? CMD_CKAMB : contour == 1 ? CMD_CPCT : CMD_COFF;
        else if (c == K_F7) cmd = CMD_STATS;
        else if (c == K_F8) cmd = CMD_PCX;
        else if (c == K_F9) cmd = vmode == VM_X ? CMD_SCR12 : CMD_SCRX;
        else if (c == K_CTRL('S')) cmd = CMD_SAVE;
        else if ((c == K_CTRL('Z') || c == K_CTRL('Y')) && !table_editing()) cmd = c == K_CTRL('Z') ? CMD_UNDO : CMD_REDO;
        else if (c == K_TAB && !view_table) cmd = CMD_TABLE;
        else if (c == ':' && !view_table) cmd = CMD_CMDLINE;
        else if (view_table) {
            int t = table_key(&scr, c), y0[6], y1[6], k, nb, ry0, ry1, rx0, rx1, dy;
            if (t == 2) {                                /* only rows changed: redraw them in the base, send only them */
                nb = table_quick(&base, y0, y1);
                for (k = 0; k < nb; k++) {
                    memcpy(scr.px + (long)y0[k] * scr.w, base.px + (long)y0[k] * scr.w, (size_t)(y1[k] - y0[k] + 1) * scr.w);
                    if (vga_direct()) vga_show_rows(&scr, y0[k], y1[k]);
                }
                if (!vga_direct()) show = 1;
                redraw = 0;
            } else if (t == 3 && vga_direct()) {         /* a row's scroll: the screen moves itself (latch copies) */
                nb = table_scroll(&base, &ry0, &ry1, &rx1, &dy, y0, y1);
                vga_scroll_rect(0, ry0, rx1, ry1, dy);      /* (scr's copy of the region goes stale: all that sends from scr
                                                               copies its own bands from the base first) */
                for (k = 0; k < nb; k++) {
                    memcpy(scr.px + (long)y0[k] * scr.w, base.px + (long)y0[k] * scr.w, (size_t)(y1[k] - y0[k] + 1) * scr.w);
                    vga_show_rect(&scr, 0, y0[k], rx1, y1[k]);
                }
                redraw = 0;
            } else if (t == 3 || t == 4) {               /* further: the rows region alone */
                table_area(&base, &rx0, &ry0, &rx1, &ry1);
                for (k = ry0; k <= ry1; k++) memcpy(scr.px + (long)k * scr.w, base.px + (long)k * scr.w, (size_t)scr.w);
                if (vga_direct()) vga_show_rect(&scr, rx0, ry0, rx1, ry1); else show = 1;
                redraw = 0;
            } else if (!t && (c == K_TAB || c == K_ESC)) view_table = 0;
            else if (!t) redraw = 0;
        }
        else if (c == K_ENTER && cur_on) cursor_add();
        else if ((c == 'c' || c == 'C') && cur_on && !view_table) cursor_cone(10);
        else if (c == K_ESC && cur_on) { cur_on = 0; redraw = 0; show = 1; }
        else if (c == K_INS) cmd = CMD_INSROW;
        else { redraw = 0; show = 1; }
        if ((c == K_F10 || (alt_letter(c) && alt_letter(c) != 'x')) && cmd == CMD_NONE) light = 1;   /* a menu left: it healed itself */
        if (cmd != CMD_NONE) quit = run(cmd);
        if (light) {                                     /* nothing under the boxes changed: the cursor and the status line back */
            light = 0; redraw = 0; show = 0;
            if (vga_direct()) { cursor_xor(1); status_rows(); } else show = 1;
        }
        if (!redraw && !quick) show = show || cmd != CMD_NONE || c == K_F10;
    }
    cfg_write();
    g_close(&scr); g_close(&base);
    vga_mode(VM_TEXT);
    printf("%s - %s\nThank you for using StarStereo.\n", PRODUCT, ENGINE);
    return 0;
}
