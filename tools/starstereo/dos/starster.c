/*
 * STARSTER.C -- StarStereo 93, the Professional DOS Engine (STARSTER.EXE is
 * its 8.3 name).
 *
 *   STARSTER [file] [/X | /12] [/P | /L] [/WULFF] [/KAMB | /PCT] [/PCX out.pcx] [/BATCH] [/NOLOGO]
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
#include "geotool.h"
#include "entry.h"
#include "layerops.h"
#include "statdata.h"
#include "fault.h"
#include "export.h"
#include "cmdline.h"
#include "ui.h"
#include "report.h"
#include "result.h"

#define CFG "STARSTER.CFG"

/* ---- the report: the analysis in words (the batch run prints it; Analysis > Report shows it) ---- */
static void report(char *out)
{
    out += sprintf(out, "%s\n%s\n\n", PRODUCT, ENGINE);
    stat_report(out, "\n");                          /* (the core's, as STAR93's) */
}

/* ---- STARSTER.CFG: what was shown last time ---- */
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
        else if (lower_eq(line, "contours")) contour = lower_eq(v, "kamb") ? 1 : lower_eq(v, "pct") ? 2 : lower_eq(v, "dihedra") ? 3 : 0;
        else if (lower_eq(line, "faults")) show_faults = atoi(v) & 3;
        else if (lower_eq(line, "points")) show_data = atoi(v) != 0;
        else if (lower_eq(line, "circles")) show_gc = lower_eq(v, "auto") ? -1 : atoi(v) != 0;
        else if (lower_eq(line, "stats")) show_stats = atoi(v) != 0;
        else if (lower_eq(line, "dir")) { strncpy(lastdir, v, sizeof lastdir - 1); lastdir[sizeof lastdir - 1] = 0; }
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
    fprintf(f, "; StarStereo 93 - what was on the screen last time\nscreen=%s\nnet=%s\ncontours=%s\npoints=%d\ncircles=%s\nstats=%d\nfaults=%d\ndir=%s\n",
        vmode == VM_X ? "x" : "12", proj ? "wulff" : "schmidt", contour == 1 ? "kamb" : contour == 2 ? "pct" : contour == 3 ? "dihedra" : "off", show_data,
        show_gc == 0 || show_gc == 1 ? (show_gc ? "1" : "0") : "auto", show_stats, show_faults, d);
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
    "F8  export the picture (PCX)\n",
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
    "StarStereo 93\n"
    "Professional DOS Engine 3.0\n"
    "STARSTER.EXE\n"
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
/* the picture, as it is on the screen (or would be: a batch run), into a PCX file; 1 written */
static int write_pcx(const char *p)
{
    gfx pic;
    FILE *f;
    int ok, w = vmode == VM_X ? 320 : 640;
    if (!g_open(&pic, w, w * 3 / 4)) { strcpy(msg, "no memory for the picture"); return 0; }
    render_plot(&pic, 0);
    f = fopen(p, "wb");
    ok = f && g_pcx(&pic, w >= 640 ? pal12 : palx, f);
    if (f) fclose(f);
    g_close(&pic);
    sprintf(msg, ok ? "the picture is in %.80s" : "couldn't write %.80s", p);
    return ok;
}
static void export_pcx(void)
{
    char p[80], *dot;
    const char *b = strrchr(fname, '\\');
    strcpy(p, fname[0] ? fname : "STARSTER.PCX");
    if ((dot = strrchr(p, '.')) != 0 && (!b || dot > p + (b - fname))) strcpy(dot, ".PCX"); else strcat(p, ".PCX");
    if (!browse(&scr, &base, "Export the picture (PCX)", p, 1)) return;
    write_pcx(p);
}

/* a command, from a menu or a key; 1 to quit */
static int light = 0;                                     /* the last command drew only boxes, and they healed */
static int in_batch = 0;                                  /* a /BATCH run: no screen; what would be shown is printed */

/* a page of text: in a box, or (a batch run) on standard output */
static void show_text(const char *title, const char *text)
{
    size_t k = strlen(text);
    report_add(title, text);                           /* (everything shown, kept for File > Save report) */
    if (!in_batch) { ui_textbox(&scr, &base, title, text); return; }
    fputs(text, stdout);
    if (k && text[k - 1] != '\n') putchar('\n');
}

/* Analysis > Oriented core: a core log's alpha/beta(/gamma) made planes (or lines) -- in place of the log in view (its
   columns carried along; the file on disk untouched). The columns by their names; the hole's direction from two
   columns of the log, or asked for: a survey file, or one straight hole's azimuth/plunge */
static int col_like(const char *const *names)
{
    int c;
    for (; *names; names++) for (c = 0; c < ncols; c++) if (lower_eq(cols[c].name, *names)) return c;
    return -1;
}
static int core_cols(oc_spec *sp)
{
    static const char *const A[] = { "alpha", 0 }, *const B[] = { "beta", 0 }, *const G_[] = { "gamma", 0 },
        *const HO[] = { "hole", "holeid", "hole_id", "bhid", "dhid", "borehole", 0 }, *const DE[] = { "depth", "from", "at", "md", 0 },
        *const HA[] = { "hole azimuth", "hole_azimuth", "hole azi", "azimuth", "azi", 0 }, *const HD[] = { "hole dip", "hole_dip", "hole plunge", "dip", "inclination", "plunge", 0 };
    memset(sp, 0, sizeof *sp);
    sp->alpha = col_like(A); sp->beta = col_like(B); sp->gamma = col_like(G_);
    sp->hazi = col_like(HA); sp->hdip = col_like(HD); sp->hole = col_like(HO); sp->depth = col_like(DE);
    if (sp->alpha < 0 || sp->beta < 0) { strcpy(msg, "Oriented core needs a core log: columns named alpha and beta"); return 0; }
    if (sp->hazi >= 0 && sp->hdip >= 0) sp->src = OC_COLS;
    return 1;
}
/* the hole's direction as typed: a survey file's name, a straight hole's azi/plunge, or a vertical hole's plunge */
static int core_dir(oc_spec *sp, const char *in)
{
    char m2[160];
    int n1;
    s32 a, b;
    if ((n1 = st_parse_deg(in, &a)) != 0 && (in[n1] == '/' || in[n1] == ' ') && st_parse_deg(in + n1 + 1, &b)) { sp->src = OC_CONST; sp->azi = a; sp->plunge = b; }
    else if (!st_parse_deg(in, &a) && strchr(in, '/') == 0) {   /* (a name: the survey) */
        if (!sv_load(in, m2)) { strncpy(msg, m2, sizeof msg - 1); msg[sizeof msg - 1] = 0; return 0; }
        if (sp->hole < 0 || sp->depth < 0) { strcpy(msg, "a survey needs the log's hole and depth columns"); return 0; }
        sp->src = OC_SURVEY;
    } else { sp->src = OC_CONST; sp->azi = 0; sp->plunge = a; }   /* (one number: a vertical hole's plunge) */
    return 1;
}
static void core_make(oc_spec *sp)
{
    char m2[160];
    if (oc_to_layer(sp, "core", m2) > 0) { doc_detach(); table_reset(); cur_on = 0; auto_circles(); }
    strncpy(msg, m2, sizeof msg - 1); msg[sizeof msg - 1] = 0;
}
static void core_command(void)
{
    static char in[64] = "60";
    oc_spec sp;
    int k;
    if (!core_cols(&sp)) return;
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
        if (!core_dir(&sp, in)) return;
    }
    core_make(&sp);
}

