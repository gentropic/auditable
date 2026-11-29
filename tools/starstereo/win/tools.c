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
#include "resource.h"
#include "tools.h"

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
static int typed_point(HWND d, int id, long p[3])                       /* "east north height" (2 decimals) */
{
    char t[96], *f[4];
    s32 v;
    int k;
    GetDlgItemText(d, id, t, sizeof t);
    if (data_split(t, f, 4) != 3) return 0;
    for (k = 0; k < 3; k++) { if (!parse_num(f[k], 2, &v)) return 0; p[k] = v; }
    return 1;
}
static void bad(HWND d, int id, const char *what)
{
    char t[80];
    sprintf(t, "Type %s there.", what);
    MessageBox(d, t, "Geometry", MB_OK | MB_ICONEXCLAMATION);
    SetFocus(GetDlgItem(d, id));
}

/* ---- the geometry calculator ---- */
static const struct { const char *name, *l1, *l2, *l3; } GOPS[] = {
    { "Angle between two lines", "A line:", "Another:", 0 },
    { "Angle between two planes", "A plane:", "Another:", 0 },
    { "Line where two planes meet", "A plane:", "Another:", 0 },
    { "Plane through two lines", "A line:", "Another:", 0 },
    { "True dip from two apparent dips", "An apparent dip (line):", "Another:", 0 },
    { "Apparent dip in a section", "The plane:", "The section's trend:", 0 },
    { "Line from a rake", "The plane:", "Rake from the strike:", 0 },
    { "Rake of a line in a plane", "The plane:", "The line:", 0 },
    { "Cone through three lines", "A line:", "Another:", "And another:" },
    { "Three points: the plane", "East North Height:", "East North Height:", "East North Height:" },
};
#define NGOPS (int)(sizeof GOPS / sizeof GOPS[0])
static int gop;
static overlay gov[4];
static int ngov;
static void g_keep(int kind, const dvec *v, s32 half, const char *label)
{
    if (ngov >= 4) return;
    gov[ngov].kind = (char)kind; gov[ngov].d = *v; gov[ngov].half = half; gov[ngov].col = C_AXIS; gov[ngov].dash = 0;
    strncpy(gov[ngov].label, label, sizeof gov[ngov].label - 1); gov[ngov].label[sizeof gov[ngov].label - 1] = 0;
    ngov++;
}
static void g_labels(HWND d)
{
    SetDlgItemText(d, IDC_GL1, GOPS[gop].l1); SetDlgItemText(d, IDC_GL2, GOPS[gop].l2);
    SetDlgItemText(d, IDC_GL3, GOPS[gop].l3 ? GOPS[gop].l3 : "");
    ShowWindow(GetDlgItem(d, IDC_GE3), GOPS[gop].l3 ? SW_SHOW : SW_HIDE);
    SetDlgItemText(d, IDC_GRES, "");
    EnableWindow(GetDlgItem(d, IDC_GDRAW), FALSE);
    ngov = 0;
}
static void g_work(HWND d)
{
    dvec a, b, c, r;
    s32 x, off;
    char t[200], s1[16], s2[16];
    int pl = gop == 1 || gop == 2 || gop == 5 || gop == 6 || gop == 7;   /* is the first a plane? */
    ngov = 0; t[0] = 0;
    if (gop <= 8 && !typed_dir(d, IDC_GE1, pl ? 0 : 1, &a, 0)) { bad(d, IDC_GE1, pl ? "a plane (045/30)" : "a line (30->045, or 045/30)"); return; }
    switch (gop) {
    case 0: case 1:
        if (!typed_dir(d, IDC_GE2, gop, &b, 0)) { bad(d, IDC_GE2, gop ? "a plane" : "a line"); return; }
        x = geo_angle(&a, &b, 1); fval(s1, x); fval(s2, FIX(180) - x);
        sprintf(t, "The angle: %s (and %s the other way)%s", s1, s2, gop ? ", between the planes' poles as between the planes" : "");
        g_keep(gop ? OV_PLANE : OV_LINE, &a, 0, "A"); g_keep(gop ? OV_PLANE : OV_LINE, &b, 0, "B");
        break;
    case 2: case 3: case 4:
        if (!typed_dir(d, IDC_GE2, gop == 2 ? 0 : 1, &b, 0)) { bad(d, IDC_GE2, gop == 2 ? "a plane" : "a line"); return; }
        if (!(gop == 2 ? geo_intersect(&a, &b, &r) : geo_plane2(&a, &b, &r))) { strcpy(t, "They are the same: no single answer."); break; }
        fatt(s1, &r, gop != 2);
        sprintf(t, gop == 2 ? "They meet in the line %s." : gop == 3 ? "The plane through them: %s." : "The true dip: %s.", s1);
        if (gop == 2) { g_keep(OV_PLANE, &a, 0, ""); g_keep(OV_PLANE, &b, 0, ""); g_keep(OV_LINE, &r, 0, "line"); }
        else { g_keep(OV_LINE, &a, 0, "1"); g_keep(OV_LINE, &b, 0, "2"); g_keep(OV_PLANE, &r, 0, ""); }
        break;
    case 5:
        if (!typed_deg(d, IDC_GE2, &x)) { bad(d, IDC_GE2, "a trend (045)"); return; }
        if (!geo_apparent(&a, deg_norm(x), &r)) { strcpy(t, "The section is the plane itself."); break; }
        fatt(s1, &r, 0);
        { s32 tr, p; st_to_line(&r, &tr, &p); fval(s2, p); sprintf(t, "The apparent dip: %s, the line %s.", s2, s1); }
        g_keep(OV_PLANE, &a, 0, ""); g_keep(OV_LINE, &r, 0, "apparent");
        break;
    case 6: {
        s32 dd, dip;
        if (!typed_deg(d, IDC_GE2, &x) || x < 0 || x > FIX(180)) { bad(d, IDC_GE2, "a rake, 0 to 180"); return; }
        st_to_plane(&a, &dd, &dip);
        geo_rake_line(dd, dip, x, &r);
        fatt(s1, &r, 0);
        sprintf(t, "The line: %s.", s1);
        g_keep(OV_PLANE, &a, 0, ""); g_keep(OV_LINE, &r, 0, "rake");
        break;
    }
    case 7: {
        s32 dd, dip;
        if (!typed_dir(d, IDC_GE2, 1, &b, 0)) { bad(d, IDC_GE2, "a line"); return; }
        st_to_plane(&a, &dd, &dip);
        x = geo_line_rake(dd, dip, &b, &off);
        fval(s1, x); fval(s2, off);
        sprintf(t, "The rake: %s from the strike (right-hand rule)%s%s%s", s1, off > FIX(2) ? "; but the line is " : ".", off > FIX(2) ? s2 : "", off > FIX(2) ? " degrees off the plane." : "");
        g_keep(OV_PLANE, &a, 0, ""); g_keep(OV_LINE, &b, 0, "line");
        break;
    }
    case 8:
        if (!typed_dir(d, IDC_GE2, 1, &b, 0)) { bad(d, IDC_GE2, "a line"); return; }
        if (!typed_dir(d, IDC_GE3, 1, &c, 0)) { bad(d, IDC_GE3, "a line"); return; }
        if (!geo_cone3(&a, &b, &c, &r, &x)) { strcpy(t, "Those three lie on a great circle, or two are the same."); break; }
        { dvec w = r; st_lower(&w); fatt(s1, &w, 0); }
        fval(s2, x);
        sprintf(t, "The cone's axis: %s, half-angle %s.", s1, s2);
        g_keep(OV_SMALL, &r, x, ""); g_keep(OV_LINE, &r, 0, "axis");
        break;
    default: {
        long p[3][3];
        if (!typed_point(d, IDC_GE1, p[0])) { bad(d, IDC_GE1, "east north height"); return; }
        if (!typed_point(d, IDC_GE2, p[1])) { bad(d, IDC_GE2, "east north height"); return; }
        if (!typed_point(d, IDC_GE3, p[2])) { bad(d, IDC_GE3, "east north height"); return; }
        if (!geo_three(p, &r)) { strcpy(t, "The three points are in a line."); break; }
        fatt(s1, &r, 1);
        sprintf(t, "The plane through them: %s.", s1);
        g_keep(OV_PLANE, &r, 0, "");
        break;
    }
    }
    SetDlgItemText(d, IDC_GRES, t);
    EnableWindow(GetDlgItem(d, IDC_GDRAW), ngov > 0);
}
static BOOL CALLBACK GeomDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    int k;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        for (k = 0; k < NGOPS; k++) SendDlgItemMessage(d, IDC_GOP, CB_ADDSTRING, 0, (LPARAM)GOPS[k].name);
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
void tools_geometry(void) { DialogBox(hinst, MAKEINTRESOURCE(IDD_GEOM), frame, (DLGPROC)GeomDlg); }

