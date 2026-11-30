/*
 * FORM.C -- a GCS script's parameters as a dialog (GCS.H gcs_field), built at run time: a template made in memory, as
 * LOOK.C makes its own, so it needs no resource and works on Win32s. One row a parameter -- its label, then an edit,
 * a check box, a drop-down list (choose), or an edit and Browse... (file) -- each group of them in a group box; the
 * focused one's hint at the foot. Run checks every field (gcs_field_check): one that is wrong is said, and takes the
 * focus; Cancel runs nothing.
 */
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "gcs.h"

int u8_valid(const char *s, long len);                  /* (GCS_VAL.C) */
char *cp1252_to_u8(const char *s, long len, long *outlen);

#define ID_HINT  999
#define ID_F(i)  (1000 + 2 * (i))                       /* the field's control; +1 its Browse button */
static BYTE *o, *tbuf;
static int ncontrols;
static void w16(WORD v) { *(WORD *)o = v; o += 2; }
static void w32(DWORD v) { *(DWORD *)o = v; o += 4; }
static void wstr(const char *s)                          /* UTF-8 as the template's UTF-16 (BMP) */
{
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        unsigned c = *p++;
        if (c >= 0xE0 && p[0] && p[1]) { c = ((c & 0x0F) << 12) | ((p[0] & 0x3F) << 6) | (p[1] & 0x3F); p += 2; }
        else if (c >= 0xC0 && p[0]) { c = ((c & 0x1F) << 6) | (p[0] & 0x3F); p++; }
        w16((WORD)c);
    }
    w16(0);
}
static void item(DWORD style, int x, int y, int cx, int cy, int id, WORD cls, const char *text)
{
    while (((DWORD)(o - tbuf)) & 3) *o++ = 0;
    w32(style | WS_CHILD | WS_VISIBLE); w32(0);
    w16((WORD)x); w16((WORD)y); w16((WORD)cx); w16((WORD)cy); w16((WORD)id);
    w16(0xFFFF); w16(cls);
    wstr(text);
    w16(0);
    ncontrols++;
}
enum { C_BUTTON = 0x80, C_EDIT = 0x81, C_STATIC = 0x82, C_COMBO = 0x85 };

static gcs_field *F; static int NF;
static void to_u8(char *s, int size)                    /* what an 8-bit control gave back, as UTF-8 */
{
    long n = (long)strlen(s), k;
    char *u;
    if (u8_valid(s, n) || !(u = cp1252_to_u8(s, n, &k))) return;
    strncpy(s, u, (size_t)size - 1); s[size - 1] = 0;
    free(u);
}
static void hint(HWND d, int i)
{
    char t[200];
    if (i < 0 || i >= NF) return;
    sprintf(t, "%s%s%s", F[i].label, F[i].hint[0] ? ": " : "", F[i].hint);
    SetDlgItemText(d, ID_HINT, ui_copy(t));
}
static BOOL CALLBACK FormProc(HWND d, UINT m, WPARAM wp, LPARAM lp)
{
    int i, k;
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        for (i = 0; i < NF; i++) {
            HWND c = GetDlgItem(d, ID_F(i));
            if (F[i].kind == GF_BOOL) CheckDlgButton(d, ID_F(i), F[i].value[0] == 't' ? BST_CHECKED : BST_UNCHECKED);
            else if (F[i].kind == GF_CHOOSE) {
                for (k = 0; k < F[i].nchoices; k++) SendMessage(c, CB_ADDSTRING, 0, (LPARAM)ui_copy(F[i].choices[k]));
                for (k = 0; k < F[i].nchoices && strcmp(F[i].choices[k], F[i].value); k++) ;
                SendMessage(c, CB_SETCURSEL, (WPARAM)(k < F[i].nchoices ? k : 0), 0);
            } else SetDlgItemText(d, ID_F(i), ui_copy(F[i].value));
        }
        hint(d, 0);
        return TRUE;
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (id >= ID_F(0) && id < ID_F(NF)) {
            i = (id - ID_F(0)) / 2;
            if (code == EN_SETFOCUS || code == CBN_SETFOCUS || code == BN_SETFOCUS) hint(d, i);
            if ((id - ID_F(0)) & 1) {                    /* Browse... */
                OPENFILENAME of;
                char path[MAX_PATH];
                GetDlgItemText(d, ID_F(i), path, sizeof path);
                memset(&of, 0, sizeof of);
                of.lStructSize = sizeof of; of.hwndOwner = d;
                of.lpstrFilter = "All files (*.*)\0*.*\0"; of.lpstrFile = path; of.nMaxFile = sizeof path;
                of.lpstrTitle = ui_copy(F[i].label); of.Flags = OFN_HIDEREADONLY;
                if (file_dialog(&of, 0)) SetDlgItemText(d, ID_F(i), path);
            }
            return TRUE;
        }
        if (id == IDOK) {
            char why[200];
            for (i = 0; i < NF; i++) {
                if (F[i].kind == GF_BOOL) strcpy(F[i].value, IsDlgButtonChecked(d, ID_F(i)) == BST_CHECKED ? "true" : "false");
                else { GetDlgItemText(d, ID_F(i), F[i].value, sizeof F[i].value); to_u8(F[i].value, sizeof F[i].value); }
            }
            for (i = 0; i < NF; i++)
                if (!gcs_field_check(&F[i], why, sizeof why)) {
                    SetDlgItemText(d, ID_HINT, ui_copy(why));
                    SetFocus(GetDlgItem(d, ID_F(i)));
                    MessageBeep(MB_ICONEXCLAMATION);
                    return TRUE;
                }
            EndDialog(d, 1);
            return TRUE;
        }
        if (id == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        break; }
    }
    return FALSE;
}