static void say(const char *s) { strncpy(msg, s, sizeof msg - 1); msg[sizeof msg - 1] = 0; }

/* Analysis > Geometry: each question asked a box at a time; the answer on the status line, the construction drawn */
static void geo_finish(int op, const char *const ip[3])
{
    const char *want;
    overlay ov[4];
    int nov, badk, k;
    char t[200];
    if (!geotool_run(op, ip, data_conv, t, ov, &nov, &badk, &want)) { sprintf(t, "%s type %s", GEOTOOL[op].in[badk], want); say(t); return; }
    for (k = 0; k < nov; k++) ov_add(ov[k].kind, &ov[k].d, ov[k].half, ov[k].col, ov[k].dash, ov[k].label);
    say(t);
}
static void geo_command(int op)
{
    static char in[3][48];
    const char *ip[3];
    int k, nin = GEOTOOL[op].in[2] ? 3 : 2;
    for (k = 0; k < nin; k++)
        if (!ui_input(&scr, &base, GEOTOOL[op].name, GEOTOOL[op].in[k], in[k], sizeof in[k] - 1)) { light = 1; return; }
    for (k = 0; k < 3; k++) ip[k] = in[k];
    geo_finish(op, ip);
}

/* Analysis > Fold: the planes' poles (the selected ones, when some are) read as a pi diagram; the report, then the
   net redrawn with the constructions */
static dvec fold_axis;
static int have_fold;
static void fold_command(void)
{
    dvec *p;
    long i, k = 0, sel = 0;
    geo_fold F;
    char t[800], a[16], b[16], c[16], s1[12], s2[12], cone[40];
    for (i = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i]) && (rows[i].flags & ROW_SEL)) sel++;
    if (!(p = (dvec *)malloc((size_t)(nrows ? nrows : 1) * sizeof *p))) { say("no memory"); return; }
    for (i = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i]) && (!sel || (rows[i].flags & ROW_SEL))) p[k++] = rows[i].d;
    if (k < 3) {                                       /* no planes enough: lines, read as fold axes -> the hinge surface */
        dvec hs;
        s32 sp;
        for (k = 0, i = 0; i < nrows; i++) if (rows[i].kind == 1 && data_valid(&rows[i]) && (!sel || (rows[i].flags & ROW_SEL))) p[k++] = rows[i].d;
        if (!geo_hinge_surface(p, k, &hs, &sp)) { free(p); say("a fold needs three planes or more (or three fold axes, for the hinge surface)"); return; }
        free(p);
        ov_add(OV_PLANE, &hs, 0, C_AXIS, 0, "");
        fatt(a, &hs, 1); fval(s1, sp);
        sprintf(t, "From %ld fold axes\n\nThe hinge surface  %s\nAxes off it        %s deg rms", k, a, s1);
        show_text("Hinge surface", t);
        return;
    }
    if (!geo_fold_of(p, k, &F)) { free(p); say("a fold needs three planes or more (the selected ones, when some are)"); return; }
    stat_axis_cone(p, k, cone);                          /* (Bingham's, about the poles' S3: drawn) */
    free(p);
    fold_axis = F.axis; have_fold = 1;
    ov_add(OV_PLANE, &F.axis, 0, C_AXIS, 1, "");
    ov_add(OV_PLANE, &F.axial, 0, C_AXIS, 0, "");
    ov_add(OV_LINE, &F.axis, 0, C_AXIS, 0, "fold axis");
    fatt(a, &F.axis, 0); fatt(b, &F.limb[0], 1); fatt(c, &F.limb[1], 1);
    fval(s1, F.spread); fval(s2, F.interlimb);
    sprintf(t, "From %ld poles (%s)\n\n"
               "Axis (pi girdle's pole)  %s\n"
               "Off the pi girdle        %s deg rms%s\n"
               "Limbs (%ld and %ld poles)  %s and %s\n"
               "Interlimb angle          %s, %s\n", k, sel ? "the selection" : "every plane", a, s1,
               F.spread < FIX(5) ? ", cylindrical" : F.spread < FIX(10) ? ", near cylindrical" : ", not cylindrical",
               F.nlimb[0], F.nlimb[1], b, c, s2, F.tightness);
    fatt(a, &F.axial, 1);
    sprintf(t + strlen(t), "Axial plane              %s, %s\n", a, F.attitude);
    if (cone[0]) sprintf(t + strlen(t), "The axis's 95%% cone     %s deg (Bingham)\n", cone);
    strcat(t, "\n(Fleuty's names. The interlimb angle takes\nthe poles to lie between the limbs.)");
    show_text("Fold", t);
}

