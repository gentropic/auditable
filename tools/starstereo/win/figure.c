/*
 * FIGURE.C -- the figure going out: copied, printed, saved as a picture or a figure file, and the report.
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
#include "png.h"

/* the net as a picture: a bitmap of w x h, drawn as the window draws it */
static HBITMAP net_bitmap(int w, int h)
{
    HDC sc = GetDC(NULL), mem = CreateCompatibleDC(sc);
    HBITMAP bm = CreateCompatibleBitmap(sc, w, h), old;
    RECT rc;
    if (!bm) { DeleteDC(mem); ReleaseDC(NULL, sc); return 0; }   /* (too big for the memory there is: none) */
    old = (HBITMAP)SelectObject(mem, bm);
    rc.left = 0; rc.top = 0; rc.right = w; rc.bottom = h;
    picture(mem, &rc, 1, 1, NULL);
    SelectObject(mem, old);
    DeleteDC(mem); ReleaseDC(NULL, sc);
    return bm;
}
/* Copy, Print, Save picture, Export: the figure last brought forward -- the net, a chart, the Mohr diagram */
void fig_current(void)
{
    long t = work_figure();
    int i;
    fig_kind = 1; fig_res = -1;
    if (t == TAB_CHART0) { if (show_mohr && fault_have) fig_kind = 3; }
    else if (t > TAB_CHART0) for (i = 0; i < nres; i++) if (results[i].uid == t - TAB_CHART0 && results[i].pay) { fig_kind = 2; fig_res = i; }
}
void res_news(int what, int uid) { text_news(what, uid); chart_news(what, uid); props_news(what, uid); }
void app_figure(HDC dc, RECT *rc, int kind, int ri)
{
    prepare();
    fig_kind = kind; fig_res = ri;
    if (!smooth_on(dc) || !smooth_picture(dc, rc, KS, base_name(), "", pal_of(dc), NULL)) picture(dc, rc, KS, 1, NULL);
    fig_kind = 1;
}
/* an account's text just copied (WM_COPY: the plain text): the same as Rich Text beside it, in the fixed-width font --
   so its columns stay columns when it lands in Word (the plain text there takes Word's own, proportional font). Only
   for read-only text of many lines: an account, the console's record */
