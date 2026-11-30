/*
 * TOOLS.C -- StarStereo 93's desk tools: the geometry calculator, a dataset
 * rotated into a new layer, a fold read from its pi diagram, a hole's blind
 * zone, and the constructions they leave drawn over the net (the engine's
 * overlays; Plot > Clear the constructions wipes them).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "doc.h"
#include "entry.h"
#include "layerops.h"
#include "geotool.h"
#include "statdata.h"
#include "fault.h"
#include "resource.h"
#include "tools.h"
#include "report.h"
#include "result.h"

#define EndDialog tool_end                               /* (a form ends as a dialog or as a panel: TOOLPAN.C) */

/* ---- what is typed ---- */
static int typed_dir(HWND d, int id, int kind, dvec *v, int *k_out)   /* a plane (its pole) or a line */
{
    char t[48];
    int k;
    s32 a1, a2;
    GetDlgItemText(d, id, t, sizeof t);
    if (!att_parse(t, data_conv, kind, &k, &a1, &a2)) return 0;
    if (k) st_line(a1, a2, v); else st_pole(a1, a2, v);
    if (k_out) *k_out = k;
    return 1;
}
static int typed_deg(HWND d, int id, s32 *v) { char t[32]; GetDlgItemText(d, id, t, sizeof t); return st_parse_deg(t, v) != 0; }
static void bad(HWND d, int id, const char *what)
{
    char t[80];
    sprintf(t, "Type %s there.", what);
    MessageBox(d, t, "Geometry", MB_OK | MB_ICONEXCLAMATION);
    SetFocus(GetDlgItem(d, id));
}

/* ---- the geometry calculator (the engine's geotool) ---- */
static int gop;
static overlay gov[4];
static int ngov;
static void g_labels(HWND d)
{
    SetDlgItemText(d, IDC_GL1, GEOTOOL[gop].in[0]); SetDlgItemText(d, IDC_GL2, GEOTOOL[gop].in[1]);
    SetDlgItemText(d, IDC_GL3, GEOTOOL[gop].in[2] ? GEOTOOL[gop].in[2] : "");
    ShowWindow(GetDlgItem(d, IDC_GE3), GEOTOOL[gop].in[2] ? SW_SHOW : SW_HIDE);
    SetDlgItemText(d, IDC_GRES, "");
    EnableWindow(GetDlgItem(d, IDC_GDRAW), FALSE);
    ngov = 0;
}
static void g_work(HWND d)
{
    static const int ids[3] = { IDC_GE1, IDC_GE2, IDC_GE3 };
    char in[3][96], t[200];
    const char *ip[3], *want;
    int k, badk;
    for (k = 0; k < 3; k++) { GetDlgItemText(d, ids[k], in[k], sizeof in[k]); ip[k] = in[k]; }
    if (!geotool_run(gop, ip, data_conv, t, gov, &ngov, &badk, &want)) { char w[60]; sprintf(w, "%.50s", want); bad(d, ids[badk], w); return; }
    SetDlgItemText(d, IDC_GRES, t);
    EnableWindow(GetDlgItem(d, IDC_GDRAW), ngov > 0);
}
static BOOL CALLBACK GeomDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    int k;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        for (k = 0; k < NGEOTOOL; k++) SendDlgItemMessage(d, IDC_GOP, CB_ADDSTRING, 0, (LPARAM)GEOTOOL[k].name);
        SendDlgItemMessage(d, IDC_GOP, CB_SETCURSEL, (WPARAM)gop, 0);
        g_labels(d);
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_GOP: if (HIWORD(wp) == CBN_SELCHANGE) { gop = (int)SendDlgItemMessage(d, IDC_GOP, CB_GETCURSEL, 0, 0); g_labels(d); } return TRUE;
        case IDOK: g_work(d); return TRUE;
        case IDC_GDRAW: for (k = 0; k < ngov; k++) ov_add(gov[k].kind, &gov[k].d, gov[k].half, gov[k].col, gov[k].dash, gov[k].label); app_refresh(); return TRUE;
        case IDCANCEL: EndDialog(d, 0); return TRUE;
        }
        break;
    }
    return FALSE;
}
void tools_geometry(void) { tool_open(T_GEOM); }

