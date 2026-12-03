/*
 * COMMAND.C -- the command language's richer half: the verbs STAR30 (1993) spoke past STAR19's (CMDLINE.C), moved
 * here when STAR93 took a console (2007 -- the workspace's), so both programs read a line the same way and the
 * same tests hold them to it. A program lends its few differences through CMDH (COMMAND.H): where an account is
 * shown, what the data replaced means to its table, its own verbs (asked at three places, so that "any beginning
 * of a verb" means what it always meant: STAR30's tie-breaks are the language's).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "data.h"
#include "net.h"
#include "edit.h"
#include "select.h"
#include "ocdata.h"
#include "doc.h"
#include "geom.h"
#include "geotool.h"
#include "entry.h"
#include "layerops.h"
#include "statdata.h"
#include "fault.h"
#include "export.h"
#include "cmdline.h"
#include "report.h"
#include "mdrtf.h"
#include "result.h"
#include "fileio.h"
#include "gcs.h"
#include "kin.h"
#include "rose.h"
#include "unc.h"
#include "command.h"

cmd_host cmdh;
#define msg (cmdh.msg)
#define rspec rose_spec_of[0]
#define hspec rose_spec_of[1]

void cmd_say(const char *s) { strncpy(msg, s, cmdh.msgsz - 1); msg[cmdh.msgsz - 1] = 0; }
int cmd_failed = 0;
void cmd_no(const char *s) { cmd_say(s); cmd_failed = 1; }   /* refused: said why (a script stops there) */

/* ---- the figures, numbered: 1 the net; then each chart (a rose, a histogram) as made; then the Mohr diagram, if a
   stress is held. Figure n -> what net_figure draws for it (NET.H's fig_kind, fig_res) and its name; 0: no such ---- */
int cmd_figure(int n, int *kind, int *ri, char *name) { return report_figure(n, kind, ri, name); }   /* (REPORT.C's: the report places them) */
/* eps|pdf|dxf|hpgl|wmf FILE figure N: that figure, drawn for the file alone (what is shown is left as it was); 1 if the
   line was one of these (said or refused), 0 if not (CMDLINE.C's export takes it: the figure shown) */
static int export_figure(const char *w, char *p)
{
    char *q = p, *file = cl_word(&q), *f = cl_word(&q), *a = cl_word(&q), name[48];
    int fmt, n, k, ri, ok, ok0 = fig_kind, or0 = fig_res;
    if (!file || !f || !cl_is(f, "figure")) return 0;
    fmt = cl_is(w, "eps") ? EXP_EPS : (cl_is(w, "pdfa") && strlen(w) == 4) ? EXP_PDFA : cl_is(w, "pdf") ? EXP_PDF : cl_is(w, "dxf") ? EXP_DXF : cl_is(w, "wmf") ? EXP_WMF : EXP_HPGL;
    n = a ? atoi(a) : 0;
    if (!cmd_figure(n, &k, &ri, name)) { sprintf(msg, "no figure %.6s: \"figures\" numbers them", a ? a : ""); return 1; }
    fig_kind = k; fig_res = ri;
    ok = net_export(file, fmt, cl_base(), msg);
    fig_kind = ok0; fig_res = or0;
    if (ok) { char t[140]; sprintf(t, "%.40s is in %.80s", name, file); cmd_say(t); }   /* (the export's own says "the net") */
    return 1;
}

/* png FILE [figure N] [W H]: a picture, by the edition's own writer -- `write(file, w, h)`, w and h 0 for its own size --
   with figure N drawn meanwhile (none named: what is shown; and left as it was). No type given: .png added.
   A size only where `sized` (STAR93's bitmap, any size; STAR30's picture is its screen's). 0 always (said or refused) */