int win_form(const char *title, gcs_field *f, int n)
{
    const int W = 300, LX = 14, LW = 112, CX = 132, CW = 156, STEP = 16;
    int i, y = 8, r, ingroup = 0, gy = 0;
    const char *grp = "";
    BYTE *full;
    void *t;
    char cap[120];
    WORD *cdit;
    if (!(tbuf = (BYTE *)malloc(32768))) return 0;
    o = tbuf; ncontrols = 0; F = f; NF = n;
    w32(DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_SETFONT | DS_CENTER); w32(0);
    cdit = (WORD *)o; w16(0);
    w16(0); w16(0); w16((WORD)W); w16(0);                /* (the height: filled in below) */
    w16(0); w16(0);                                      /* no menu, the dialog class */
    sprintf(cap, "%.80s - the parameters", title);
    wstr(cap);
    w16(8); wstr("MS Sans Serif");
    for (i = 0; i < n; i++) {
        if (strcmp(f[i].group, grp) || i == 0) {         /* a group starts: its box first (behind its rows), sized to them */
            int j = i;
            grp = f[i].group;
            ingroup = grp[0] != 0;
            if (ingroup) {
                while (j < n && !strcmp(f[j].group, grp)) j++;
                gy = y;
                {   char g2[160]; const char *q = grp; int k = 0;   /* (a group box has no SS_NOPREFIX: its & doubled) */
                    while (*q && k < (int)sizeof g2 - 2) { if (*q == '&') g2[k++] = '&'; g2[k++] = *q++; }
                    g2[k] = 0;
                    item(BS_GROUPBOX, 8, gy, W - 16, 12 + (j - i) * STEP + 2, -1, C_BUTTON, g2); }
                y += 12;
            }
        }
        item(SS_LEFT | SS_NOPREFIX, LX, y + 2, LW, 10, -1, C_STATIC, f[i].label);   /* (a script's & is an &) */
        switch (f[i].kind) {
        case GF_BOOL: item(BS_AUTOCHECKBOX | WS_TABSTOP | BS_NOTIFY, CX, y + 1, CW, 12, ID_F(i), C_BUTTON, ""); break;
        case GF_CHOOSE: item(CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, CX, y, CW, 100, ID_F(i), C_COMBO, ""); break;
        case GF_FILE:
            item(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, CX, y, CW - 44, 12, ID_F(i), C_EDIT, "");
            item(BS_PUSHBUTTON | WS_TABSTOP | BS_NOTIFY, CX + CW - 40, y, 40, 13, ID_F(i) + 1, C_BUTTON, "Browse...");
            break;
        default: item(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, CX, y, CW, 12, ID_F(i), C_EDIT, "");
        }
        y += STEP;
        if (ingroup && (i + 1 == n || strcmp(f[i + 1].group, grp))) y += 6;   /* (after a group's box) */
    }
    y += 4;
    item(SS_LEFT | SS_NOPREFIX, 8, y, W - 16, 18, ID_HINT, C_STATIC, "");
    y += 22;
    item(BS_DEFPUSHBUTTON | WS_TABSTOP, W - 112, y, 50, 14, IDOK, C_BUTTON, "&Run");
    item(BS_PUSHBUTTON | WS_TABSTOP, W - 58, y, 50, 14, IDCANCEL, C_BUTTON, "Cancel");
    y += 20;
    *cdit = (WORD)ncontrols;
    ((WORD *)(tbuf + 16))[0] = (WORD)y;                  /* (DLGTEMPLATE's cy: after style, exStyle, cdit, x, y, cx) */
    full = tbuf;
    t = app_template_font(full, (unsigned long)(o - tbuf));
    r = (int)DialogBoxIndirectParam(hinst, (LPCDLGTEMPLATE)(t ? t : full), frame, (DLGPROC)FormProc, 0);
    free(t); free(tbuf); tbuf = 0;
    return r == 1;
}