/* ---- the fold ---- */
static dvec fold_axis;
static int have_fold;
void tools_fold(void)
{
    dvec *p;
    long i, k = 0, sel = 0;
    geo_fold F;
    char t[800], a[16], b[16], c[16], s1[12], s2[12], cone[40];
    for (i = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i]) && (rows[i].flags & ROW_SEL)) sel++;
    if (!(p = (dvec *)malloc((size_t)(nrows ? nrows : 1) * sizeof *p))) return;
    for (i = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i]) && (!sel || (rows[i].flags & ROW_SEL))) p[k++] = rows[i].d;
    if (k < 3) {                                       /* no planes enough: lines, read as fold axes -> the hinge surface */
        dvec hs;
        s32 sp;
        for (k = 0, i = 0; i < nrows; i++) if (rows[i].kind == 1 && data_valid(&rows[i]) && (!sel || (rows[i].flags & ROW_SEL))) p[k++] = rows[i].d;
        if (!geo_hinge_surface(p, k, &hs, &sp)) { free(p); app_status("a fold needs three planes or more (or three fold axes, for the hinge surface)"); return; }
        free(p);
        ov_add(OV_PLANE, &hs, 0, C_AXIS, 0, "");
        fatt(a, &hs, 1); fval(s1, sp);
        sprintf(t, "The hinge surface, from %ld fold axes\r\n\r\nPlane:\t%s\r\nAxes off it:\t%s degrees (rms)", k, a, s1);
        app_refresh();
        MessageBox(frame, t, "Hinge Surface", MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (!geo_fold_of(p, k, &F)) { free(p); app_status("a fold needs three planes or more (the selection's, when there is one)"); return; }
    stat_axis_cone(p, k, cone);                                  /* (Bingham's, about the poles' S3: drawn) */
    free(p);
    fold_axis = F.axis; have_fold = 1;
    ov_add(OV_PLANE, &F.axis, 0, C_AXIS, 1, "");                 /* the pi girdle */
    ov_add(OV_PLANE, &F.axial, 0, C_AXIS, 0, "");                /* the axial plane */
    ov_add(OV_LINE, &F.axis, 0, C_AXIS, 0, "fold axis");
    fatt(a, &F.axis, 0); fatt(b, &F.limb[0], 1); fatt(c, &F.limb[1], 1);
    fval(s1, F.spread); fval(s2, F.interlimb);
    sprintf(t, "A fold, from %ld poles (%s)\r\n\r\n"
               "Axis (the pi girdle's pole):\t%s\r\n"
               "Poles off the pi girdle:\t%s degrees (rms)%s\r\n"
               "Limbs:\t%ld and %ld poles: %s and %s\r\n"
               "Interlimb angle:\t%s -- %s\r\n", k, sel ? "the selection" : "every plane", a, s1,
               F.spread < FIX(5) ? ", cylindrical" : F.spread < FIX(10) ? ", near cylindrical" : ", not cylindrical",
               F.nlimb[0], F.nlimb[1], b, c, s2, F.tightness);
    fatt(a, &F.axial, 1);
    sprintf(t + strlen(t), "Axial plane:\t%s -- %s\r\n", a, F.attitude);
    if (cone[0]) sprintf(t + strlen(t), "The axis's 95%% cone:\t%s degrees (Bingham)\r\n", cone);
    strcat(t, "\r\n(Fleuty 1964's names. The interlimb angle takes the poles to lie between the limbs.)");
    app_refresh();
    MessageBox(frame, t, "Fold", MB_OK | MB_ICONINFORMATION);
}

/* ---- the blind zone ---- */
/* ---- a dialog's answer said as the command that does the same (CONSOLE.C: the language learnt by using the menus) ---- */
static void line_typed(char *o, const dvec *v)           /* a line as the language types it: plunge->trend */
{
    char t[16], *sl;
    fatt(t, v, 0);
    if ((sl = strchr(t, '/')) != 0) { *sl = 0; sprintf(o, "%s->%s", sl + 1, t); } else strcpy(o, t);
}

/* a form made a child (the Properties panel's): its colours asked of the panel -- a child dialog's own would be the
   window's white on the newer Windows */
#define FORM_COLORS(d, m, wp, lp) \
    if ((m == WM_CTLCOLORDLG || m == WM_CTLCOLORSTATIC || m == WM_CTLCOLORBTN) && (GetWindowLong(d, GWL_STYLE) & WS_CHILD)) \
        return (BOOL)SendMessage(GetParent(d), m, wp, lp)

static s32 bz_azi, bz_pl = FIX(60), bz_alpha = FIX(15);
static BOOL CALLBACK BlindDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char t[16];
    (void)lp;
    if (m == WM_INITDIALOG) {
        fval(t, bz_azi); SetDlgItemText(d, IDC_BAZI, t); fval(t, bz_pl); SetDlgItemText(d, IDC_BPL, t); fval(t, bz_alpha); SetDlgItemText(d, IDC_BALPHA, t);
        return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(wp) == IDOK) {
        s32 a, p, al;
        if (!typed_deg(d, IDC_BAZI, &a) || !typed_deg(d, IDC_BPL, &p) || p < -FIX(90) || p > FIX(90) || !typed_deg(d, IDC_BALPHA, &al) || al <= 0 || al >= FIX(90)) {
            MessageBox(d, "An azimuth, a plunge (-90 to 90) and an alpha (0 to 90).", "Blind Zone", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
        bz_azi = deg_norm(a); bz_pl = p; bz_alpha = al;
        EndDialog(d, 1); return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
    return FALSE;
}
void tools_blind(void) { tool_open(T_BLIND); }
static void tools_blind_go(void)
{
    char t[120], a[12], b[12], c[12];
    long k;
    k = ov_blind(bz_azi, bz_pl, bz_alpha);
    app_refresh();                                       /* (the zone drawn on the net) */
    fdeg(a, bz_azi, 3); fval(b, bz_pl); fval(c, bz_alpha);
    sprintf(t, "a hole %s/%s's blind zone (alpha below %s): %ld of %ld planes plot in it", a, b, c, k, nplanes);
    app_status(t);
    sprintf(t, "blind %s/%s %s", a, b, c); con_echo(t);
}

/* ---- rotation ---- */
static rot_spec rot = { ROT_UNTILT };
static void r_labels(HWND d)
{
    static const char *const L1[4] = { "Axis (a line):", "Bedding (a plane):", "Fold axis (a line):", "Declination (east +):" };
    static const char *const L2[4] = { "Angle (right-handed):", "", "", "" };
    char t[16];
    SetDlgItemText(d, IDC_RL1, L1[rot.mode]); SetDlgItemText(d, IDC_RL2, L2[rot.mode]);
    ShowWindow(GetDlgItem(d, IDC_RE2), rot.mode == ROT_AXIS ? SW_SHOW : SW_HIDE);
    if (rot.mode == ROT_LEVEL && have_fold) { fatt(t, &fold_axis, 0); SetDlgItemText(d, IDC_RE1, t); }   /* (the fold just read) */
}
static BOOL CALLBACK RotDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    static const int ids[4] = { IDC_RAXIS, IDC_RUNTILT, IDC_RLEVEL, IDC_RDECL };
    int k;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        CheckRadioButton(d, IDC_RAXIS, IDC_RDECL, ids[rot.mode]);
        r_labels(d);
        return TRUE;
    case WM_COMMAND:
        for (k = 0; k < 4; k++) if (LOWORD(wp) == ids[k] && HIWORD(wp) == BN_CLICKED) { rot.mode = k; SetDlgItemText(d, IDC_RE1, ""); r_labels(d); return TRUE; }
        if (LOWORD(wp) == IDOK) {
            dvec v;
            s32 x;
            switch (rot.mode) {
            case ROT_AXIS:
                if (!typed_dir(d, IDC_RE1, 1, &v, 0)) { bad(d, IDC_RE1, "an axis (30->045)"); return TRUE; }
                if (!typed_deg(d, IDC_RE2, &x)) { bad(d, IDC_RE2, "an angle"); return TRUE; }
                rot.axis = v; rot.angle = x; break;
            case ROT_UNTILT: {
                int kk;
                if (!typed_dir(d, IDC_RE1, 0, &v, &kk) || kk) { bad(d, IDC_RE1, "the bedding (090/30)"); return TRUE; }
                st_to_plane(&v, &rot.dd, &rot.dip); break;
            }
            case ROT_LEVEL:
                if (!typed_dir(d, IDC_RE1, 1, &v, 0)) { bad(d, IDC_RE1, "the fold axis (20->090)"); return TRUE; }
                rot.axis = v; break;
            default:
                if (!typed_deg(d, IDC_RE1, &x) || x < -FIX(180) || x > FIX(180)) { bad(d, IDC_RE1, "a declination (-21.5, or 12)"); return TRUE; }
                rot.angle = x; break;
            }
            EndDialog(d, 1); return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
void tools_rotate(void) { tool_open(T_ROT); }
static void tools_rotate_go(void)
{
    char name[40], t[160];
    if (active < 0 || !nrows) { app_status("nothing to rotate: open some data first"); return; }
    sprintf(name, "%.20s (%s)", ds_name[active], rot.mode == ROT_UNTILT ? "untilted" : rot.mode == ROT_LEVEL ? "levelled" : rot.mode == ROT_DECL ? "true north" : "turned");
    rot_to_layer(&rot, name, t);
    app_refresh();                                       /* (the new layer in the tree and on the net) */
    app_status(t);
    {   char e[60], a[20], b[16];
        if (rot.mode == ROT_AXIS) { line_typed(a, &rot.axis); fval(b, rot.angle); sprintf(e, "rotate axis %s %s", a, b); }
        else if (rot.mode == ROT_UNTILT) { fdeg(a, rot.dd, 3); fval(b, rot.dip); sprintf(e, "rotate untilt %s/%s", a, b); }
        else if (rot.mode == ROT_LEVEL) { line_typed(a, &rot.axis); sprintf(e, "rotate level %s", a); }
        else { fval(b, rot.angle); sprintf(e, "rotate north %s", b); }
        con_echo(e); }
}

/* ---- weights ---- */
static char wline[24] = "90->000", wcap[12] = "10", wmsg[160];
static BOOL CALLBACK WeightsDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    int c, k;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        SendDlgItemMessage(d, IDC_WCOL, CB_ADDSTRING, 0, (LPARAM)"(nothing: unweighted)");
        for (c = k = 0; c < ncols; c++) if (cols[c].type == CT_NUM) {
            SendDlgItemMessage(d, IDC_WCOL, CB_ADDSTRING, 0, (LPARAM)cols[c].name);
            k++;
            if (c == data_wcol) SendDlgItemMessage(d, IDC_WCOL, CB_SETCURSEL, (WPARAM)k, 0);
        }
        if (data_wcol < 0) SendDlgItemMessage(d, IDC_WCOL, CB_SETCURSEL, 0, 0);
        SetDlgItemText(d, IDC_WLINE, wline); SetDlgItemText(d, IDC_WCAP, wcap);
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_WTERZ: {
            dvec v;
            s32 cap;
            int kk;
            if (!typed_dir(d, IDC_WLINE, 1, &v, &kk) || !kk) { bad(d, IDC_WLINE, "the scanline or hole as a line (90, or 60->045)"); return TRUE; }
            if (!typed_deg(d, IDC_WCAP, &cap) || cap < FIX(1)) { bad(d, IDC_WCAP, "a cap of 1 or more"); return TRUE; }
            GetDlgItemText(d, IDC_WLINE, wline, sizeof wline); GetDlgItemText(d, IDC_WCAP, wcap, sizeof wcap);
            stat_terzaghi_column(&v, cap, wmsg);
            EndDialog(d, 2); return TRUE;
        }
        case IDOK: {
            char name[CNAME];
            k = (int)SendDlgItemMessage(d, IDC_WCOL, CB_GETCURSEL, 0, 0);
            if (k <= 0) name[0] = 0; else SendDlgItemMessage(d, IDC_WCOL, CB_GETLBTEXT, (WPARAM)k, (LPARAM)name);
            stat_weight_by(name, wmsg);
            EndDialog(d, 1); return TRUE;
        }
        case IDCANCEL: EndDialog(d, 0); return TRUE;
        }
        break;
    }
    return FALSE;
}
void tools_weights(void) { tool_open(T_WEIGHTS); }
static void tools_weights_go(void)                       /* (the form weighs; this says how) */
{
    if (active < 0 || !nrows) { app_status("no data to weigh"); return; }
    app_status(wmsg);
    app_refresh();
}
void tools_cone(void) { char t[120]; stat_cone_overlays(t); app_status(t); }
void tools_kent(void) { char t[120]; stat_kent_overlays(t); app_status(t); }
void tools_bingham(void) { char t[120]; stat_bingham_overlays(t); app_status(t); }
void tools_faults(void) { static char out[1200]; stat_faults(out, "\r\n"); tools_text("Faults", out); }
/* ---- uncertainty (UNC.H) ---- */
static unc_spec uspec = { 2L << 16, 3L << 16, 300 };
static int uclouds = 1;
static BOOL CALLBACK UncDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char t[24];
    s32 v1, v2;
    int dr;
    FORM_COLORS(d, m, wp, lp);
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        fval(t, uspec.saz); SetDlgItemText(d, IDC_UAZ, t);
        fval(t, uspec.sdip); SetDlgItemText(d, IDC_UDIP, t);
        sprintf(t, "%d", uspec.draws); SetDlgItemText(d, IDC_UDR, t);
        CheckRadioButton(d, IDC_U0, IDC_U2, IDC_U0 + uclouds);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            GetDlgItemText(d, IDC_UAZ, t, sizeof t); if (!st_parse_deg(t, &v1)) v1 = -1;
            GetDlgItemText(d, IDC_UDIP, t, sizeof t); if (!st_parse_deg(t, &v2)) v2 = -1;
            GetDlgItemText(d, IDC_UDR, t, sizeof t); dr = atoi(t);
            if (v1 < 0 || v2 < 0 || v1 > FIX(45) || v2 > FIX(45) || dr < 2 || dr > UNC_MAXD) {
                MessageBox(d, "The errors: 0 to 45 degrees; the draws: 2 to 500.", "Uncertainty", MB_OK | MB_ICONEXCLAMATION);
                return TRUE;
            }
            uspec.saz = v1; uspec.sdip = v2; uspec.draws = dr;
            uclouds = IsDlgButtonChecked(d, IDC_U1) == BST_CHECKED ? 1 : IsDlgButtonChecked(d, IDC_U2) == BST_CHECKED ? 2 : 0;
            if (GetWindowLong(d, GWL_STYLE) & WS_CHILD) { props_apply(); return TRUE; }   /* (the Properties panel's) */
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
    }
    return FALSE;
}
void tools_uncertainty(void) { if (app_dialog(IDD_UNC, (DLGPROC)UncDlg) == 1) tools_unc_go(); }
void tools_unc_go(void)
{
    static char out[1600];
    {   char e[80], a[16], b[16];
        fval(a, uspec.saz); fval(b, uspec.sdip);
        sprintf(e, "uncertainty %s %s %d %s", a, b, uspec.draws, uclouds == 2 ? "all" : uclouds ? "clouds" : "none");
        con_echo(e); }
    app_status("Drawing the readings again, many times...");
    if (!stat_uncertainty(out, "\r\n", &uspec, uclouds)) { app_status(out); return; }
    {   char t[80];
        const unc_result *U = (const unc_result *)results[res_made].pay;
        sprintf(t, "%d draws of %ld readings: the answers' spread in the report", U->draws, U->n);
        app_status(t); }                                 /* (the "drawing..." message replaced: it's done) */
    app_refresh();
    tools_text("Uncertainty", out);
}