int cmd_png(char *p, int (*write)(const char *file, int w, int h), int sized)
{
    char *q = p, *file = cl_word(&q), *a, f[200], name[48], *dot;
    int n, k = 1, ri = -1, w = 0, h = 0, given = 0, ok, ok0 = fig_kind, or0 = fig_res;
    if (!file) { cmd_no(sized ? "png FILE [figure N] [WIDTH HEIGHT]" : "png FILE [figure N]"); return 0; }
    strncpy(f, file, sizeof f - 5); f[sizeof f - 5] = 0;
    dot = strrchr(f, '.');
    if (!dot || strchr(dot, '\\') || strchr(dot, '/')) strcat(f, ".png");
    strcpy(name, "the picture");
    if ((a = cl_word(&q)) != 0 && cl_is(a, "figure")) {
        char *num = cl_word(&q);
        n = num ? atoi(num) : 0;
        given = 1;
        if (!cmd_figure(n, &k, &ri, name)) { sprintf(msg, "no figure %.6s: \"figures\" numbers them", num ? num : ""); cmd_failed = 1; return 0; }
        a = cl_word(&q);
    }
    if (a) {                                             /* WIDTH HEIGHT, in pixels */
        char *b = cl_word(&q);
        if (!sized) { cmd_no("the picture is the screen's here: 640 by 480 (screen 12) or 320 by 240 (screen x)"); return 0; }
        w = atoi(a); h = b ? atoi(b) : 0;
        if (w < 16 || h < 16 || w > 10000 || h > 10000) { cmd_no("png FILE [figure N] [WIDTH HEIGHT]: each 16 to 10000 pixels"); return 0; }
    }
    if (given) { fig_kind = k; fig_res = ri; }
    msg[0] = 0;
    ok = write(f, w, h);
    fig_kind = ok0; fig_res = or0;
    if (ok) { char t[140]; sprintf(t, "%.40s is in %.80s", name, f); cmd_say(t); }
    else { if (!msg[0]) sprintf(msg, "couldn't write %.80s", f); cmd_failed = 1; }
    return 0;
}

/* ---- the report: the analysis in words (the batch run prints it; Analysis > Report shows it) ---- */
void cmd_report(char *out)
{
    out += sprintf(out, "%s\n%s\n\n", cmdh.product, cmdh.engine);
    stat_report(out, "\n");                          /* (the core's, as STAR93's) */
}

static int col_like(const char *const *names)
{
    int c;
    for (; *names; names++) for (c = 0; c < ncols; c++) if (lower_eq(cols[c].name, *names)) return c;
    return -1;
}
int cmd_core_cols(oc_spec *sp)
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
int cmd_core_dir(oc_spec *sp, const char *in)
{
    char m2[160];
    int n1;
    s32 a, b;
    if ((n1 = st_parse_deg(in, &a)) != 0 && (in[n1] == '/' || in[n1] == ' ') && st_parse_deg(in + n1 + 1, &b)) { sp->src = OC_CONST; sp->azi = a; sp->plunge = b; }
    else if (!st_parse_deg(in, &a) && strchr(in, '/') == 0) {   /* (a name: the survey) */
        if (!sv_load(in, m2)) { strncpy(msg, m2, cmdh.msgsz - 1); msg[cmdh.msgsz - 1] = 0; return 0; }
        if (sp->hole < 0 || sp->depth < 0) { strcpy(msg, "a survey needs the log's hole and depth columns"); return 0; }
        sp->src = OC_SURVEY;
    } else { sp->src = OC_CONST; sp->azi = 0; sp->plunge = a; }   /* (one number: a vertical hole's plunge) */
    return 1;
}
void cmd_core_make(oc_spec *sp)
{
    char m2[160];
    if (oc_to_layer(sp, "core", m2) > 0) { cmdh.replaced(); cl_auto_circles(); }
    strncpy(msg, m2, cmdh.msgsz - 1); msg[cmdh.msgsz - 1] = 0;
}
void cmd_geo(int op, const char *const ip[3])
{
    const char *want;
    overlay ov[4];
    int nov, badk, k;
    char t[200];
    if (!geotool_run(op, ip, data_conv, t, ov, &nov, &badk, &want)) { sprintf(t, "%s type %s", GEOTOOL[op].in[badk], want); cmd_no(t); return; }
    for (k = 0; k < nov; k++) ov_add(ov[k].kind, &ov[k].d, ov[k].half, ov[k].col, ov[k].dash, ov[k].label);
    cmd_say(t);
}
dvec cmd_fold_axis;
int cmd_have_fold;
void cmd_fold(void)
{
    dvec *p;
    long i, k = 0, sel = 0;
    geo_fold F;
    char t[800], a[16], b[16], c[16], s1[12], s2[12], cone[40];
    for (i = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i]) && (rows[i].flags & ROW_SEL)) sel++;
    if (!(p = (dvec *)malloc((size_t)(nrows ? nrows : 1) * sizeof *p))) { cmd_no("no memory"); return; }
    for (i = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i]) && (!sel || (rows[i].flags & ROW_SEL))) p[k++] = rows[i].d;
    if (k < 3) {                                       /* no planes enough: lines, read as fold axes -> the hinge surface */
        dvec hs;
        s32 sp;
        for (k = 0, i = 0; i < nrows; i++) if (rows[i].kind == 1 && data_valid(&rows[i]) && (!sel || (rows[i].flags & ROW_SEL))) p[k++] = rows[i].d;
        if (!geo_hinge_surface(p, k, &hs, &sp)) { free(p); cmd_no("a fold needs three planes or more (or three fold axes, for the hinge surface)"); return; }
        free(p);
        ov_add(OV_PLANE, &hs, 0, C_AXIS, 0, "");
        fatt(a, &hs, 1); fval(s1, sp);
        sprintf(t, "From %ld fold axes\n\nThe hinge surface  %s\nAxes off it        %s deg rms", k, a, s1);
        cmdh.text("Hinge surface", t);
        return;
    }
    if (!geo_fold_of(p, k, &F)) { free(p); cmd_no("a fold needs three planes or more (the selected ones, when some are)"); return; }
    stat_axis_cone(p, k, cone);                          /* (Bingham's, about the poles' S3: drawn) */
    free(p);
    cmd_fold_axis = F.axis; cmd_have_fold = 1;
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
    cmdh.text("Fold", t);
}

