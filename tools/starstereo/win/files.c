/*
 * FILES.C -- the document: open, save, the files opened last, the columns mapped, the oriented core.
 * A part of StarStereo 93 for Windows (MAIN.C's; what the parts share: STAR93.H).
 */
#include <windows.h>
#include <shellapi.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doc.h"
#include "edit.h"
#include "select.h"
#include "export.h"
#include "resource.h"
#include "app.h"
#include "gcs.h"                                     /* (gcs_strict: /STRICT) */
#include "smooth.h"
#include "settings.h"
#include "ssd.h"
#include "ocdata.h"
#include "report.h"
#include "result.h"

#define EndDialog tool_end                               /* (a form ends as a dialog or as a panel: TOOLPAN.C) */
#include "tools.h"
#include "fileio.h"
int file_dialog(OPENFILENAME *of, int save);             /* (WIDE.C: the Open/Save dialogs, Unicode on NT) */
int wide_dropped(HDROP h, UINT k, char *p, int size);
#include "mdrtf.h"
#include "statdata.h"
#include "fault.h"
#include "geom.h"
#include "command.h"
#include "star93.h"

/* a file as a new layer on top (fresh: a new document first) */
/* ---- the document: open, save, the files opened last ---- */
int is_ssd(const char *p) { const char *d = strrchr(p, '.'); return d && lower_eq(d, ".ssd"); }
void frame_title(void)
{
    char t[300];
    const char *b = strrchr(ssd_path, '\\');
    if (ssd_path[0]) sprintf(t, "%s - %s", PRODUCT, b ? b + 1 : ssd_path); else strcpy(t, PRODUCT);
    ui_text(t);
    SetWindowText(frame, t);
}
/* the recent files, before Exit in the File menu: "&1 FIELD94.DAT" ... and a separator */
static int recent_shown = 0;
void recent_menu(void)
{
    HMENU f = GetSubMenu(menu, 0);
    char p[260], t[300];
    int k;
    const char *b;
    for (k = 0; k < NRECENT; k++) DeleteMenu(f, IDM_RECENT0 + k, MF_BYCOMMAND);
    if (recent_shown) DeleteMenu(f, GetMenuItemCount(f) - 2, MF_BYPOSITION);   /* (our separator, just before Exit) */
    recent_shown = 0;
    for (k = 0; k < NRECENT; k++) {
        ini_recent(k, p, sizeof p);
        if (!p[0]) continue;
        b = strrchr(p, '\\');
        sprintf(t, "&%d %s", k + 1, b ? b + 1 : p);
        ui_text(t);
        InsertMenu(f, IDM_EXIT, MF_BYCOMMAND | MF_STRING, IDM_RECENT0 + k, t);
        recent_shown = 1;
    }
    if (recent_shown) InsertMenu(f, IDM_EXIT, MF_BYCOMMAND | MF_SEPARATOR, 0, NULL);
}
int app_save_doc(const char *p, char *m)                /* the console's "save X.SSD" (or "save", a document open) */
{
    int ok;
    if (!nlayers) { strcpy(m, "nothing to save"); return 0; }
    ok = ssd_save(p, m);
    if (ok) { ini_recent_add(p); recent_menu(); app_jumplist_soon(frame); frame_title(); }
    return ok;
}
int save_doc(int as)
{
    OPENFILENAME of;
    char p[260];
    int ok;
    if (!nlayers) { set_status("nothing to save"); return 1; }
    strcpy(p, ssd_path[0] && !as ? ssd_path : ssd_path[0] ? ssd_path : "FIELD.SSD");
    if (as || !ssd_path[0]) {
        memset(&of, 0, sizeof of);
        of.lStructSize = sizeof of; of.hwndOwner = frame;
        of.lpstrFilter = "StarStereo documents (*.ssd)\0*.ssd\0";
        of.lpstrFile = p; of.nMaxFile = sizeof p; of.lpstrDefExt = "ssd";
        of.lpstrTitle = "Save the document";
        of.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
        if (!file_dialog(&of, 1)) return 0;
        if (!is_ssd(p)) strcat(p, ".ssd");
    }
    ok = ssd_save(p, msg);
    set_status(msg);
    if (ok) { ini_recent_add(p); recent_menu(); app_jumplist_soon(frame); frame_title(); }
    refresh();
    return ok;
}
void save_csv(void)
{
    OPENFILENAME of;
    char p[260];
    if (!nlayers) { set_status("nothing to save"); return; }
    strcpy(p, fname[0] ? fname : "DATA.CSV");
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Field-log CSV (*.csv)\0*.csv\0CSV for Excel, Brazil/Europe (; and decimal commas)\0*.csv\0";
    of.lpstrFile = p; of.nMaxFile = sizeof p; of.lpstrDefExt = "csv";
    of.lpstrTitle = "Save the data (the active layer's) as CSV";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    if (!file_dialog(&of, 1)) return;
    if (of.nFilterIndex == 2) data_save_eu(p, msg); else data_save(p, msg);
    set_status(msg);
    refresh();
}
/* unsaved changes: saved, dropped or kept (0: the user cancelled) */
int keep_changes(void)
{
    int r;
    if (!doc_changed()) return 1;
    if (con_live_running()) {                            /* a program driving this window: your changes aren't its to drop */
        set_status("the document has changes not saved: save them first (or close it yourself)");
        return 0;
    }
    if (con_piping()) return 1;                          /* (a pipe: no one to ask -- its own save is the way) */
    r = app_ask_save(frame, "Save the changes to the document?", PRODUCT);
    return r == IDCANCEL ? 0 : r == IDYES ? save_doc(0) : 1;
}