/* ---- a rose diagram, a histogram (ROSE.H) ---- */
static rose_spec rspec, hspec;                           /* (the dialogs' working copies: of rose_spec_of) */
static BOOL CALLBACK RoseDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char t[24];
    s32 v;
    FORM_COLORS(d, m, wp, lp);
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        CheckRadioButton(d, IDC_R0, IDC_R2, IDC_R0 + rspec.what);
        fval(t, rspec.width); SetDlgItemText(d, IDC_RW, t);
        fval(t, rspec.offset); SetDlgItemText(d, IDC_RO, t);
        fval(t, rspec.kernel); SetDlgItemText(d, IDC_RSM, t);
        CheckDlgButton(d, IDC_RBI, rspec.bidir ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(d, IDC_RAR, rspec.area ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(d, IDC_RWT, rspec.weighted ? BST_CHECKED : BST_UNCHECKED);
        CheckRadioButton(d, IDC_RF0, IDC_RF2, IDC_RF0 + rspec.fill);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDC_R0 || LOWORD(wp) == IDC_R1 || LOWORD(wp) == IDC_R2) {   /* (a strike is an axis: both ways; the others one) */
            CheckDlgButton(d, IDC_RBI, LOWORD(wp) == IDC_R0 ? BST_CHECKED : BST_UNCHECKED);
            return TRUE;
        }
        if (LOWORD(wp) == IDOK) {
            rose_spec s = rspec;
            s.what = IsDlgButtonChecked(d, IDC_R1) == BST_CHECKED ? RS_DIPDIR : IsDlgButtonChecked(d, IDC_R2) == BST_CHECKED ? RS_TREND : RS_STRIKE;
            GetDlgItemText(d, IDC_RW, t, sizeof t); if (!st_parse_deg(t, &v) || v < FIX(1)) { MessageBox(d, "The bins: whole degrees, dividing 360 (10).", "Rose Diagram", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            s.width = v;
            GetDlgItemText(d, IDC_RO, t, sizeof t); s.offset = t[0] && st_parse_deg(t, &v) ? v : 0;
            GetDlgItemText(d, IDC_RSM, t, sizeof t); s.kernel = t[0] && st_parse_deg(t, &v) && v > 0 ? v : 0;
            s.bidir = IsDlgButtonChecked(d, IDC_RBI) == BST_CHECKED;
            s.area = IsDlgButtonChecked(d, IDC_RAR) == BST_CHECKED;
            s.weighted = IsDlgButtonChecked(d, IDC_RWT) == BST_CHECKED;
            s.fill = IsDlgButtonChecked(d, IDC_RF1) == BST_CHECKED ? RF_HATCHED : IsDlgButtonChecked(d, IDC_RF2) == BST_CHECKED ? RF_OUTLINE : RF_SOLID;
            rspec = s;
            if (GetWindowLong(d, GWL_STYLE) & WS_CHILD) { props_apply(); return TRUE; }
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
    }
    return FALSE;
}
static BOOL CALLBACK HistDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char t[24];
    s32 v;
    FORM_COLORS(d, m, wp, lp);
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        CheckRadioButton(d, IDC_H0, IDC_H2, IDC_H0 + hspec.what);
        fval(t, hspec.width); SetDlgItemText(d, IDC_HW, t);
        CheckRadioButton(d, IDC_HF0, IDC_HF2, IDC_HF0 + hspec.fill);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            hspec.what = IsDlgButtonChecked(d, IDC_H1) == BST_CHECKED ? HS_PLUNGE : IsDlgButtonChecked(d, IDC_H2) == BST_CHECKED ? HS_RAKE : HS_DIP;
            GetDlgItemText(d, IDC_HW, t, sizeof t);
            if (!st_parse_deg(t, &v) || v < FIX(1)) { MessageBox(d, "The bins: whole degrees (10).", "Histogram", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            hspec.width = v;
            hspec.fill = IsDlgButtonChecked(d, IDC_HF1) == BST_CHECKED ? RF_HATCHED : IsDlgButtonChecked(d, IDC_HF2) == BST_CHECKED ? RF_OUTLINE : RF_SOLID;
            if (GetWindowLong(d, GWL_STYLE) & WS_CHILD) { props_apply(); return TRUE; }
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
    }
    return FALSE;
}
void tools_rose(int hist)
{
    rspec = rose_spec_of[0]; hspec = rose_spec_of[1];
    if (app_dialog(hist ? IDD_HIST : IDD_ROSE, hist ? (DLGPROC)HistDlg : (DLGPROC)RoseDlg) == 1) tools_rose_go(hist);
}
void tools_rose_go(int hist)
{
    static char out[1800];
    {   char e[120], a[16], b[16], k[16];
        static const char *const F[3] = { "solid", "hatched", "outline" };
        const rose_spec *S = hist ? &hspec : &rspec;
        fval(a, S->width); fval(b, S->offset);
        if (hist) sprintf(e, "histogram %s %s %s", S->what == HS_PLUNGE ? "plunge" : S->what == HS_RAKE ? "rake" : "dip", a, F[S->fill % 3]);
        else {
            sprintf(e, "rose %s %s %s %s %s", S->what == RS_DIPDIR ? "dipdir" : S->what == RS_TREND ? "trend" : "strike", a, b, S->bidir ? "both" : "one", S->area ? "area" : "length");
            if (S->weighted) strcat(e, " weighted");
            if (S->kernel > 0) { fval(k, S->kernel); sprintf(e + strlen(e), " smooth %s", k); }
            sprintf(e + strlen(e), " %s", F[S->fill % 3]);
        }
        con_echo(e); }
    if (!stat_rose(out, "\r\n", hist ? &hspec : &rspec, hist)) { app_status(out); return; }
    app_refresh();
    tools_text(hist ? "Histogram" : "Rose Diagram", out);
}

/* ---- kinematic analysis of a slope (KIN.H) ---- */
static kin_spec kspec = { 0, 0, 30L << 16, 20L << 16, 30L << 16, 0 };
static int kmode = KM_PLANAR;
static BOOL CALLBACK KinDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char t[32];
    int kd;
    s32 a1, a2;
    FORM_COLORS(d, m, wp, lp);
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        if (kspec.dip) { char a[16], b[16]; fdec(a, kspec.dd, 16, 0); fdec(b, kspec.dip, 16, 0); sprintf(t, "%s/%s", a, b); SetDlgItemText(d, IDC_KFACE, t); }
        fval(t, kspec.phi); SetDlgItemText(d, IDC_KPHI, t);
        fval(t, kspec.lat); SetDlgItemText(d, IDC_KLAT, t);
        fval(t, kspec.tlat > 0 ? kspec.tlat : 30L << 16); SetDlgItemText(d, IDC_KTLAT, t);
        CheckDlgButton(d, IDC_KNOLIM, kspec.nolim ? BST_CHECKED : BST_UNCHECKED);
        CheckRadioButton(d, IDC_K0, IDC_K3, IDC_K0 + kmode);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            kin_spec s = kspec;
            GetDlgItemText(d, IDC_KFACE, t, sizeof t);
            if (!att_parse(t, data_conv, 0, &kd, &a1, &a2) || kd != 0) {
                MessageBox(d, "The slope face: a plane, as dip direction/dip (135/60).", "Kinematic Analysis", MB_OK | MB_ICONEXCLAMATION);
                return TRUE;
            }
            s.dd = a1; s.dip = a2;
            GetDlgItemText(d, IDC_KPHI, t, sizeof t);
            if (!st_parse_deg(t, &s.phi)) { MessageBox(d, "The friction angle: degrees (30).", "Kinematic Analysis", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            GetDlgItemText(d, IDC_KLAT, t, sizeof t);
            if (!st_parse_deg(t, &s.lat)) { MessageBox(d, "The lateral limits: degrees either side (20).", "Kinematic Analysis", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            GetDlgItemText(d, IDC_KTLAT, t, sizeof t);
            if (!st_parse_deg(t, &s.tlat)) { MessageBox(d, "Flexural toppling's lateral limits: degrees either side (30).", "Kinematic Analysis", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            s.nolim = IsDlgButtonChecked(d, IDC_KNOLIM) == BST_CHECKED;
            kmode = IsDlgButtonChecked(d, IDC_K1) == BST_CHECKED ? KM_PLANAR : IsDlgButtonChecked(d, IDC_K2) == BST_CHECKED ? KM_WEDGE :
                    IsDlgButtonChecked(d, IDC_K3) == BST_CHECKED ? KM_TOPPLE : KM_OFF;
            kspec = s;
            if (GetWindowLong(d, GWL_STYLE) & WS_CHILD) { props_apply(); return TRUE; }
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
    }
    return FALSE;
}
void tools_kinematic(void) { if (app_dialog(IDD_KIN, (DLGPROC)KinDlg) == 1) tools_kin_go(); }
void tools_kin_go(void)
{
    static char out[1400];
    {   char e[100], a[16], b[16], c[16], d[16], g[16];
        fdeg(a, kspec.dd, 3); fval(b, kspec.dip); fval(c, kspec.phi); fval(d, kspec.lat); fval(g, kspec.tlat > 0 ? kspec.tlat : 30L << 16);
        sprintf(e, "kinematic %s/%s %s %s %s%s %s", a, b, c, d, g, kspec.nolim ? " nolimits" : "",
                kmode == KM_WEDGE ? "wedge" : kmode == KM_TOPPLE ? "toppling" : kmode == KM_OFF ? "off" : "planar");
        con_echo(e); }
    if (!stat_kinematic(out, "\r\n", &kspec, kmode)) { app_status(out); return; }
    app_refresh();                                       /* (the zones beneath the data; the new column in the table) */
    tools_text("Kinematic analysis", out);
}

/* ---- several stresses ---- */
void tools_phases(void)
{
    static char out[1600];
    if (!stat_phases(out, "\r\n", 0, 1)) { app_status(out); return; }
    app_refresh();                                       /* (the new column in the table; each stress's axes on the net) */
    tools_text("Phases", out);
}

/* ---- slip and dilation tendency ---- */
static BOOL CALLBACK TendDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char t[24];
    s32 v1, v3, vp;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        if (fault_mags) {
            fval(t, fault_s1mag); SetDlgItemText(d, IDC_S1MAG, t);
            fval(t, fault_s3mag); SetDlgItemText(d, IDC_S3MAG, t);
            fval(t, fault_pf); SetDlgItemText(d, IDC_PF, t);
        } else SetDlgItemText(d, IDC_PF, "0");
        CheckRadioButton(d, IDC_T0, IDC_T2, IDC_T0 + show_tend);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            int has1, has3;
            GetDlgItemText(d, IDC_S1MAG, t, sizeof t); has1 = t[0] && st_parse_deg(t, &v1);
            GetDlgItemText(d, IDC_S3MAG, t, sizeof t); has3 = t[0] && st_parse_deg(t, &v3);
            GetDlgItemText(d, IDC_PF, t, sizeof t); if (!t[0] || !st_parse_deg(t, &vp)) vp = 0;
            if (has1 || has3) {
                if (!has1 || !has3 || v1 <= v3 || v3 < 0 || vp < 0) {
                    MessageBox(d, "s1 and s3 both, s1 the larger (and the pore pressure not below 0) -- or both empty, for the dilation tendency alone.", "Tendency", MB_OK | MB_ICONEXCLAMATION);
                    return TRUE;
                }
                fault_s1mag = v1; fault_s3mag = v3; fault_pf = vp; fault_mags = 1;
            } else fault_mags = 0;
            show_tend = IsDlgButtonChecked(d, IDC_T1) == BST_CHECKED ? 1 : IsDlgButtonChecked(d, IDC_T2) == BST_CHECKED ? 2 : 0;
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
    }
    return FALSE;
}
void tools_tendency(void)
{
    if (!fault_have) { app_status("No stress held: Analysis > Stress inversion on a dataset of faults first"); return; }
    tool_open(T_TEND);
}
static void tools_tendency_go(void)
{
    static char out[2400];
    if (!fault_have) { app_status("No stress held: Analysis > Stress inversion on a dataset of faults first"); return; }
    {   char e[80], a[16], b[16], c[16];
        if (fault_mags) { fval(a, fault_s1mag); fval(b, fault_s3mag); fval(c, fault_pf); sprintf(e, "tendency %s %s %s", a, b, c); con_echo(e); }
        sprintf(e, "tendency %s", show_tend == 1 ? "slip" : show_tend == 2 ? "dilation" : "off"); con_echo(e); }
    app_refresh();                                       /* (the contours, beneath the data) */
    if (stat_tendency(out, "\r\n")) tools_text("Tendency", out); else app_status(out);
}
void tools_stress(int method)
{
    static char out[2400];
    if (!stat_stress(out, "\r\n", 500, 1, method)) { app_status(out); return; }
    app_refresh();                                       /* (s1 s2 s3 and their cones on the net) */
    tools_text("Stress", out);
}

void tools_clear(void) { ov_clear(); have_fold = 0; app_status("the constructions wiped"); }

/* ---- a page of text ---- */
static const char *tx_title, *tx_text;
static BOOL CALLBACK TextDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        SetWindowText(d, tx_title);
        SendDlgItemMessage(d, IDC_TEXT, WM_SETFONT, (WPARAM)GetStockObject(ANSI_FIXED_FONT), 0);
        {   /* 80 columns of the fixed font, whatever font the dialog itself got (its units follow that one): the
               reports are written to 78. Wider if need be, never narrower; the OK button kept in the middle */
            HWND e = GetDlgItem(d, IDC_TEXT), ok = GetDlgItem(d, IDOK);
            HDC dc = GetDC(e);
            HFONT of = (HFONT)SelectObject(dc, GetStockObject(ANSI_FIXED_FONT));
            TEXTMETRIC tm;
            RECT er, dr, br;
            int want, more;
            GetTextMetrics(dc, &tm);
            SelectObject(dc, of); ReleaseDC(e, dc);
            want = 80 * tm.tmAveCharWidth + GetSystemMetrics(SM_CXVSCROLL) + 2 * GetSystemMetrics(SM_CXEDGE) + 8;
            GetWindowRect(e, &er); GetWindowRect(d, &dr); GetWindowRect(ok, &br);
            more = want - (er.right - er.left);
            if (more > 0) {
                POINT pe, pb;                            /* (the controls' places in the dialog, taken BEFORE it moves) */
                pe.x = er.left; pe.y = er.top; ScreenToClient(d, &pe);
                pb.x = br.left; pb.y = br.top; ScreenToClient(d, &pb);
                MoveWindow(d, dr.left - more / 2, dr.top, dr.right - dr.left + more, dr.bottom - dr.top, FALSE);
                MoveWindow(e, pe.x, pe.y, er.right - er.left + more, er.bottom - er.top, FALSE);
                MoveWindow(ok, pb.x + more / 2, pb.y, br.right - br.left, br.bottom - br.top, FALSE);
            }
        }
        SetDlgItemText(d, IDC_TEXT, tx_text);
        SetFocus(GetDlgItem(d, IDOK));
        return FALSE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) { EndDialog(d, 1); return TRUE; }
        break;
    }
    return FALSE;
}
void tools_text(const char *title, const char *text)
{
    int i;
    report_add(title, text);                             /* (everything shown, kept: a result -- RESULT.H) */
    for (i = nres - 1; i >= 0; i--) if (results[i].text && !strcmp(results[i].text, text)) {
        app_refresh();
        if (!results[i].pay) text_open(i);               /* (the account is all it is: its tab) */
        else { char t[120]; sprintf(t, "%.60s: its account is a double-click on its row in the layers", results[i].name); app_status(t); }
        return;
    }
    tx_title = title; tx_text = text;
    app_dialog(IDD_TEXT, (DLGPROC)TextDlg);
}

/* ---- sets ---- */
static int set_method = 0, set_k = 3, set_split = 0;
static BOOL CALLBACK SetsDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char t[16];
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        CheckRadioButton(d, IDC_SEM, IDC_SKM, IDC_SEM + set_method);
        sprintf(t, "%d", set_k); SetDlgItemText(d, IDC_SK, t);
        CheckDlgButton(d, IDC_SSPLIT, set_split ? BST_CHECKED : BST_UNCHECKED);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            int k;
            set_method = IsDlgButtonChecked(d, IDC_SKM) == BST_CHECKED ? 2 : IsDlgButtonChecked(d, IDC_SEMK) == BST_CHECKED ? 1 : 0;
            GetDlgItemText(d, IDC_SK, t, sizeof t);
            k = atoi(t);
            if (set_method && (k < 1 || k > 6)) { bad(d, IDC_SK, "from 1 to 6 sets"); return TRUE; }
            if (set_method) set_k = k;
            set_split = IsDlgButtonChecked(d, IDC_SSPLIT) == BST_CHECKED;
            EndDialog(d, 1); return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
void tools_sets(void) { tool_open(T_SETS); }
static void tools_sets_go(void)
{
    char out[1400], msg[160], title[64];
    int k;
    if (active < 0 || n < 5) { app_status("sets need five measurements or more"); return; }
    {   char e[40];
        if (set_method) sprintf(e, "sets %s %d", set_method == 2 ? "kmeans" : "em", set_k); else strcpy(e, "sets auto");
        con_echo(e); }
    k = stat_find_sets(set_method == 2, set_method ? set_k : 0, out, "\r\n");
    strcpy(title, "Sets");                               /* (the name the console gives it: one name, whichever way it came) */
    if (k < 0) { app_status(out); return; }
    if (k > 0 && set_split && stat_split_by("set", msg) > 0) app_status(msg);
    else app_status(k ? "the sets are in the column \"set\"; their means are drawn" : "no sets found");
    app_refresh();
    tools_text(title, out);
}

/* ---- a layer per value ---- */
static char split_col[CNAME];
static BOOL CALLBACK SplitDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    int c, k;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        for (c = k = 0; c < ncols; c++) {
            SendDlgItemMessage(d, IDC_SPCOL, CB_ADDSTRING, 0, (LPARAM)cols[c].name);
            if (lower_eq(cols[c].name, "set")) k = c;
        }
        SendDlgItemMessage(d, IDC_SPCOL, CB_SETCURSEL, (WPARAM)k, 0);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            k = (int)SendDlgItemMessage(d, IDC_SPCOL, CB_GETCURSEL, 0, 0);
            if (k < 0) { EndDialog(d, 0); return TRUE; }
            SendDlgItemMessage(d, IDC_SPCOL, CB_GETLBTEXT, (WPARAM)k, (LPARAM)split_col);
            EndDialog(d, 1); return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
void tools_split(void)
{
    if (active < 0 || !ncols) { app_status("a layer splits by one of its columns: this one has none"); return; }
    tool_open(T_SPLIT);
}
static void tools_split_go(void)
{
    char msg[160];
    if (active < 0 || !ncols) { app_status("a layer splits by one of its columns: this one has none"); return; }
    stat_split_by(split_col, msg);
    app_status(msg);
    app_refresh();
}

/* ---- two groups compared ---- */
static char cmp_col[CNAME], cmp_a[24] = "1", cmp_b[24] = "2";
static BOOL CALLBACK CompareDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    int c, k;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        for (c = k = 0; c < ncols; c++) {
            SendDlgItemMessage(d, IDC_CMPCOL, CB_ADDSTRING, 0, (LPARAM)cols[c].name);
            if (lower_eq(cols[c].name, cmp_col[0] ? cmp_col : "set")) k = c;
        }
        SendDlgItemMessage(d, IDC_CMPCOL, CB_SETCURSEL, (WPARAM)k, 0);
        SetDlgItemText(d, IDC_CMPA, cmp_a); SetDlgItemText(d, IDC_CMPB, cmp_b);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            k = (int)SendDlgItemMessage(d, IDC_CMPCOL, CB_GETCURSEL, 0, 0);
            if (k < 0) { EndDialog(d, 0); return TRUE; }
            SendDlgItemMessage(d, IDC_CMPCOL, CB_GETLBTEXT, (WPARAM)k, (LPARAM)cmp_col);
            GetDlgItemText(d, IDC_CMPA, cmp_a, sizeof cmp_a); GetDlgItemText(d, IDC_CMPB, cmp_b, sizeof cmp_b);
            if (!cmp_a[0] || !cmp_b[0]) { bad(d, cmp_a[0] ? IDC_CMPB : IDC_CMPA, "a value of the column"); return TRUE; }
            EndDialog(d, 1); return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
void tools_compare(void)
{
    if (active < 0 || !ncols) { app_status("two groups are told apart by a column (a set, a station): this layer has none"); return; }
    tool_open(T_COMPARE);
}
static void tools_compare_go(void)
{
    char out[900], title[64];
    if (active < 0 || !ncols) { app_status("two groups are told apart by a column (a set, a station): this layer has none"); return; }
    if (!stat_compare_groups(cmp_col, cmp_a, cmp_b, out, "\r\n")) { app_status(out); return; }
    strcpy(title, "Compare");
    tools_text(title, out);
}

/* ---- set spacing ---- */
static char sp_set[CNAME], sp_pos[CNAME], sp_line[24] = "0->090";
static dvec sp_dir;
static BOOL CALLBACK SpacingDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    int c, ks = 0, kp = 0, k, np = 0;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        for (c = 0; c < ncols; c++) {
            SendDlgItemMessage(d, IDC_SPSET, CB_ADDSTRING, 0, (LPARAM)cols[c].name);
            if (lower_eq(cols[c].name, sp_set[0] ? sp_set : "set")) ks = c;
            if (cols[c].type == CT_NUM) {
                SendDlgItemMessage(d, IDC_SPPOS, CB_ADDSTRING, 0, (LPARAM)cols[c].name);
                if (lower_eq(cols[c].name, sp_pos[0] ? sp_pos : "distance") || lower_eq(cols[c].name, "depth") || lower_eq(cols[c].name, "chainage")) kp = np;
                np++;
            }
        }
        SendDlgItemMessage(d, IDC_SPSET, CB_SETCURSEL, (WPARAM)ks, 0);
        SendDlgItemMessage(d, IDC_SPPOS, CB_SETCURSEL, (WPARAM)kp, 0);
        SetDlgItemText(d, IDC_SPLINE, sp_line);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            if ((k = (int)SendDlgItemMessage(d, IDC_SPSET, CB_GETCURSEL, 0, 0)) < 0) { bad(d, IDC_SPSET, "the column holding the sets"); return TRUE; }
            SendDlgItemMessage(d, IDC_SPSET, CB_GETLBTEXT, (WPARAM)k, (LPARAM)sp_set);
            if ((k = (int)SendDlgItemMessage(d, IDC_SPPOS, CB_GETCURSEL, 0, 0)) < 0) { bad(d, IDC_SPPOS, "a column of distances (numbers)"); return TRUE; }
            SendDlgItemMessage(d, IDC_SPPOS, CB_GETLBTEXT, (WPARAM)k, (LPARAM)sp_pos);
            if (!typed_dir(d, IDC_SPLINE, 1, &sp_dir, &k) || !k) { bad(d, IDC_SPLINE, "the scanline or hole as a line (0->090, or 60->045)"); return TRUE; }
            GetDlgItemText(d, IDC_SPLINE, sp_line, sizeof sp_line);
            EndDialog(d, 1); return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
void tools_spacing(void)
{
    if (active < 0 || !ncols) { app_status("set spacing needs a column of sets and one of distances along the line"); return; }
    tool_open(T_SPACING);
}
static void tools_spacing_go(void)
{
    char out[1200], title[64];
    if (active < 0 || !ncols) { app_status("set spacing needs a column of sets and one of distances along the line"); return; }
    if (!stat_set_spacing(sp_set, sp_pos, &sp_dir, out, "\r\n")) { app_status(out); return; }
    strcpy(title, "Set spacing");
    tools_text(title, out);
}

/* ---- the Properties panel's forms (PROPS.C): made here, where their procedures are; filled from result ri (its
   settings, its mode) or, for a new one (ri -1), from the last used ---- */
HWND tools_form(int kind, int ri, HWND parent)
{
    if (ri >= 0) {
        if (kind == RK_KIN) { kspec = results[ri].spec.kin; kmode = results[ri].shown ? results[ri].mode : KM_OFF; }
        else if (kind == RK_ROSE) rspec = results[ri].spec.rose;
        else if (kind == RK_HIST) hspec = results[ri].spec.rose;
        else if (kind == RK_UNC) { uspec = results[ri].spec.unc; uclouds = results[ri].shown ? results[ri].mode : 0; }
    } else if (kind == RK_ROSE || kind == RK_HIST) { rspec = rose_spec_of[0]; hspec = rose_spec_of[1]; }
    if (kind == RK_KIN) return CreateDialog(hinst, MAKEINTRESOURCE(IDD_PKIN), parent, (DLGPROC)KinDlg);
    if (kind == RK_ROSE) return CreateDialog(hinst, MAKEINTRESOURCE(IDD_PROSE), parent, (DLGPROC)RoseDlg);
    if (kind == RK_HIST) return CreateDialog(hinst, MAKEINTRESOURCE(IDD_PHIST), parent, (DLGPROC)HistDlg);
    if (kind == RK_UNC) return CreateDialog(hinst, MAKEINTRESOURCE(IDD_PUNC), parent, (DLGPROC)UncDlg);
    return 0;
}
/* the form's settings computed: into result ri (its dataset made the active one), or a new result (ri -1) */
void tools_form_go(int kind, int ri)
{
    if (ri >= 0) { if (results[ri].ds >= 0 && results[ri].ds != active) doc_select(results[ri].ds); res_into = ri; }
    if (kind == RK_KIN) tools_kin_go();
    else if (kind == RK_ROSE) tools_rose_go(0);
    else if (kind == RK_HIST) tools_rose_go(1);
    else if (kind == RK_UNC) tools_unc_go();
    res_into = -1;
}

/* the tools, defined for TOOLPAN.C: each one's form (its dialog), its tab, its Run */
/* ---- the contour levels (Plot > Contour levels): four, rising, in the active layer's method's units; or each method's
   own; and the bands filled ---- */
static BOOL CALLBACK LevelsDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    char t[16];
    int k, meth = contour ? contour : 1;
    (void)lp;
    if (m == WM_INITDIALOG) {
        SetDlgItemText(d, IDC_LVUNIT, meth == 2 ? "per cent of the poles in a 1% circle" : meth == 5 ? "times a uniform density (the kernel)" :
                       meth == 3 ? "(right dihedra: its own, always)" : "sigma (Kamb, modified Kamb)");
        for (k = 0; k < 4; k++) { fval(t, net_level(meth, k)); SetDlgItemText(d, IDC_LV0 + k, t); }
        CheckDlgButton(d, IDC_LVOWN, !cnt_custom); CheckDlgButton(d, IDC_LVFILL, cnt_fill);
        return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(wp) == IDOK) {
        s32 v[4];
        int own = IsDlgButtonChecked(d, IDC_LVOWN) == BST_CHECKED;
        if (!own) {
            for (k = 0; k < 4; k++) if (!typed_deg(d, IDC_LV0 + k, &v[k]) || v[k] <= 0 || (k && v[k] <= v[k - 1])) break;
            if (k < 4) { MessageBox(d, "Four levels, each above the one before (or tick Each method's own).", "Contour Levels", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            for (k = 0; k < 4; k++) cnt_lv[k] = v[k];
        }
        cnt_custom = !own;
        cnt_fill = IsDlgButtonChecked(d, IDC_LVFILL) == BST_CHECKED;
        EndDialog(d, 1); return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
    return FALSE;
}
static void tools_levels_go(void)
{
    char t[80], a[12], b[12], c[12], e[12];
    changed = 1;
    app_refresh();
    if (!cnt_custom) strcpy(t, "contour levels default"); else { fval(a, cnt_lv[0]); fval(b, cnt_lv[1]); fval(c, cnt_lv[2]); fval(e, cnt_lv[3]); sprintf(t, "contour levels %s %s %s %s", a, b, c, e); }
    con_echo(t);
    con_echo(cnt_fill ? "contour filled on" : "contour filled off");
}

void tools_define(void)
{
    tool_def(T_LEVELS, IDD_CLEVELS, (DLGPROC)LevelsDlg, "Contour levels", "&Apply", tools_levels_go);
    tool_def(T_GEOM, IDD_GEOM, (DLGPROC)GeomDlg, "Geometry", 0, 0);
    tool_def(T_BLIND, IDD_BLIND, (DLGPROC)BlindDlg, "Blind Zone", "&Run", tools_blind_go);
    tool_def(T_ROT, IDD_ROT, (DLGPROC)RotDlg, "Rotate", "&Run", tools_rotate_go);
    tool_def(T_WEIGHTS, IDD_WEIGHTS, (DLGPROC)WeightsDlg, "Weights", "&Apply", tools_weights_go);
    tool_def(T_TEND, IDD_TEND, (DLGPROC)TendDlg, "Tendency", "&Run", tools_tendency_go);
    tool_def(T_SETS, IDD_SETS, (DLGPROC)SetsDlg, "Find Sets", "&Run", tools_sets_go);
    tool_def(T_SPLIT, IDD_SPLIT, (DLGPROC)SplitDlg, "Split", "&Run", tools_split_go);
    tool_def(T_COMPARE, IDD_COMPARE, (DLGPROC)CompareDlg, "Compare", "&Run", tools_compare_go);
    tool_def(T_SPACING, IDD_SPACING, (DLGPROC)SpacingDlg, "Set Spacing", "&Run", tools_spacing_go);
}