void cmd_blind(const char *h, const char *al)
{
    char t[120];
    s32 az, pl, a;
    int n1;
    if (!(n1 = st_parse_deg(h, &az)) || (h[n1] != '/' && h[n1] != ' ') || !st_parse_deg(h + n1 + 1, &pl) || pl < -FIX(90) || pl > FIX(90)) { cmd_no("type the hole as azimuth/plunge: 000/60"); return; }
    if (!st_parse_deg(al, &a) || a <= 0 || a >= FIX(90)) { cmd_no("alpha: between 0 and 90"); return; }
    sprintf(t, "a hole %.20s's blind zone (alpha below %.8s): %ld of %ld planes plot in it", h, al, ov_blind(deg_norm(az), pl, a), nplanes);
    cmd_say(t);
}
void cmd_sets(int how, int want)
{
    char out[1400];
    int k = stat_find_sets(how == 'k', how == 'a' ? 0 : want, out, "\n");
    if (k < 0) { cmd_no(out); return; }
    cmdh.text("Sets", out);                          /* (then the net redrawn: the means are on it) */
    cmd_say(k ? "the sets are in the column \"set\"; their means are drawn" : "no sets found");
}
void cmd_rotate(rot_spec *R)
{
    char t[160];
    if (rot_to_layer(R, "turned", t) > 0) { cmdh.replaced(); cl_auto_circles(); }
    cmd_say(t);
}
/* a direction typed: a line (line 1) or a plane, as att_parse reads them; 1 understood */
int cmd_typed_dir(const char *t, int line, dvec *v, s32 *a1, s32 *a2)
{
    int k;
    s32 b1, b2;
    if (!t || !att_parse(t, data_conv, line, &k, &b1, &b2) || k != line) return 0;
    if (k) st_line(b1, b2, v); else st_pole(b1, b2, v);
    if (a1) { *a1 = b1; *a2 = b2; }
    return 1;
}