/* ---- the fold ---- */
static dvec fold_axis;
static int have_fold;
void tools_fold(void)
{
    dvec *p;
    long i, k = 0, sel = 0;
    geo_fold F;
    char t[600], a[16], b[16], c[16], s1[12], s2[12];
    for (i = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i]) && (rows[i].flags & ROW_SEL)) sel++;
    if (!(p = (dvec *)malloc((size_t)(nrows ? nrows : 1) * sizeof *p))) return;
    for (i = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i]) && (!sel || (rows[i].flags & ROW_SEL))) p[k++] = rows[i].d;
    if (!geo_fold_of(p, k, &F)) { free(p); app_status("a fold needs three planes or more (the selection's, when there is one)"); return; }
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
    sprintf(t + strlen(t), "Axial plane:\t%s -- %s\r\n\r\n(Fleuty 1964's names. The interlimb angle takes the poles to lie between the limbs.)", a, F.attitude);
    app_refresh();
    MessageBox(frame, t, "Fold", MB_OK | MB_ICONINFORMATION);
}

/* ---- the blind zone ---- */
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
void tools_blind(void)
{
    char t[120], a[12], b[12], c[12];
    long k;
    if (DialogBox(hinst, MAKEINTRESOURCE(IDD_BLIND), frame, (DLGPROC)BlindDlg) != 1) return;
    k = ov_blind(bz_azi, bz_pl, bz_alpha);
    fdeg(a, bz_azi, 3); fval(b, bz_pl); fval(c, bz_alpha);
    sprintf(t, "a hole %s/%s's blind zone (alpha below %s): %ld of %ld planes plot in it", a, b, c, k, nplanes);
    app_status(t);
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
void tools_rotate(void)
{
    char name[40], t[160];
    if (active < 0 || !nrows) { app_status("nothing to rotate: open some data first"); return; }
    if (DialogBox(hinst, MAKEINTRESOURCE(IDD_ROT), frame, (DLGPROC)RotDlg) != 1) return;
    sprintf(name, "%.20s (%s)", ds_name[active], rot.mode == ROT_UNTILT ? "untilted" : rot.mode == ROT_LEVEL ? "levelled" : rot.mode == ROT_DECL ? "true north" : "turned");
    rot_to_layer(&rot, name, t);
    app_status(t);
}

void tools_clear(void) { ov_clear(); have_fold = 0; app_status("the constructions wiped"); }