/* Analysis > Blind zone of a hole */
static void blind_finish(const char *h, const char *al)
{
    char t[120];
    s32 az, pl, a;
    int n1;
    if (!(n1 = st_parse_deg(h, &az)) || (h[n1] != '/' && h[n1] != ' ') || !st_parse_deg(h + n1 + 1, &pl) || pl < -FIX(90) || pl > FIX(90)) { say("type the hole as azimuth/plunge: 000/60"); return; }
    if (!st_parse_deg(al, &a) || a <= 0 || a >= FIX(90)) { say("alpha: between 0 and 90"); return; }
    sprintf(t, "a hole %.20s's blind zone (alpha below %.8s): %ld of %ld planes plot in it", h, al, ov_blind(deg_norm(az), pl, a), nplanes);
    say(t);
}
static void blind_command(void)
{
    static char h[24] = "000/60", al[12] = "15";
    if (!ui_input(&scr, &base, "Blind zone of a hole", "The hole's azimuth/plunge (down +):", h, sizeof h - 1)) { light = 1; return; }
    if (!ui_input(&scr, &base, "Blind zone of a hole", "Planes it meets at alpha below:", al, sizeof al - 1)) { light = 1; return; }
    blind_finish(h, al);
}

/* Analysis > Find sets: EM with BIC choosing how many, EM or k-means with a number; each row's set in a column.
   how: 'a' (EM, BIC chooses), 'e' (EM), 'k' (k-means); want the number for the last two */
static void sets_finish(int how, int want)
{
    char out[1400];
    int k = stat_find_sets(how == 'k', how == 'a' ? 0 : want, out, "\n");
    if (k < 0) { say(out); return; }
    show_text("Sets", out);                          /* (then the net redrawn: the means are on it) */
    say(k ? "the sets are in the column \"set\"; their means are drawn" : "no sets found");
}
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
    sets_finish(how, want);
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
static void rotate_finish(rot_spec *R)
{
    char t[160];
    if (rot_to_layer(R, "turned", t) > 0) { doc_detach(); table_reset(); cur_on = 0; auto_circles(); }
    say(t);
}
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
    if (R.mode == ROT_LEVEL && have_fold) fatt(in, &fold_axis, 0);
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
    rotate_finish(&R);
}

/* ---- the command line: `:` on the net (or View > Command line), scripts (run FILE, /RUN), batch runs. The words
   and the verbs both DOS editions share are core/cmdline.c's; the rest are STARSTER's, and say with arguments what
   the boxes ask. Tried in this order: any beginning of a verb will do, the first that fits wins ---- */
static const char CMDHELP[] =
    "open FILE   new   list   save [FILE]         the data\n"
    "add 045/30 120/60 l 30->090   del N          rows: planes, then lines\n"
    "net schmidt|wulff   contour kamb|1%|off\n"
    "poles|circles|stats on|off (circles: auto)   what is drawn\n"
    "of planes|lines                              which the statistics are of\n"
    "select all|none|invert|EXPR  (dip > 60)      rows\n"
    "report   sets [auto | em N | kmeans N]   cone   kent   bingham\n"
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
    "pcx|eps|pdf|dxf|hpgl FILE                    the picture\n"
    "undo   redo   screen x|12   table\n"
    "run SCRIPT   help   quit\n"
    "\n"
    "Any beginning of a command will do (s is save, se select). Up and\n"
    "Down bring back the last ones; Enter alone repeats the last.\n"
    "# begins a remark; \"quoted names\" keep spaces and case.\n"
    "Scripts: these, a line each. A first line gcs 1 asks for\n"
    "whole commands (no abbreviations). STARSTER file /RUN script\n"
    "/BATCH runs one with no screen at all.";

static int command(char *line);
static int run_script(const char *path)          /* -1: the script said quit */
{
    static int depth = 0;
    FILE *f;
    char l[160];
    int r = 0, strict = cl_strict;
    if (depth >= 4) { say("scripts run scripts four deep at most"); return 0; }
    if (!(f = fopen(path, "r"))) { sprintf(msg, "can't open %.60s", path); return 0; }
    depth++;
    cl_strict = 0;                                     /* (until its `gcs 1`, if it has one) */
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (!l[0] || l[0] == ';' || l[0] == '#') continue;
        r = command(l);
        if (in_batch && msg[0]) printf("%s\n", msg);
        if (r < 0) break;
    }
    depth--;
    fclose(f);
    cl_strict = strict;
    return r < 0 ? -1 : 0;
}

/* a direction typed: a line (line 1) or a plane, as att_parse reads them; 1 understood */
static int typed_dir(const char *t, int line, dvec *v, s32 *a1, s32 *a2)
{
    int k;
    s32 b1, b2;
    if (!t || !att_parse(t, data_conv, line, &k, &b1, &b2) || k != line) return 0;
    if (k) st_line(b1, b2, v); else st_pole(b1, b2, v);
    if (a1) { *a1 = b1; *a2 = b2; }
    return 1;
}

static void list_rows(void)                      /* (a batch run's "list") */
{
    long i;
    char t1[16], t2[16];
    printf("%s: %ld planes, %ld lines\n", cl_base(), nplanes, nlines);
    for (i = 0; i < nrows; i++) {
        if (!data_valid(&rows[i])) continue;
        fval(t1, rows[i].a1); fval(t2, rows[i].a2);
        printf("%5ld  %-5s %6s/%-5s %s\n", i + 1, rows[i].kind ? "line" : "plane", t1, t2, rows[i].label);
    }
}

/* Analysis > Uncertainty, and "uncertainty AZ DIP [DRAWS] [clouds|all|none]" / "uncertainty off": the readings' error
   carried into the answers (UNC.H) */