void copy_rtf_too(HWND ed)
{
    DWORD a = 0, b = 0;
    long n, k;
    char *t;
    FILE *md, *rtf;
    HGLOBAL g;
    UINT fmt;
    LONG st = GetWindowLong(ed, GWL_STYLE);
    if ((st & (ES_READONLY | ES_MULTILINE)) != (ES_READONLY | ES_MULTILINE)) return;
    SendMessage(ed, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
    if (b <= a || !(fmt = RegisterClipboardFormat("Rich Text Format"))) return;
    n = 3 * GetWindowTextLength(ed) + 1;                /* (NT: units of UTF-16 -- the text comes back UTF-8, up to 3 bytes each) */
    if (!(t = (char *)malloc((size_t)n))) return;
    GetWindowText(ed, t, (int)n);
    a = (DWORD)uni_offset(t, (int)a); b = (DWORD)uni_offset(t, (int)b);   /* (the selection's ends, as bytes) */
    md = tmpfile(); rtf = tmpfile();
    if (md && rtf) {
        int bol = 1;
        for (k = (long)a; k < (long)b; k++) {            /* each line indented four spaces: Markdown's code, kept as it is */
            if (t[k] == '\r') continue;
            if (bol) fputs("    ", md);
            fputc(t[k], md);
            bol = t[k] == '\n';
        }
        if (!bol) fputc('\n', md);
        rewind(md);
        if (md_to_rtf(md, rtf, "") && (n = ftell(rtf)) > 0 && (g = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, (DWORD)n + 1)) != 0) {
            char *p = (char *)GlobalLock(g);
            rewind(rtf);
            n = (long)fread(p, 1, (size_t)n, rtf); p[n] = 0;
            GlobalUnlock(g);
            if (OpenClipboard(frame)) { SetClipboardData(fmt, g); CloseClipboard(); } else GlobalFree(g);   /* (added: the text stays) */
        }
    }
    if (md) fclose(md);
    if (rtf) fclose(rtf);
    free(t);
}
void do_copy(void)
{
    HDC mf;
    HMETAFILE hm;
    HGLOBAL g;
    METAFILEPICT *mp;
    RECT rc;
    int W = 1400, H = 1000;                        /* the metafile's own units: twice a screen's (u = 2) */
    mf = CreateMetaFile(NULL);
    SetMapMode(mf, MM_ANISOTROPIC);
    SetWindowOrgEx(mf, 0, 0, NULL);
    SetWindowExtEx(mf, W, H, NULL);
    rc.left = 0; rc.top = 0; rc.right = W; rc.bottom = H;
    picture(mf, &rc, 2, 0, NULL);
    hm = CloseMetaFile(mf);
    if (!OpenClipboard(frame)) { DeleteMetaFile(hm); return; }
    EmptyClipboard();
    g = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, sizeof(METAFILEPICT));
    mp = (METAFILEPICT *)GlobalLock(g);
    mp->mm = MM_ANISOTROPIC; mp->xExt = 14000; mp->yExt = 10000; mp->hMF = hm;   /* 14 x 10 cm */
    GlobalUnlock(g);
    SetClipboardData(CF_METAFILEPICT, g);
    SetClipboardData(CF_BITMAP, net_bitmap(700, 500));
    if (wide_on()) {                                     /* NT: an enhanced metafile too -- its text Unicode (a WMF's is the code
                                                            page's), so Word gets 节理 as letters it can edit. Looked up, not
                                                            imported: Win32s exports these, but as stubs */
        typedef HDC (WINAPI *cemf_fn)(HDC, LPCWSTR, const RECT *, LPCWSTR);
        typedef HENHMETAFILE (WINAPI *close_fn)(HDC);
        HMODULE gdi = GetModuleHandle("GDI32.DLL");
        cemf_fn cemf = gdi ? (cemf_fn)GetProcAddress(gdi, "CreateEnhMetaFileW") : 0;
        close_fn cl = gdi ? (close_fn)GetProcAddress(gdi, "CloseEnhMetaFile") : 0;
        HDC e, ref;
        RECT fr;
        fr.left = 0; fr.top = 0; fr.right = 14000; fr.bottom = 10000;   /* (14 x 10 cm, in 0.01 mm) */
        if (cemf && cl && (ref = GetDC(NULL)) != 0) {
            if ((e = cemf(ref, NULL, &fr, L"StarStereo 93\0the net\0")) != 0) {
                HENHMETAFILE em;
                SetMapMode(e, MM_ANISOTROPIC);
                SetWindowOrgEx(e, 0, 0, NULL); SetWindowExtEx(e, W, H, NULL);
                SetViewportExtEx(e, MulDiv(140, GetDeviceCaps(ref, HORZRES), GetDeviceCaps(ref, HORZSIZE)),
                                 MulDiv(100, GetDeviceCaps(ref, VERTRES), GetDeviceCaps(ref, VERTSIZE)), NULL);
                picture(e, &rc, 2, 0, NULL);
                if ((em = cl(e)) != 0) SetClipboardData(CF_ENHMETAFILE, em);
            }
            ReleaseDC(NULL, ref);
        }
    }
    CloseClipboard();
    set_status("the net is on the clipboard (a picture, and a bitmap)");
}
int is_png(const char *path)                        /* the name ends .png (any case) */
{
    size_t n = strlen(path);
    return n >= 4 && path[n - 4] == '.' && (path[n - 3] | 32) == 'p' && (path[n - 2] | 32) == 'n' && (path[n - 1] | 32) == 'g';
}
/* the bitmap into a file: PNG (core/png.c: a palette when it has 256 colours or fewer, as a net has) when the name
   ends .png, else a 24-bit BMP */