/* the columns, when StarStereo can't tell them: chosen in a dialog from the file's header */
static char map_names[MAXCOL + 8][CNAME];
static int map_n, map_cols[6], map_num[MAXCOL + 8], map_nn;   /* (map_num: the columns holding numbers, map_nn of them read) */
static BOOL CALLBACK MapDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    static const int ids[4] = { IDC_MDIR, IDC_MDIP, IDC_MTYPE, IDC_MLABEL };
    int k, c;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        for (c = 0; c < 4; c++) {
            if (c >= 2) SendDlgItemMessage(d, ids[c], CB_ADDSTRING, 0, (LPARAM)"(none)");
            for (k = 0; k < map_n; k++) SendDlgItemMessage(d, ids[c], CB_ADDSTRING, 0, (LPARAM)ui_copy(map_names[k]));
        }
        {   /* the first guess: the first two columns holding numbers (else the first two) */
            int a = -1, b = -1;
            for (k = 0; k < map_n && k < map_nn; k++) if (map_num[k]) { if (a < 0) a = k; else if (b < 0) b = k; }
            if (a < 0 || b < 0) { a = 0; b = map_n > 1; }
            SendDlgItemMessage(d, IDC_MDIR, CB_SETCURSEL, (WPARAM)a, 0);
            SendDlgItemMessage(d, IDC_MDIP, CB_SETCURSEL, (WPARAM)b, 0);
            SendDlgItemMessage(d, IDC_MTYPE, CB_SETCURSEL, 0, 0);
            SendDlgItemMessage(d, IDC_MLABEL, CB_SETCURSEL, 0, 0);
        }
        CheckRadioButton(d, IDC_MDD, IDC_MSTRIKE, IDC_MDD);
        CheckRadioButton(d, IDC_MPLANES, IDC_MLINES, IDC_MPLANES);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            for (c = 0; c < 4; c++) map_cols[c] = (int)SendDlgItemMessage(d, ids[c], CB_GETCURSEL, 0, 0) - (c >= 2);
            map_cols[4] = IsDlgButtonChecked(d, IDC_MSTRIKE) == BST_CHECKED;
            map_cols[5] = IsDlgButtonChecked(d, IDC_MLINES) == BST_CHECKED;
            if (map_cols[0] == map_cols[1]) { app_msgbox(d, "The direction and the dip can't be the same column.", "Which Columns?", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            EndDialog(d, 1);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break;
    }
    return FALSE;
}
/* Analysis > Oriented core: the active dataset's alpha/beta(/gamma) made planes (or lines) on a new layer */
static oc_spec core_sp;
static char sv_name[64];
static int col_like(const char *const *names)            /* the first of the active dataset's columns so named */
{
    int c;
    for (; *names; names++) for (c = 0; c < ncols; c++) if (lower_eq(cols[c].name, *names)) return c;
    return -1;
}
static void core_combo(HWND d, int id, int none, int sel)
{
    int c;
    SendDlgItemMessage(d, id, CB_RESETCONTENT, 0, 0);
    if (none) SendDlgItemMessage(d, id, CB_ADDSTRING, 0, (LPARAM)"(none)");
    for (c = 0; c < ncols; c++) SendDlgItemMessage(d, id, CB_ADDSTRING, 0, (LPARAM)cols[c].name);
    SendDlgItemMessage(d, id, CB_SETCURSEL, (WPARAM)(sel < 0 ? 0 : sel + none), 0);
}
static int core_col(HWND d, int id, int none) { return (int)SendDlgItemMessage(d, id, CB_GETCURSEL, 0, 0) - none; }
static void core_svinfo(HWND d)
{
    char t[100];
    if (sv_stations()) sprintf(t, "%.24s: %ld stations, %d holes", sv_name, sv_stations(), sv_holes()); else strcpy(t, "(none loaded)");
    SetDlgItemText(d, IDC_CSVINFO, t);
}
BOOL CALLBACK CoreDlg(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    static const char *const A[] = { "alpha", "a", 0 }, *const B[] = { "beta", "b", 0 }, *const G_[] = { "gamma", "g", 0 },
        *const HO[] = { "hole", "holeid", "hole_id", "bhid", "dhid", "borehole", 0 }, *const DE[] = { "depth", "from", "at", "md", 0 },
        *const HA[] = { "hole azimuth", "hole_azimuth", "hole azi", "azimuth", "azi", 0 }, *const HD[] = { "hole dip", "hole_dip", "hole plunge", "dip", "inclination", "plunge", 0 };
    char t[32];
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        core_combo(d, IDC_CALPHA, 0, col_like(A)); core_combo(d, IDC_CBETA, 0, col_like(B)); core_combo(d, IDC_CGAMMA, 1, col_like(G_));
        core_combo(d, IDC_CHAZI, 0, col_like(HA)); core_combo(d, IDC_CHDIP, 0, col_like(HD));
        core_combo(d, IDC_CHOLE, 0, col_like(HO)); core_combo(d, IDC_CDEPTH, 0, col_like(DE));
        CheckRadioButton(d, IDC_CBOH, IDC_CTOH, core_sp.ref == OC_TOP ? IDC_CTOH : IDC_CBOH);
        CheckRadioButton(d, IDC_CPLANES, IDC_CLINES, IDC_CPLANES);
        if (!core_sp.plunge && !core_sp.azi) core_sp.plunge = FIX(60);
        fval(t, core_sp.azi); SetDlgItemText(d, IDC_CAZI, t);
        fval(t, core_sp.plunge); SetDlgItemText(d, IDC_CPL, t);
        CheckRadioButton(d, IDC_CSTRAIGHT, IDC_CSURVEY, sv_stations() && col_like(HO) >= 0 ? IDC_CSURVEY : col_like(HA) >= 0 && col_like(HD) >= 0 ? IDC_CCOLS : IDC_CSTRAIGHT);
        core_svinfo(d);
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_CSVFILE: {
            OPENFILENAME of;
            char p[260] = "", msg2[120];
            memset(&of, 0, sizeof of);
            of.lStructSize = sizeof of; of.hwndOwner = d;
            of.lpstrFilter = "Surveys (*.csv;*.txt;*.dat)\0*.csv;*.txt;*.dat\0All files (*.*)\0*.*\0";
            of.lpstrFile = p; of.nMaxFile = sizeof p; of.lpstrTitle = "A downhole survey: hole, depth, azimuth, dip";
            of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
            if (!file_dialog(&of, 0)) return TRUE;
            if (!sv_load(p, msg2)) { app_msgbox(d, msg2, "Oriented Core", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            {   const char *b = strrchr(p, '\\'); strncpy(sv_name, b ? b + 1 : p, sizeof sv_name - 1); sv_name[sizeof sv_name - 1] = 0; }
            core_svinfo(d);
            CheckRadioButton(d, IDC_CSTRAIGHT, IDC_CSURVEY, IDC_CSURVEY);
            return TRUE;
        }
        case IDOK:
            memset(&core_sp, 0, sizeof core_sp);
            core_sp.alpha = core_col(d, IDC_CALPHA, 0); core_sp.beta = core_col(d, IDC_CBETA, 0); core_sp.gamma = core_col(d, IDC_CGAMMA, 1);
            core_sp.ref = IsDlgButtonChecked(d, IDC_CTOH) == BST_CHECKED ? OC_TOP : OC_BOTTOM;
            core_sp.lines = IsDlgButtonChecked(d, IDC_CLINES) == BST_CHECKED;
            core_sp.src = IsDlgButtonChecked(d, IDC_CSURVEY) == BST_CHECKED ? OC_SURVEY : IsDlgButtonChecked(d, IDC_CCOLS) == BST_CHECKED ? OC_COLS : OC_CONST;
            core_sp.hazi = core_col(d, IDC_CHAZI, 0); core_sp.hdip = core_col(d, IDC_CHDIP, 0);
            core_sp.hole = core_col(d, IDC_CHOLE, 0); core_sp.depth = core_col(d, IDC_CDEPTH, 0);
            GetDlgItemText(d, IDC_CAZI, t, sizeof t); if (!st_parse_deg(t, &core_sp.azi)) core_sp.azi = 0;
            GetDlgItemText(d, IDC_CPL, t, sizeof t); if (!st_parse_deg(t, &core_sp.plunge)) core_sp.plunge = FIX(90);
            if (core_sp.alpha == core_sp.beta) { app_msgbox(d, "Alpha and beta can't be the same column.", "Oriented Core", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            if (core_sp.lines && core_sp.gamma < 0) { app_msgbox(d, "Lines need a gamma column.", "Oriented Core", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            if (core_sp.src == OC_SURVEY && !sv_stations()) { app_msgbox(d, "Load a survey first (Survey file...).", "Oriented Core", MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            EndDialog(d, 1);
            return TRUE;
        case IDCANCEL: EndDialog(d, 0); return TRUE;
        }
        break;
    }
    return FALSE;
}
void do_core(void)
{
    if (active < 0 || !ncols) { set_status("Oriented core works on a core log: a dataset with alpha and beta columns"); return; }
    tool_open(T_CORE);
}
void do_core_go(void)
{
    char name[40], t[200];
    if (active < 0 || !ncols) { set_status("Oriented core works on a core log: a dataset with alpha and beta columns"); return; }
    sprintf(name, "%.20s (%s)", ds_name[active], core_sp.lines ? "lines" : "planes");
    oc_to_layer(&core_sp, name, t);
    refresh();                                           /* (the new layer in the tree and on the net) */
    set_status(t);
}

/* a file into the document: an .SSD in its place (fresh or not); data as a new layer (fresh: a new document first) */
int load(const char *p, int fresh)
{
    int ok = 1;
    if (is_ssd(p)) {
        if (ssd_load(p, msg)) { ini_recent_add(p); recent_menu(); app_jumplist_soon(frame); } else ok = 0;
        set_status(msg);
    } else {
        if (fresh) { doc_clear(); ssd_path[0] = 0; }
        if (doc_add(p, -1, msg)) {
            ini_recent_add(p); recent_menu(); app_jumplist_soon(frame);
            if (!nplanes && !nlines && skipped && (map_n = data_header(p, map_names, MAXCOL + 8)) >= 2 &&
                ((map_nn = data_first_numbers(p, map_num, MAXCOL + 8)) >= 0) && !con_piping() &&
                app_dialog(IDD_MAP, (DLGPROC)MapDlg) == 1) {
                doc_remove(doc_layer_of(active));        /* the empty try, out: read again by the chosen columns */
                doc_add_map(p, -1, map_cols, msg);
            }
            if (!nplanes && !nlines && nrows) set_status(msg);    /* (a core log: it says so) */
            else { sprintf(status_text, "%s: %ld planes, %ld lines", base_name(), nplanes, nlines); set_status(status_text); }
        } else { set_status(msg); ok = 0; }
    }
    frame_title();
    open_net();
    refresh();
    return ok;
}
int app_open(const char *p) { return keep_changes() && load(p, 1); }
/* Edit > Paste as a new layer: what a spreadsheet copied (tab-separated, a header or not) read as a file is -- the
   columns found by their names or asked for, decimal commas and all -- through a file in the temporary folder,
   PASTED1.CSV and on, which names the layer */
void paste_layer(void)
{
    static int n = 0;
    char dir[MAX_PATH], path[MAX_PATH + 16], *text = clip_text();
    FILE *f;
    if (!text || !*text) { free(text); set_status("the clipboard has no text to paste"); return; }
    if (!GetTempPath(sizeof dir, dir)) strcpy(dir, ".\\");
    sprintf(path, "%sPASTED%d.CSV", dir, ++n);
    if (!(f = file_open(path, "wb"))) { free(text); set_status("couldn't paste: the temporary folder can't be written"); return; }
    fputs(text, f);
    if (text[strlen(text) - 1] != '\n') fputc('\n', f);
    fclose(f);
    free(text);
    load(path, 0);
}
const char *app_status_text(void) { return status_text; }
void pick_file(int fresh)
{
    OPENFILENAME of;
    char p[260] = "";
    if (fresh && !keep_changes()) return;
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "StarStereo documents and measurements\0*.ssd;*.csv;*.dat;*.txt\0StarStereo documents (*.ssd)\0*.ssd\0Measurements (*.csv;*.dat;*.txt)\0*.csv;*.dat;*.txt\0All files (*.*)\0*.*\0";
    of.lpstrFile = p; of.nMaxFile = sizeof p;
    of.lpstrTitle = fresh ? "Open a document or a file of measurements" : "Add data as a layer";
    of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    if (file_dialog(&of, 0)) {
        if (fresh) { char t[300]; sprintf(t, "open \"%.280s\"", p); con_echo(t); }
        load(p, fresh);
    }
}
void do_open(void) { pick_file(1); }