static unc_spec uspec = { 2L << 16, 3L << 16, 300 };
static int unc_go(const unc_spec *s, int clouds)
{
    static char text[1600];
    if (stat_uncertainty(text, "\n", s, clouds)) { uspec = *s; show_text("Uncertainty", text); return 1; }
    say(text);
    return 0;
}
static void unc_menu(void)
{
    char in[32], t1[16], t2[16];
    unc_spec s = uspec;
    int k;
    fdec(t1, s.saz, 16, 1); fdec(t2, s.sdip, 16, 1); sprintf(in, "%s %s", t1, t2);
    if (!ui_input(&scr, &base, "Uncertainty", "Errors, 1 sigma: azimuth and dip (2 3):", in, sizeof in - 1)) { light = 1; return; }
    {   char *p = in, *a = cl_word(&p), *b = cl_word(&p);
        if (!a || !b || !st_parse_deg(a, &s.saz) || !st_parse_deg(b, &s.sdip)) { say("the errors: two numbers, azimuth and dip (2 3)"); return; } }
    k = ui_ask(&scr, &base, "Uncertainty", "Draw on the net the answers' clouds,\nand each reading's too, or nothing?", "Clouds|All|None");
    if (!k) { light = 1; return; }
    unc_go(&s, k == 'a' ? 2 : k == 'n' ? 0 : 1);
}

/* View > Rose diagram, Histogram, and "rose ..." / "histogram ...": in the net's place (ROSE.H) */
#define rspec rose_spec_of[0]
#define hspec rose_spec_of[1]
static int rose_run(const rose_spec *s, int hist)
{
    static char text[1700];
    if (stat_rose(text, "\n", s, hist)) { show_text(hist ? "Histogram" : "Rose diagram", text); return 1; }
    say(text);
    return 0;
}
static void rose_menu(int hist)
{
    rose_spec s = hist ? hspec : rspec;
    int k;
    if (res_chart() >= 0 && results[res_chart()].kind == (hist ? RK_HIST : RK_ROSE)) { res_hide_charts(); return; }   /* (checked: the net back) */
    k = hist ? ui_ask(&scr, &base, "Histogram", "A histogram of ...", "Dip|Plunge|Rake") : ui_ask(&scr, &base, "Rose diagram", "A rose of ...", "Strike|Dip direction|Trend");
    if (!k) { light = 1; return; }
    if (hist) s.what = k == 'p' ? HS_PLUNGE : k == 'r' ? HS_RAKE : HS_DIP;
    else { s.what = k == 'd' ? RS_DIPDIR : k == 't' ? RS_TREND : RS_STRIKE; s.bidir = s.what == RS_STRIKE; }
    rose_run(&s, hist);
}

/* Analysis > Kinematic, and "kinematic FACE [PHI [LAT]] [nolimits] [planar|wedge|toppling]": the active dataset's
   planes against a slope face (KIN.H); the analysis kept, one mode drawn */
static kin_spec kspec = { 0, 0, 30L << 16, 20L << 16, 0 };
static int kin_run(const kin_spec *s, int show)
{
    static char text[1400];
    if (stat_kinematic(text, "\n", s, show)) { kspec = *s; table_reset(); show_text("Kinematic analysis", text); return 1; }
    say(text);
    return 0;
}
static int kin_mode(const char *a)
{
    return cl_is(a, "planar") ? KM_PLANAR : cl_is(a, "wedge") ? KM_WEDGE : cl_is(a, "toppling") ? KM_TOPPLE : cl_is(a, "off") ? KM_OFF : -1;
}
static void kin_menu(void)
{
    char face[24] = "", fl[24] = "", t1[16], t2[16];
    kin_spec s = kspec;
    int k, kd;
    s32 a1, a2;
    if (kspec.dip) { fdec(t1, kspec.dd, 16, 0); fdec(t2, kspec.dip, 16, 0); sprintf(face, "%s/%s", t1, t2); }
    if (!ui_input(&scr, &base, "Kinematic analysis", "The slope face, dip direction/dip (135/60):", face, sizeof face - 1)) { light = 1; return; }
    if (!att_parse(face, data_conv, 0, &kd, &a1, &a2) || kd != 0) { say("the slope face: a plane, dip direction/dip (135/60)"); return; }
    s.dd = a1; s.dip = a2;
    fdec(t1, s.phi, 16, 0); fdec(t2, s.lat, 16, 0); sprintf(fl, "%s %s", t1, t2);
    if (!ui_input(&scr, &base, "Kinematic analysis", "Friction angle and lateral limits (30 20):", fl, sizeof fl - 1)) { light = 1; return; }
    {   char *p = fl, *a = cl_word(&p), *b = cl_word(&p);
        if (!a || !st_parse_deg(a, &s.phi) || (b && !st_parse_deg(b, &s.lat))) { say("friction angle and lateral limits: two numbers (30 20)"); return; } }
    k = ui_ask(&scr, &base, "Kinematic analysis", "Draw which on the net?", "Planar|Wedge|Toppling");
    if (!k) { light = 1; return; }
    kin_run(&s, k == 'w' ? KM_WEDGE : k == 't' ? KM_TOPPLE : KM_PLANAR);
}