static int write_bmp(const char *path, HBITMAP bm, int w, int h)
{
    BITMAPINFO bi;
    BITMAPFILEHEADER fh;
    long stride = ((long)w * 3 + 3) & ~3L, size = stride * h;
    unsigned char *px = (unsigned char *)GlobalAlloc(GMEM_FIXED, (DWORD)size);
    HDC sc;
    FILE *f;
    int ok;
    if (!px) { sprintf(msg, "no memory for a picture %d by %d: a smaller one, or close other programs", w, h); return 0; }
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 24; bi.bmiHeader.biCompression = BI_RGB;
    sc = GetDC(NULL);
    GetDIBits(sc, bm, 0, (UINT)h, px, &bi, DIB_RGB_COLORS);
    ReleaseDC(NULL, sc);
    f = file_open(path, "wb");
    if (is_png(path)) ok = f && png_write_rgb(f, w, h, px, stride, 1, 1);   /* (a DIB: blue first, the bottom row first) */
    else {
        memset(&fh, 0, sizeof fh);
        fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof bi.bmiHeader; fh.bfSize = fh.bfOffBits + (DWORD)size;
        ok = f && fwrite(&fh, sizeof fh, 1, f) == 1 && fwrite(&bi.bmiHeader, sizeof bi.bmiHeader, 1, f) == 1 && fwrite(px, 1, (size_t)size, f) == (size_t)size;
    }
    if (f && fclose(f)) ok = 0;
    GlobalFree((HGLOBAL)px);
    return ok;
}
int picture_wh(const char *p, int w, int h)         /* the figure shown, w x h (0: 1000 x 700), PNG or BMP by the name */
{
    HBITMAP bm;
    int ok;
    if (w <= 0 || h <= 0) { w = 1000; h = 700; }
    if (!(bm = net_bitmap(w, h))) {                 /* (no memory for one that size -- said, in msg: the console's png
                                                       and the dialog's status line both say it, not "couldn't write") */
        sprintf(msg, "no memory for a picture %d by %d: a smaller one, or close other programs", w, h);
        return 0;
    }
    ok = write_bmp(p, bm, w, h);
    DeleteObject(bm);
    return ok;
}
int save_picture(const char *p) { return picture_wh(p, 0, 0); }   /* the net, 1000 x 700, PNG or BMP by the name; 1 written */
void do_savebmp(void)
{
    OPENFILENAME of;
    char p[260] = "NET.PNG";
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "PNG picture (*.png)\0*.png\0Bitmap (*.bmp)\0*.bmp\0";
    of.lpstrFile = p; of.nMaxFile = sizeof p;       /* (no lpstrDefExt: the dialogs differ in which they'd add) */
    of.lpstrTitle = "Save the net as a picture";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    if (!file_dialog(&of, 1)) return;
    {   char *b = p, *s;                            /* the name's start (not nFileOffset: WIDE.C's and VISTA.C's dialogs
                                                       leave it unset), so a dot in a folder's name isn't a type */
        for (s = p; *s; s++) if (*s == '\\' || *s == '/' || *s == ':') b = s + 1;
        of.nFileOffset = (WORD)(b - p);
    }
    if (!strrchr(p + of.nFileOffset, '.') && strlen(p) + 4 < sizeof p) {   /* no type typed: the one chosen -- and the
                                                                              dialog asked about the name without it */
        FILE *f;
        strcat(p, of.nFilterIndex == 2 ? ".bmp" : ".png");
        if ((f = file_open(p, "rb")) != 0) {
            char q[300];
            fclose(f);
            sprintf(q, "%s is there already. Replace it?", p + of.nFileOffset);
            if (MessageBox(frame, q, "Save the net as a picture", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
        }
    }
    msg[0] = 0;
    set_status(save_picture(p) ? (is_png(p) ? "the net is saved as a PNG picture" : "the net is saved as a bitmap") : msg[0] ? msg : "couldn't write the picture");
}
/* the report: everything computed, with the methods and their references (core/report.c); RTF or text by the type */
void do_saverep(void)
{
    OPENFILENAME of;
    char p[260] = "REPORT.RTF", msg[300], *dot;
    if (!res_accounts()) { set_status("Nothing computed yet: run an analysis first"); return; }
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Rich Text, for Word (*.rtf)\0*.rtf\0Text (*.txt)\0*.txt\0";
    of.nFilterIndex = 1;
    of.lpstrFile = p; of.nMaxFile = sizeof p; of.lpstrDefExt = "rtf";
    of.lpstrTitle = "Save the report";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    if (!file_dialog(&of, 1)) return;
    dot = strrchr(p, '.');
    report_write(p, dot ? lstrcmpi(dot, ".txt") != 0 : of.nFilterIndex != 2, PRODUCT " for Windows", msg);
    set_status(msg);
}
/* File > Run a script: picked, then run in the console as if typed (run "PATH") -- a GCS script's form first */
void do_runscript(void)
{
    OPENFILENAME of;
    char p[260] = "", line[300];
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Scripts (*.gcs, *.scr)\0*.gcs;*.scr\0All files (*.*)\0*.*\0";
    of.lpstrFile = p; of.nMaxFile = sizeof p;
    of.lpstrTitle = "Run a script";
    of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
    if (!file_dialog(&of, 0)) return;
    scripts_ran(p);
    sprintf(line, "\"%.280s\"", p);
    con_run(line);
}
/* File > Report template: reports made by a template of yours (.GCT), or StarStereo's own -- a setting (STAR93.INI) */
void do_reptpl(void)
{
    OPENFILENAME of;
    char p[260], q[400], msg[200];
    int k;
    sprintf(q, "Reports are made by %.200s.\n\nUse a template of your own (Yes), or StarStereo's own (No)?",
            report_tpl[0] ? report_tpl : "StarStereo's own template");
    k = app_msgbox(frame, q, "Report template", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (k == IDCANCEL) return;
    if (k == IDNO) { report_tpl[0] = 0; con_echo("report template default"); set_status("Reports are made by StarStereo's own template"); return; }
    strcpy(p, report_tpl);
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Report templates (*.gct)\0*.gct\0All files (*.*)\0*.*\0";
    of.lpstrFile = p; of.nMaxFile = sizeof p;
    of.lpstrTitle = "A report template";
    of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
    if (!file_dialog(&of, 0)) return;
    if (!report_tpl_check(p, msg)) { app_msgbox(frame, msg, "Report template", MB_OK | MB_ICONEXCLAMATION); return; }
    strcpy(report_tpl, p);
    sprintf(q, "report template \"%.200s\"", p); con_echo(q);
    sprintf(q, "Reports are made by %.200s", p); set_status(q);
}
/* the net as a figure file: the dialog's file type picks the format (the engine writes it: core/export.c) */
void do_export(void)
{
    OPENFILENAME of;
    char p[260] = "NET.EPS";
    static const char *const ext[] = { "eps", "pdf", "dxf", "plt", "wmf", "pdf" };
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = frame;
    of.lpstrFilter = "Encapsulated PostScript (*.eps)\0*.eps\0PDF (*.pdf)\0*.pdf\0AutoCAD R12 DXF (*.dxf)\0*.dxf\0HP-GL plotter file (*.plt)\0*.plt\0Windows metafile (*.wmf)\0*.wmf\0"
                     "PDF/A, archival: the figure and its data (*.pdf)\0*.pdf\0";
    of.nFilterIndex = 1;
    of.lpstrFile = p; of.nMaxFile = sizeof p; of.lpstrDefExt = "eps";
    of.lpstrTitle = "Export the net";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    if (!file_dialog(&of, 1)) return;
    if (of.nFilterIndex < 1 || of.nFilterIndex > 6) of.nFilterIndex = 1;
    {   /* the name says the format when it can: B.PDF typed with the list still on EPS is a PDF (it was an EPS named
           .pdf). A name without an extension gets the list's (a 3.1 dialog doesn't change it with the file type) */
        char *dot = strrchr(p, '.'), *slash = strrchr(p, '\\'), e[8];
        int k;
        if (!dot || (slash && dot < slash)) { strcat(p, "."); strcat(p, ext[of.nFilterIndex - 1]); }
        else if (strlen(dot + 1) < sizeof e) {
            for (k = 0; dot[1 + k]; k++) e[k] = (char)(dot[1 + k] >= 'A' && dot[1 + k] <= 'Z' ? dot[1 + k] + 32 : dot[1 + k]);
            e[k] = 0;
            for (k = 0; k < 5; k++) if (!strcmp(e, ext[k]) && !(of.nFilterIndex == 6 && k == 1)) of.nFilterIndex = (DWORD)(k + 1);   /* (.pdf with PDF/A chosen: PDF/A) */
            /* (no .ps or .hpgl: a newer dialog adds the list's extension to a name whose own isn't on the list) */
        }
    }
    net_export(p, (int)of.nFilterIndex, base_name(), msg);   /* EXP_EPS 1, EXP_PDF 2, EXP_DXF 3, EXP_HPGL 4, EXP_WMF 5, EXP_PDFA 6 */
    set_status(msg);
}
void do_print(void)
{
    PRINTDLG pd;
    DOCINFO di;
    RECT rc;
    int pw, ph, u;
    memset(&pd, 0, sizeof pd);
    pd.lStructSize = sizeof pd; pd.hwndOwner = frame; pd.Flags = PD_RETURNDC | PD_NOPAGENUMS | PD_NOSELECTION;
    if (!PrintDlg(&pd)) return;
    memset(&di, 0, sizeof di);
    di.cbSize = sizeof di; di.lpszDocName = "StarStereo 93 - the net";
    pw = GetDeviceCaps(pd.hDC, HORZRES); ph = GetDeviceCaps(pd.hDC, VERTRES);
    u = GetDeviceCaps(pd.hDC, LOGPIXELSX) / 96; if (u < 1) u = 1;
    if (StartDoc(pd.hDC, &di) > 0 && StartPage(pd.hDC) > 0) {
        rc.left = pw / 12; rc.top = ph / 12; rc.right = pw - pw / 12; rc.bottom = rc.top + (rc.right - rc.left) * 7 / 10;
        picture(pd.hDC, &rc, u, 1, NULL);
        EndPage(pd.hDC); EndDoc(pd.hDC);
        set_status("the net went to the printer");
    } else set_status("the printer refused the page");
    DeleteDC(pd.hDC);
    if (pd.hDevMode) GlobalFree(pd.hDevMode);
    if (pd.hDevNames) GlobalFree(pd.hDevNames);
}
void do_report(void)
{
    char out[1600];
    stat_report(out, "\r\n");                       /* (the core's, as STAR30's) */
    tools_text("Report - " PRODUCT, out);
}