unc_spec cmd_uspec = { 2L << 16, 3L << 16, 300 };
int cmd_unc(const unc_spec *s, int clouds)
{
    static char text[1600];
    if (stat_uncertainty(text, "\n", s, clouds)) { cmd_uspec = *s; cmdh.text("Uncertainty", text); return 1; }
    cmd_no(text);
    return 0;
}
int cmd_rose(const rose_spec *s, int hist)
{
    static char text[1700];
    if (stat_rose(text, "\n", s, hist)) { cmdh.text(hist ? "Histogram" : "Rose diagram", text); return 1; }
    cmd_no(text);
    return 0;
}
kin_spec cmd_kspec = { 0, 0, 30L << 16, 20L << 16, 30L << 16, 0 };
int cmd_kin(const kin_spec *s, int show)
{
    static char text[1400];
    if (stat_kinematic(text, "\n", s, show)) { cmd_kspec = *s; cmdh.columns(); cmdh.text("Kinematic analysis", text); return 1; }
    cmd_no(text);                                        /* (refused: a script stops, a pipe says error) */
    return 0;
}
int cmd_kin_mode(const char *a)
{
    return cl_is(a, "planar") ? KM_PLANAR : cl_is(a, "wedge") ? KM_WEDGE : cl_is(a, "toppling") ? KM_TOPPLE : cl_is(a, "off") ? KM_OFF : -1;
}
/* one command line; -1 to quit */
int cmd_run(char *line)
{
    static const char *const GEO[] = { "angle", "meet", "plane", "truedip", "apparent", "rake", "rakeof", "cone3", "points", 0 };
    char *p = line, *w = cl_word(&p), *a, text[2400];
    int r, k;
    msg[0] = 0; cmd_failed = 0; cl_refused = 0;
    if (!w) return 0;
    if ((r = cmdh.verb(0, w, &p)) != CMD_NOT) return r;   /* (the program's own, first: open list) */
    if ((cl_is(w, "eps") || cl_is(w, "pdf") || cl_is(w, "pdfa") || cl_is(w, "dxf") || cl_is(w, "hpgl") || cl_is(w, "wmf")) && export_figure(w, p)) return 0;   /* (... FILE figure N) */
    if ((r = cl_common(w, &p, msg)) != CL_NO) return 0;  /* add del save net poles circles stats contour eps pdf dxf hpgl */
    if ((r = cmdh.verb(1, w, &p)) != CMD_NOT) return r;   /* (after the shared verbs: new table pcx) */
    if (cl_is(w, "of")) {
        a = cl_word(&p);
        if (!a || !(cl_is(a, "planes") || cl_is(a, "lines"))) { cmd_no("of planes | of lines"); return 0; }
        k = cl_is(a, "lines");
        akind = k; data_refresh();
        if (akind != k) sprintf(msg, "there are no %s", k ? "lines" : "planes");
        return 0;
    }
    if (cl_is(w, "select")) {
        long c;
        char err[100];
        if (!(a = cl_rest(&p))) { cmd_no("select all | none | invert | an expression: select dip > 60"); return 0; }
        if (lower_eq(a, "all")) sel_all(); else if (lower_eq(a, "none")) sel_none(); else if (lower_eq(a, "invert")) sel_invert();
        else { if (!sel_expr(a, SEL_SET, &c, err)) { cmd_no(err); return 0; } }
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
        if (n < 5) { cmd_no("sets need five measurements or more"); return 0; }
        if (!a || cl_is(a, "auto")) { cmd_sets('a', 0); return 0; }
        if (cl_is(a, "em") || cl_is(a, "kmeans")) {
            char *b = cl_word(&p);
            k = b ? atoi(b) : 0;
            if (k < 1 || k > 6) { cmd_no("sets em N | sets kmeans N, N from 1 to 6"); return 0; }
            cmd_sets(cl_is(a, "em") ? 'e' : 'k', k);
            return 0;
        }
        cmd_no("sets auto | sets em N | sets kmeans N");
        return 0;
    }
    if (cl_is(w, "compare")) {
        char *c, *b, *v;
        c = cl_word(&p); b = cl_word(&p); v = cl_word(&p);
        if (!c || !b || !v) { cmd_no("compare COLUMN A B: compare set 1 2, compare station A B"); return 0; }
        if (stat_compare_groups(c, b, v, text, "\n")) cmdh.text("Compare", text); else cmd_no(text);
        return 0;
    }
    if (cl_is(w, "spacing")) {
        char *c, *b, *v;
        dvec sl;
        c = cl_word(&p); b = cl_word(&p); v = cl_word(&p);
        if (!c || !b || !cmd_typed_dir(v, 1, &sl, 0, 0)) { cmd_no("spacing SETCOL DISTCOL LINE: spacing set distance 0->090"); return 0; }
        if (stat_set_spacing(c, b, &sl, text, "\n")) cmdh.text("Set spacing", text); else cmd_no(text);
        return 0;
    }
    if (cl_is(w, "cone")) { stat_cone_overlays(text); cmd_say(text); return 0; }
    if (cl_is(w, "kent")) { stat_kent_overlays(text); cmd_say(text); return 0; }
    if (cl_is(w, "bingham")) { stat_bingham_overlays(text); cmd_say(text); return 0; }
    if (cl_is(w, "fold")) { cmd_fold(); return 0; }
    if (cl_is(w, "faults")) { stat_faults(text, "\n"); cmdh.text("Faults", text); return 0; }   /* (after fold: f, fo stay fold) */
    if (cl_is(w, "figures")) {                         /* the figures, numbered (for eps FILE figure N): "fi" after faults */
        int n, kk, ri;
        char name[48], *o = text;
        for (n = 1; cmd_figure(n, &kk, &ri, name); n++)
            o += sprintf(o, "%2d  %s%s\n", n, name, kk == 1 ? (nlayers > 1 ? " (the layers shown)" : "") : kk == 2 && results[ri].shown ? "  (shown)" : "");
        cmdh.text("Figures", text);
        return 0;
    }
    if (cl_is(w, "stress")) {                          /* stress [refits] | stress optimise: s1 s2 s3 drawn ("st" stays stats) */
        int nb = 500, meth = 0;
        a = cl_word(&p);
        if (a && cl_is(a, "optimise")) { meth = 1; nb = 0; }
        else if (a) { nb = atoi(a); if (nb < 0 || nb > 5000) { cmd_no("stress [N]: N refits (0 to 5000, 500) -- or stress optimise"); return 0; } }
        if (stat_stress(text, "\n", nb, 1, meth)) cmdh.text("Stress", text); else cmd_no(text);
        return 1;
    }
    if (cl_is(w, "tendency")) {                        /* tendency [S1 S3 [PF]] | slip | dilation | off ("t" stays table) */
        s32 v1, v3, vp = 0;
        a = cl_word(&p);
        if (a && (cl_is(a, "slip") || cl_is(a, "dilation") || cl_is(a, "off"))) {
            show_tend = cl_is(a, "slip") ? 1 : cl_is(a, "dilation") ? 2 : 0;
            if (show_tend && !fault_have) cmd_no("no stress held yet: \"stress\" on a dataset of faults first");
            else if (show_tend == 1 && !fault_mags) cmd_no("the slip tendency needs magnitudes: tendency S1 S3 [PF]");
            return 1;
        }
        if (a) {
            char *b = cl_word(&p), *c = cl_word(&p);
            if (!b || !st_parse_deg(a, &v1) || !st_parse_deg(b, &v3) || (c && !st_parse_deg(c, &vp)) || v1 <= v3 || v3 < 0 || vp < 0) {
                cmd_no("tendency S1 S3 [PF]: s1 above s3 -- or tendency slip|dilation|off");
                return 0;
            }
            fault_s1mag = v1; fault_s3mag = v3; fault_pf = vp; fault_mags = 1;
        }
        if (stat_tendency(text, "\n")) cmdh.text("Tendency", text); else cmd_no(text);
        return 1;
    }
    if (lower_eq(w, "results")) {                      /* (the whole word: "result" and its abbreviations are one result) results: every one, numbered -- its name, its dataset, shown, stale */
        int i;
        char *o = text;
        if (!nres) { cmd_no("no results yet"); return 0; }
        for (i = 0; i < nres; i++)
            o += sprintf(o, "%2d  %-30s %s%s%s%s\n", i + 1, results[i].name, results[i].kind == RK_TEXT ? "" : results[i].shown ? "shown" : "hidden",
                         res_stale(i) ? "  (stale: the data changed)" : "", results[i].notes ? "  [notes]" : "", results[i].omit ? "  [not in the report]" : "");
        cmdh.text("Results", text);
        return 0;
    }
    if (cl_is(w, "result")) {                          /* result N show | hide | remove | notes TEXT */
        int i;
        a = cl_word(&p);
        i = a ? atoi(a) - 1 : -1;
        a = cl_word(&p);
        if (i < 0 || i >= nres || !a) { cmd_no("result N show|hide|remove|report on|off|notes TEXT (\"results\" numbers them)"); return 0; }
        if (cl_is(a, "show")) { if (!results[i].pay) cmd_no("an account only: nothing to draw"); else res_show_only(i); }
        else if (cl_is(a, "report")) {               /* (in the report written, or left out of it) */
            int on = 1;
            char *b = cl_word(&p);
            if (!b || !cl_onoff(b, &on, 0)) { cmd_no("result N report on|off: in the report, or left out of it"); return 0; }
            results[i].omit = !on; changed = 1;
            return 0;
        }
        else if (cl_is(a, "hide")) results[i].shown = 0;
        else if (cl_is(a, "remove")) res_remove(i);
        else if (cl_is(a, "notes")) { while (*p == ' ') p++; res_notes(i, p); }
        else { cmd_no("result N show|hide|remove|report on|off|notes TEXT"); return 0; }
        return 1;
    }
    if (cl_is(w, "kinematic")) {                       /* kinematic FACE [PHI [LAT [TLAT]]] [nolimits] [MODE] | kinematic MODE | off */
        kin_spec s = cmd_kspec;
        int lk = res_latest(RK_KIN), show = lk >= 0 && results[lk].mode ? results[lk].mode : KM_PLANAR, kd, m, nums = 0;
        s32 a1, a2, v;
        static const char *const use = "kinematic FACE [PHI [LAT [TLAT]]] [nolimits] [planar|wedge|toppling|off]";
        a = cl_word(&p);
        if (!a) { cmd_no(use); return 0; }
        if ((m = cmd_kin_mode(a)) >= 0) {                  /* the mode drawn, the analysis kept */
            if (lk < 0) { cmd_no("no analysis yet: kinematic FACE first (kinematic 135/60)"); return 0; }
            results[lk].mode = m;                      /* (the latest slope's mode: drawn, or not) */
            if (m) res_show_only(lk); else results[lk].shown = 0;
            return 1;
        }
        if (!att_parse(a, data_conv, 0, &kd, &a1, &a2) || kd != 0) { cmd_no(use); return 0; }
        s.dd = a1; s.dip = a2; s.nolim = 0;
        while ((a = cl_word(&p)) != 0) {
            if ((m = cmd_kin_mode(a)) > 0) show = m;
            else if (cl_is(a, "nolimits")) s.nolim = 1;
            else if (nums < 3 && st_parse_deg(a, &v)) { if (nums == 2) s.tlat = v; else if (nums) s.lat = v; else s.phi = v; nums++; }   /* (TLAT: toppling's, 30) */
            else { cmd_no(use); return 0; }
        }
        return cmd_kin(&s, show);
    }
    if (cl_is(w, "uncertainty")) {                     /* uncertainty AZ DIP [DRAWS] [clouds|all|none] | off */
        unc_spec s = cmd_uspec;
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
            else { cmd_no(uuse); return 0; }
        }
        if (nums == 1) { cmd_no(uuse); return 0; }
        return cmd_unc(&s, clouds);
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
            else if (!hist && cl_is(a, "smooth")) { if (!(a = cl_word(&p)) || !st_parse_deg(a, &s.kernel) || s.kernel <= 0) { cmd_no(ruse); return 0; } }
            else if (cl_is(a, "solid")) s.fill = RF_SOLID;
            else if (cl_is(a, "hatched")) s.fill = RF_HATCHED;
            else if (cl_is(a, "outline")) s.fill = RF_OUTLINE;
            else if (hist && cl_is(a, "dip")) s.what = HS_DIP;
            else if (hist && cl_is(a, "plunge")) s.what = HS_PLUNGE;
            else if (hist && cl_is(a, "rake")) s.what = HS_RAKE;
            else if (nums < (hist ? 1 : 2) && st_parse_deg(a, &v)) { if (nums++) s.offset = v; else s.width = v; }
            else { cmd_no(hist ? huse : ruse); return 0; }
        }
        return cmd_rose(&s, hist);
    }
    if (cl_is(w, "phases")) {                          /* phases [K]: several stresses, the faults sorted into them ("p" stays poles) */
        int want = 0;
        a = cl_word(&p);
        if (a) { want = atoi(a); if (want < 1 || want > MAXPH) { cmd_no("phases [K]: K stresses, 1 to 4 (none: as many as hold)"); return 0; } }
        if (stat_phases(text, "\n", want, 1)) { cmdh.columns(); cmdh.text("Phases", text); } else cmd_no(text);
        return 1;
    }
    if (cl_is(w, "mohr")) {                            /* mohr on | off: the stress held's Mohr diagram in the net's place */
        a = cl_word(&p);
        if (a && cl_is(a, "on")) { show_mohr = 1; if (!res_charts_many) res_hide_charts(); } else if (a && cl_is(a, "off")) show_mohr = 0; else { cmd_no("mohr on | off: the Mohr diagram of the stress held"); return 0; }
        if (show_mohr && !fault_have) cmd_no("no stress held: \"stress\" on a dataset of faults first");
        return 1;
    }
    if (cl_is(w, "slip") || cl_is(w, "pt")) {          /* a fault dataset's arrows, its P and T axes: on | off */
        int bit = cl_is(w, "slip") ? 1 : 2;
        a = cl_word(&p);
        if (a && cl_is(a, "on")) show_faults |= bit; else if (a && cl_is(a, "off")) show_faults &= ~bit;
        else { cmd_no(bit == 1 ? "slip on | off: the faults' slip arrows" : "pt on | off: the faults' P and T axes"); return 0; }
        return 1;
    }
    if (cl_is(w, "report")) {                          /* report | report save FILE (FILE.RTF: RTF; else text) */
        a = cl_word(&p);
        if (a && cl_is(a, "save")) {                   /* report save FILE [template T.GCT] */
            char *f = cl_word(&p), *dot, *t = 0, *k;
            if (!f) { cmd_no("report save FILE [template T.GCT]: everything computed, with the methods and their references"); return 0; }
            if ((k = cl_word(&p)) != 0) {
                if (!cl_is(k, "template") || !(t = cl_word(&p))) { cmd_no("report save FILE template T.GCT: the report made by a template of yours"); return 0; }
            }
            {   int i;                                 /* (nothing computed yet but data there: the statistics first, kept as
                                                          report keeps them -- what report would have shown) */
                for (i = 0; i < nres && !results[i].text; i++) ;
                if (i == nres && nplanes + nlines > 0) { cmd_report(text); report_add("Statistics", text); }
            }
            dot = strrchr(f, '.');
            if (!report_write_with(f, dot && lower_eq(dot, ".rtf"), cmdh.who, t ? t : report_tpl[0] ? report_tpl : 0, !cmdh.batch && !gcs_running(), msg)) cmd_failed = 1;
            return 0;
        }
        if (a && cl_is(a, "template")) {               /* report template [T.GCT | default | copy FILE]: what reports are made by */
            char *f = cl_word(&p);
            if (!f) { sprintf(msg, "reports are made by %.80s", report_tpl[0] ? report_tpl : "StarStereo's own template"); return 0; }
            if (lower_eq(f, "copy")) {                 /* StarStereo's own, written out: a start for yours */
                FILE *o;
                if (!(f = cl_word(&p))) { cmd_no("report template copy FILE: StarStereo's own template, written out (a start for yours)"); return 0; }
                if (!(o = file_open(f, "wb"))) { sprintf(msg, "can't write %.80s", f); cmd_failed = 1; return 0; }
                {   const char *q; for (q = REPORT_GCT; *q; q++) { if (*q == '\n') fputc('\r', o); fputc(*q, o); } }
                fclose(o);
                sprintf(msg, "StarStereo's own report template is in %.80s", f);
                return 0;
            }
            if (lower_eq(f, "default")) { report_tpl[0] = 0; strcpy(msg, "reports are made by StarStereo's own template"); return 0; }
            if (!report_tpl_check(f, msg)) { cmd_failed = 1; return 0; }
            strncpy(report_tpl, f, sizeof report_tpl - 1); report_tpl[sizeof report_tpl - 1] = 0;
            sprintf(msg, "reports are made by %.80s from now on", f);
            return 0;
        }
        cmd_report(text); cmdh.text("Statistics", text); return 0;   /* (Analysis > Statistics' name for it) */
    }
    if (cl_is(w, "rtf")) {                             /* rtf IN [OUT]: a Markdown file (a report, notes) as RTF, for a word processor */
        char *in = cl_word(&p), *o = cl_word(&p);
        if (!in) { cmd_no("rtf IN [OUT]: a Markdown file (a saved report, notes) made into RTF, for a word processor"); return 0; }
        md_file_to_rtf(in, o, msg);
        cmd_say(msg);
        return 0;
    }
    if (cl_is(w, "rotate")) {
        rot_spec R;
        char *b;
        memset(&R, 0, sizeof R);
        a = cl_word(&p); b = cl_word(&p);
        if (!nrows) { cmd_no("nothing to rotate"); return 0; }
        if (a && cl_is(a, "axis")) {
            char *c = cl_word(&p);
            R.mode = ROT_AXIS;
            if (!cmd_typed_dir(b, 1, &R.axis, 0, 0) || !c || !st_parse_deg(c, &R.angle)) { cmd_no("rotate axis LINE ANGLE: rotate axis 30->045 60"); return 0; }
        } else if (a && cl_is(a, "untilt")) {
            dvec v;
            R.mode = ROT_UNTILT;
            if (!cmd_typed_dir(b, 0, &v, &R.dd, &R.dip)) { cmd_no("rotate untilt PLANE: rotate untilt 090/30"); return 0; }
        } else if (a && cl_is(a, "level")) {
            R.mode = ROT_LEVEL;
            if (!cmd_typed_dir(b, 1, &R.axis, 0, 0)) { cmd_no("rotate level LINE: rotate level 20->090"); return 0; }
        } else if (a && cl_is(a, "north")) {
            R.mode = ROT_DECL;
            if (!b || !st_parse_deg(b, &R.angle)) { cmd_no("rotate north DECLINATION (east +): rotate north -21.5"); return 0; }
        } else { cmd_no("rotate axis LINE ANGLE | untilt PLANE | level LINE | north DECLINATION"); return 0; }
        cmd_rotate(&R);
        return 0;
    }
    if (cl_is(w, "weights")) {
        a = cl_word(&p);
        if (!a) { cmd_no("weights terzaghi LINE [CAP] | weights COLUMN | weights none"); return 0; }
        if (cl_is(a, "none")) { stat_weight_by("", text); cmd_say(text); return 0; }
        if (cl_is(a, "terzaghi")) {
            char *b = cl_word(&p), *c = cl_word(&p);
            dvec v;
            s32 cap = FIX(10);
            if (!cmd_typed_dir(b, 1, &v, 0, 0)) { cmd_no("weights terzaghi LINE [CAP]: the scanline or hole, 90->000"); return 0; }
            if (c && (!st_parse_deg(c, &cap) || cap < FIX(1))) { cmd_no("a cap of 1 or more"); return 0; }
            stat_terzaghi_column(&v, cap, text); cmd_say(text);
            return 0;
        }
        stat_weight_by(a, text); cmd_say(text);
        return 0;
    }
    if (cl_is(w, "core")) {
        oc_spec sp;
        int dir;
        if (!cmd_core_cols(&sp)) return 0;
        dir = sp.src == OC_COLS;                     /* (the log's own columns, unless a direction is typed) */
        sp.ref = OC_BOTTOM;
        while ((a = cl_word(&p)) != 0) {
            if (cl_is(a, "top")) sp.ref = OC_TOP;
            else if (cl_is(a, "bottom")) sp.ref = OC_BOTTOM;
            else if (cl_is(a, "lines")) sp.lines = 1;
            else if (cl_is(a, "planes")) sp.lines = 0;
            else if (!cmd_core_dir(&sp, a)) return 0;
            else dir = 1;
        }
        if (sp.lines && sp.gamma < 0) { cmd_no("lines need a gamma column"); return 0; }
        if (!dir) { cmd_no("core: the hole's direction? core 225/60, or core SURVEY.CSV"); return 0; }
        cmd_core_make(&sp);
        return 0;
    }
    if (cl_is(w, "blind")) {
        char *b;
        a = cl_word(&p); b = cl_word(&p);
        if (!a || !b) { cmd_no("blind AZIMUTH/PLUNGE ALPHA: blind 000/60 15"); return 0; }
        cmd_blind(a, b);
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
        cmd_geo(op, ip);
        return 0;
    }
    if (cl_is(w, "clear")) { ov_clear(); cmd_have_fold = 0; cmd_say("the constructions wiped"); return 0; }
    if ((r = cmdh.verb(2, w, &p)) != CMD_NOT) return r;   /* (the program's own: STAR30's screen run help quit) */
    sprintf(msg, "%.20s? -- help lists the commands", w);
    cmd_failed = 1;                                      /* (no such command: refused, as any other) */
    return 0;
}