/* one command line; -1 to quit */
static int command(char *line)
{
    static const char *const GEO[] = { "angle", "meet", "plane", "truedip", "apparent", "rake", "rakeof", "cone3", "points", 0 };
    char *p = line, *w = cl_word(&p), *a, text[2400];
    int r, k;
    msg[0] = 0;
    if (!w) return 0;
    if (cl_is(w, "open")) {
        if (!(a = cl_word(&p))) { say("open FILE"); return 0; }
        if (!in_batch && !keep_changes()) return 0;
        if (data_load(a, -1, msg)) { res_clear(); table_reset(); cur_on = 0; auto_circles(); }   /* (another file: the results were the last one's) */
        return 0;
    }
    if (cl_is(w, "list")) { if (in_batch) list_rows(); else view_table = 1; return 0; }
    if ((r = cl_common(w, &p, msg)) != CL_NO) return 0;  /* add del save net poles circles stats contour eps pdf dxf hpgl */
    if (cl_is(w, "new")) { if (in_batch || keep_changes()) { data_new(); res_clear(); table_reset(); cur_on = 0; say("a new, empty data set"); } return 0; }
    if (cl_is(w, "table")) { view_table = !view_table; return 0; }
    if (cl_is(w, "pcx")) { if (!(a = cl_word(&p))) say("pcx FILE"); else write_pcx(a); return 0; }
    if (cl_is(w, "of")) {
        a = cl_word(&p);
        if (!a || !(cl_is(a, "planes") || cl_is(a, "lines"))) { say("of planes | of lines"); return 0; }
        k = cl_is(a, "lines");
        akind = k; data_refresh();
        if (akind != k) sprintf(msg, "there are no %s", k ? "lines" : "planes");
        return 0;
    }
    if (cl_is(w, "select")) {
        long c;
        char err[100];
        if (!(a = cl_rest(&p))) { say("select all | none | invert | an expression: select dip > 60"); return 0; }
        if (lower_eq(a, "all")) sel_all(); else if (lower_eq(a, "none")) sel_none(); else if (lower_eq(a, "invert")) sel_invert();
        else { if (!sel_expr(a, SEL_SET, &c, err)) { say(err); return 0; } }
        sprintf(msg, "%ld of %ld selected", sel_count(), nrows);
        return 0;
    }
    if (cl_is(w, "undo") || cl_is(w, "redo")) {
        char what[40];
        int u = cl_is(w, "undo");
        if (u ? ed_undo(what) : ed_redo(what)) sprintf(msg, "%s: %s", u ? "undone" : "redone", what);
        else strcpy(msg, u ? "nothing to undo" : "nothing to redo");
        return 0;
    }
    if (cl_is(w, "sets")) {
        a = cl_word(&p);
        if (n < 5) { say("sets need five measurements or more"); return 0; }
        if (!a || cl_is(a, "auto")) { sets_finish('a', 0); return 0; }
        if (cl_is(a, "em") || cl_is(a, "kmeans")) {
            char *b = cl_word(&p);
            k = b ? atoi(b) : 0;
            if (k < 1 || k > 6) { say("sets em N | sets kmeans N, N from 1 to 6"); return 0; }
            sets_finish(cl_is(a, "em") ? 'e' : 'k', k);
            return 0;
        }
        say("sets auto | sets em N | sets kmeans N");
        return 0;
    }
    if (cl_is(w, "compare")) {
        char *c, *b, *v;
        c = cl_word(&p); b = cl_word(&p); v = cl_word(&p);
        if (!c || !b || !v) { say("compare COLUMN A B: compare set 1 2, compare station A B"); return 0; }
        if (stat_compare_groups(c, b, v, text, "\n")) show_text("Compare", text); else say(text);
        return 0;
    }
    if (cl_is(w, "spacing")) {
        char *c, *b, *v;
        dvec sl;
        c = cl_word(&p); b = cl_word(&p); v = cl_word(&p);
        if (!c || !b || !typed_dir(v, 1, &sl, 0, 0)) { say("spacing SETCOL DISTCOL LINE: spacing set distance 0->090"); return 0; }
        if (stat_set_spacing(c, b, &sl, text, "\n")) show_text("Set spacing", text); else say(text);
        return 0;
    }
    if (cl_is(w, "cone")) { stat_cone_overlays(text); say(text); return 0; }
    if (cl_is(w, "kent")) { stat_kent_overlays(text); say(text); return 0; }
    if (cl_is(w, "bingham")) { stat_bingham_overlays(text); say(text); return 0; }
    if (cl_is(w, "fold")) { fold_command(); return 0; }
    if (cl_is(w, "faults")) { stat_faults(text, "\n"); show_text("Faults", text); return 0; }   /* (after fold: f, fo stay fold) */
    if (cl_is(w, "stress")) {                          /* stress [refits] | stress optimise: s1 s2 s3 drawn ("st" stays stats) */
        int nb = 500, meth = 0;
        a = cl_word(&p);
        if (a && cl_is(a, "optimise")) { meth = 1; nb = 0; }
        else if (a) { nb = atoi(a); if (nb < 0 || nb > 5000) { say("stress [N]: N refits (0 to 5000, 500) -- or stress optimise"); return 0; } }
        if (stat_stress(text, "\n", nb, 1, meth)) show_text("Stress", text); else say(text);
        return 1;
    }
    if (cl_is(w, "tendency")) {                        /* tendency [S1 S3 [PF]] | slip | dilation | off ("t" stays table) */
        s32 v1, v3, vp = 0;
        a = cl_word(&p);
        if (a && (cl_is(a, "slip") || cl_is(a, "dilation") || cl_is(a, "off"))) {
            show_tend = cl_is(a, "slip") ? 1 : cl_is(a, "dilation") ? 2 : 0;
            if (show_tend && !fault_have) say("no stress held yet: \"stress\" on a dataset of faults first");
            else if (show_tend == 1 && !fault_mags) say("the slip tendency needs magnitudes: tendency S1 S3 [PF]");
            return 1;
        }
        if (a) {
            char *b = cl_word(&p), *c = cl_word(&p);
            if (!b || !st_parse_deg(a, &v1) || !st_parse_deg(b, &v3) || (c && !st_parse_deg(c, &vp)) || v1 <= v3 || v3 < 0 || vp < 0) {
                say("tendency S1 S3 [PF]: s1 above s3 -- or tendency slip|dilation|off");
                return 0;
            }
            fault_s1mag = v1; fault_s3mag = v3; fault_pf = vp; fault_mags = 1;
        }
        if (stat_tendency(text, "\n")) show_text("Tendency", text); else say(text);
        return 1;
    }
    if (lower_eq(w, "results")) {                      /* (the whole word: "result" and its abbreviations are one result) results: every one, numbered -- its name, its dataset, shown, stale */
        int i;
        char *o = text;
        if (!nres) { say("no results yet"); return 0; }
        for (i = 0; i < nres; i++)
            o += sprintf(o, "%2d  %-30s %s%s%s\n", i + 1, results[i].name, results[i].kind == RK_TEXT ? "" : results[i].shown ? "shown" : "hidden",
                         res_stale(i) ? "  (stale: the data changed)" : "", results[i].notes ? "  [notes]" : "");
        show_text("Results", text);
        return 0;
    }
    if (cl_is(w, "result")) {                          /* result N show | hide | remove | notes TEXT */
        int i;
        a = cl_word(&p);
        i = a ? atoi(a) - 1 : -1;
        a = cl_word(&p);
        if (i < 0 || i >= nres || !a) { say("result N show|hide|remove|notes TEXT (\"results\" numbers them)"); return 0; }
        if (cl_is(a, "show")) { if (!results[i].pay) say("an account only: nothing to draw"); else res_show_only(i); }
        else if (cl_is(a, "hide")) results[i].shown = 0;
        else if (cl_is(a, "remove")) res_remove(i);
        else if (cl_is(a, "notes")) { while (*p == ' ') p++; res_notes(i, p); }
        else { say("result N show|hide|remove|notes TEXT"); return 0; }
        return 1;
    }
    if (cl_is(w, "kinematic")) {                       /* kinematic FACE [PHI [LAT]] [nolimits] [MODE] | kinematic MODE | off */
        kin_spec s = kspec;
        int lk = res_latest(RK_KIN), show = lk >= 0 && results[lk].mode ? results[lk].mode : KM_PLANAR, kd, m, nums = 0;
        s32 a1, a2, v;
        static const char *const use = "kinematic FACE [PHI [LAT]] [nolimits] [planar|wedge|toppling|off]";
        a = cl_word(&p);
        if (!a) { say(use); return 0; }
        if ((m = kin_mode(a)) >= 0) {                  /* the mode drawn, the analysis kept */
            if (lk < 0) { say("no analysis yet: kinematic FACE first (kinematic 135/60)"); return 0; }
            results[lk].mode = m;                      /* (the latest slope's mode: drawn, or not) */
            if (m) res_show_only(lk); else results[lk].shown = 0;
            return 1;
        }
        if (!att_parse(a, data_conv, 0, &kd, &a1, &a2) || kd != 0) { say(use); return 0; }
        s.dd = a1; s.dip = a2; s.nolim = 0;
        while ((a = cl_word(&p)) != 0) {
            if ((m = kin_mode(a)) > 0) show = m;
            else if (cl_is(a, "nolimits")) s.nolim = 1;
            else if (nums < 2 && st_parse_deg(a, &v)) { if (nums++) s.lat = v; else s.phi = v; }
            else { say(use); return 0; }
        }
        return kin_run(&s, show);
    }
    if (cl_is(w, "uncertainty")) {                     /* uncertainty AZ DIP [DRAWS] [clouds|all|none] | off */
        unc_spec s = uspec;
        int clouds = 1, nums = 0;
        s32 v;
        static const char *const uuse = "uncertainty AZ DIP [DRAWS] [clouds|all|none] -- or off";
        while ((a = cl_word(&p)) != 0) {
            if (cl_is(a, "off")) { int lu = res_latest(RK_UNC); if (lu >= 0) results[lu].shown = 0; return 1; }
            if (cl_is(a, "clouds")) clouds = 1;
            else if (cl_is(a, "all")) clouds = 2;
            else if (cl_is(a, "none")) clouds = 0;
            else if (nums < 2 && st_parse_deg(a, &v)) { if (nums++) s.sdip = v; else s.saz = v; }
            else if (nums == 2 && atoi(a) > 0) { s.draws = atoi(a); nums++; }
            else { say(uuse); return 0; }
        }
        if (nums == 1) { say(uuse); return 0; }
        return unc_go(&s, clouds);
    }
    if (cl_is(w, "rose") || cl_is(w, "histogram")) {   /* rose [strike|dipdir|trend] [W [OFF]] [both|one] [area|length] [weighted]
                                                          [smooth H] | histogram [dip|plunge|rake] [W] | ... off */
        int hist = cl_is(w, "histogram"), nums = 0;
        rose_spec s = hist ? hspec : rspec;
        s32 v;
        static const char *const ruse = "rose [strike|dipdir|trend] [W [OFF]] [both|one] [area|length] [weighted] [smooth H] [FILL]";
        static const char *const huse = "histogram [dip|plunge|rake] [W] [solid|hatched|outline] | off";
        while ((a = cl_word(&p)) != 0) {
            if (cl_is(a, "off")) { if (res_chart() >= 0 && results[res_chart()].kind == (hist ? RK_HIST : RK_ROSE)) res_hide_charts(); return 1; }
            if (!hist && cl_is(a, "strike")) { s.what = RS_STRIKE; s.bidir = 1; }
            else if (!hist && cl_is(a, "dipdir")) { s.what = RS_DIPDIR; s.bidir = 0; }
            else if (!hist && cl_is(a, "trend")) { s.what = RS_TREND; s.bidir = 0; }
            else if (!hist && cl_is(a, "both")) s.bidir = 1;
            else if (!hist && cl_is(a, "one")) s.bidir = 0;
            else if (!hist && cl_is(a, "area")) s.area = 1;
            else if (!hist && cl_is(a, "length")) s.area = 0;
            else if (!hist && cl_is(a, "weighted")) s.weighted = 1;
            else if (!hist && cl_is(a, "smooth")) { if (!(a = cl_word(&p)) || !st_parse_deg(a, &s.kernel) || s.kernel <= 0) { say(ruse); return 0; } }
            else if (cl_is(a, "solid")) s.fill = RF_SOLID;
            else if (cl_is(a, "hatched")) s.fill = RF_HATCHED;
            else if (cl_is(a, "outline")) s.fill = RF_OUTLINE;
            else if (hist && cl_is(a, "dip")) s.what = HS_DIP;
            else if (hist && cl_is(a, "plunge")) s.what = HS_PLUNGE;
            else if (hist && cl_is(a, "rake")) s.what = HS_RAKE;
            else if (nums < (hist ? 1 : 2) && st_parse_deg(a, &v)) { if (nums++) s.offset = v; else s.width = v; }
            else { say(hist ? huse : ruse); return 0; }
        }
        return rose_run(&s, hist);
    }
    if (cl_is(w, "phases")) {                          /* phases [K]: several stresses, the faults sorted into them ("p" stays poles) */
        int want = 0;
        a = cl_word(&p);
        if (a) { want = atoi(a); if (want < 1 || want > MAXPH) { say("phases [K]: K stresses, 1 to 4 (none: as many as hold)"); return 0; } }
        if (stat_phases(text, "\n", want, 1)) { table_reset(); show_text("Phases", text); } else say(text);
        return 1;
    }
    if (cl_is(w, "mohr")) {                            /* mohr on | off: the stress held's Mohr diagram in the net's place */
        a = cl_word(&p);
        if (a && cl_is(a, "on")) { show_mohr = 1; res_hide_charts(); } else if (a && cl_is(a, "off")) show_mohr = 0; else { say("mohr on | off: the Mohr diagram of the stress held"); return 0; }
        if (show_mohr && !fault_have) say("no stress held: \"stress\" on a dataset of faults first");
        return 1;
    }
    if (cl_is(w, "slip") || cl_is(w, "pt")) {          /* a fault dataset's arrows, its P and T axes: on | off */
        int bit = cl_is(w, "slip") ? 1 : 2;
        a = cl_word(&p);
        if (a && cl_is(a, "on")) show_faults |= bit; else if (a && cl_is(a, "off")) show_faults &= ~bit;
        else { say(bit == 1 ? "slip on | off: the faults' slip arrows" : "pt on | off: the faults' P and T axes"); return 0; }
        return 1;
    }
    if (cl_is(w, "report")) {                          /* report | report save FILE (FILE.RTF: RTF; else text) */
        a = cl_word(&p);
        if (a && cl_is(a, "save")) {
            char *f = cl_word(&p), *dot;
            if (!f) { say("report save FILE: everything computed, with the methods and their references"); return 0; }
            dot = strrchr(f, '.');
            report_write(f, dot && lower_eq(dot, ".rtf"), PRODUCT ", " ENGINE, msg);
            return 0;
        }
        report(text); show_text("Report", text); return 0;
    }
    if (cl_is(w, "rotate")) {
        rot_spec R;
        char *b;
        memset(&R, 0, sizeof R);
        a = cl_word(&p); b = cl_word(&p);
        if (!nrows) { say("nothing to rotate"); return 0; }
        if (a && cl_is(a, "axis")) {
            char *c = cl_word(&p);
            R.mode = ROT_AXIS;
            if (!typed_dir(b, 1, &R.axis, 0, 0) || !c || !st_parse_deg(c, &R.angle)) { say("rotate axis LINE ANGLE: rotate axis 30->045 60"); return 0; }
        } else if (a && cl_is(a, "untilt")) {
            dvec v;
            R.mode = ROT_UNTILT;
            if (!typed_dir(b, 0, &v, &R.dd, &R.dip)) { say("rotate untilt PLANE: rotate untilt 090/30"); return 0; }
        } else if (a && cl_is(a, "level")) {
            R.mode = ROT_LEVEL;
            if (!typed_dir(b, 1, &R.axis, 0, 0)) { say("rotate level LINE: rotate level 20->090"); return 0; }
        } else if (a && cl_is(a, "north")) {
            R.mode = ROT_DECL;
            if (!b || !st_parse_deg(b, &R.angle)) { say("rotate north DECLINATION (east +): rotate north -21.5"); return 0; }
        } else { say("rotate axis LINE ANGLE | untilt PLANE | level LINE | north DECLINATION"); return 0; }
        rotate_finish(&R);
        return 0;
    }
    if (cl_is(w, "weights")) {
        a = cl_word(&p);
        if (!a) { say("weights terzaghi LINE [CAP] | weights COLUMN | weights none"); return 0; }
        if (cl_is(a, "none")) { stat_weight_by("", text); say(text); return 0; }
        if (cl_is(a, "terzaghi")) {
            char *b = cl_word(&p), *c = cl_word(&p);
            dvec v;
            s32 cap = FIX(10);
            if (!typed_dir(b, 1, &v, 0, 0)) { say("weights terzaghi LINE [CAP]: the scanline or hole, 90->000"); return 0; }
            if (c && (!st_parse_deg(c, &cap) || cap < FIX(1))) { say("a cap of 1 or more"); return 0; }
            stat_terzaghi_column(&v, cap, text); say(text);
            return 0;
        }
        stat_weight_by(a, text); say(text);
        return 0;
    }
    if (cl_is(w, "core")) {
        oc_spec sp;
        int dir;
        if (!core_cols(&sp)) return 0;
        dir = sp.src == OC_COLS;                     /* (the log's own columns, unless a direction is typed) */
        sp.ref = OC_BOTTOM;
        while ((a = cl_word(&p)) != 0) {
            if (cl_is(a, "top")) sp.ref = OC_TOP;
            else if (cl_is(a, "bottom")) sp.ref = OC_BOTTOM;
            else if (cl_is(a, "lines")) sp.lines = 1;
            else if (cl_is(a, "planes")) sp.lines = 0;
            else if (!core_dir(&sp, a)) return 0;
            else dir = 1;
        }
        if (sp.lines && sp.gamma < 0) { say("lines need a gamma column"); return 0; }
        if (!dir) { say("core: the hole's direction? core 225/60, or core SURVEY.CSV"); return 0; }
        core_make(&sp);
        return 0;
    }
    if (cl_is(w, "blind")) {
        char *b;
        a = cl_word(&p); b = cl_word(&p);
        if (!a || !b) { say("blind AZIMUTH/PLUNGE ALPHA: blind 000/60 15"); return 0; }
        blind_finish(a, b);
        return 0;
    }
    for (k = 0; GEO[k] && !cl_is(w, GEO[k]); k++) ;
    if (GEO[k]) {                                    /* the calculator: GEOTOOL's inputs, typed after the verb */
        static char in[3][48];
        const char *ip[3];
        int op = k ? k + 1 : 1, i, nin;              /* GEOTOOL's order; angle: between planes, or (arrows typed) lines */
        for (i = 0; i < 3; i++) { in[i][0] = 0; ip[i] = in[i]; }
        nin = GEOTOOL[op].in[2] ? 3 : 2;
        for (i = 0; i < nin; i++) {
            char *b = cl_word(&p), *c;
            if (!b) { sprintf(msg, "%s needs %d: %s ...", GEO[k], nin, GEOTOOL[op].in[0]); return 0; }
            strncpy(in[i], b, sizeof in[i] - 1); in[i][sizeof in[i] - 1] = 0;
            for (c = in[i]; *c; c++) if (*c == ',' && k == 8) *c = ' ';   /* (a point: east,north,height) */
        }
        if (k == 0 && strstr(in[0], "->")) op = 0;
        geo_finish(op, ip);
        return 0;
    }
    if (cl_is(w, "clear")) { ov_clear(); have_fold = 0; say("the constructions wiped"); return 0; }
    if (cl_is(w, "screen")) {
        a = cl_word(&p);
        if (!a || !(cl_is(a, "x") || cl_is(a, "12"))) { say("screen x (320x240) | screen 12 (640x480)"); return 0; }
        vmode = cl_is(a, "x") ? VM_X : VM_12;
        if (!in_batch && !screen(vmode)) return -1;
        return 0;
    }
    if (cl_is(w, "run")) {
        if (!(a = cl_word(&p))) { say("run SCRIPT"); return 0; }
        k = run_script(a);
        if (in_batch) msg[0] = 0;                        /* (its lines have said their piece already) */
        return k;
    }
    if (cl_is(w, "help") || !strcmp(w, "?")) { show_text("Commands", CMDHELP); return 0; }
    if (cl_is(w, "quit") || cl_is(w, "exit")) return in_batch || keep_changes() ? -1 : 0;
    sprintf(msg, "%.20s? -- help lists the commands", w);
    return 0;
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
    case CMD_SLIP: show_faults ^= 1; break;
    case CMD_PTAX: show_faults ^= 2; break;
    case CMD_MOHR: show_mohr = !show_mohr; if (show_mohr) res_hide_charts(); if (show_mohr && !fault_have) say("no stress held: \"stress\" on a dataset of faults first"); break;
    case CMD_OFPLANES: case CMD_OFLINES:
        akind = cmd == CMD_OFLINES;
        data_refresh();
        if (akind != (cmd == CMD_OFLINES)) sprintf(msg, "there are no %s", cmd == CMD_OFLINES ? "lines" : "planes");
        break;
    case CMD_CORE: core_command(); break;
    case CMD_FOLD: fold_command(); break;
    case CMD_BLIND: blind_command(); break;
    case CMD_ROTATE: rotate_command(); break;
    case CMD_CLEAROV: ov_clear(); have_fold = 0; say("the constructions wiped"); break;
    case CMD_WEIGHTS: weights_command(); break;
    case CMD_CONE: { char t[120]; stat_cone_overlays(t); say(t); break; }
    case CMD_KENT: { char t[120]; stat_kent_overlays(t); say(t); break; }
    case CMD_BINGHAM: { char t[120]; stat_bingham_overlays(t); say(t); break; }
    case CMD_SETS: sets_command(); break;
    case CMD_G0: case CMD_G1: case CMD_G2: case CMD_G3: case CMD_G4: case CMD_G5: case CMD_G6: case CMD_G7: case CMD_G8: case CMD_G9:
        geo_command(cmd - CMD_G0); break;
    case CMD_REPORT: report(text); show_text("Report", text); light = 1; break;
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
        report_write(f, dot && lower_eq(dot, ".rtf"), PRODUCT ", " ENGINE, msg);
        light = 1;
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
    const char *file = 0, *pcx = 0, *xfile = 0, *script = 0;
    int xfmt = 0;
    char text[2400];
    scr.px = base.px = 0;
    for (i = 1; i < argc; i++)                           /* a batch run reads no STARSTER.CFG: its picture is the same every time */
        if (lower_eq(argv[i], "/batch") || lower_eq(argv[i], "-batch") || lower_eq(argv[i], "/pcx") || lower_eq(argv[i], "-pcx")
            || lower_eq(argv[i], "/eps") || lower_eq(argv[i], "/pdf") || lower_eq(argv[i], "/dxf") || lower_eq(argv[i], "/hpgl")) batch = 1;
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
            else if (lower_eq(a, "nologo")) nologo = 1;
            else if (lower_eq(a, "pcx") && i + 1 < argc) pcx = argv[++i];
            else if (lower_eq(a, "run") && i + 1 < argc) script = argv[++i];
            else if ((lower_eq(a, "eps") || lower_eq(a, "pdf") || lower_eq(a, "dxf") || lower_eq(a, "hpgl")) && i + 1 < argc) {
                xfmt = lower_eq(a, "eps") ? EXP_EPS : lower_eq(a, "pdf") ? EXP_PDF : lower_eq(a, "dxf") ? EXP_DXF : EXP_HPGL;
                xfile = argv[++i];
            }
            else if (lower_eq(a, "?") || lower_eq(a, "h")) {
                printf("%s  %s\nSTARSTER [file] [/X | /12] [/P | /L] [/WULFF] [/KAMB | /PCT] [/PCX out.pcx] [/EPS | /PDF | /DXF | /HPGL out] [/RUN script] [/BATCH] [/NOLOGO]\n", PRODUCT, ENGINE);
                return 0;
            } else { printf("STARSTER: unknown switch %s (STARSTER /? for help)\n", argv[i]); return 1; }
        } else file = a;
    }
    if (file && !data_load(file, want, msg)) { printf("STARSTER: %s\n", msg); return 1; }
    if (!file) data_new();
    auto_circles();
    if (batch) {                                         /* the report, and the picture if asked */
        in_batch = 1;
        if (script) run_script(script);                 /* (a script says what to print: report, list ...) */
        else { report(text); fputs(text, stdout); }
        if (pcx) {
            if (!write_pcx(pcx)) { printf("STARSTER: %s\n", msg); return 1; }
            printf("%s\n", msg);
        }
        if (xfile) {                                     /* the figure for a journal, a CAD drawing or a plotter */
            const char *b = file ? strrchr(file, '\\') : 0;
            b = b ? b + 1 : (file ? file : "untitled");
            if (!net_export(xfile, xfmt, b, msg)) { printf("STARSTER: %s\n", msg); return 1; }
            printf("%s\n", msg);
        }
        return 0;
    }
    if (!screen(vmode)) { vga_mode(VM_TEXT); printf("STARSTER: no VGA, or no memory\n"); return 1; }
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
