/*
 * FONTS.C -- Windows' fonts for the figure files' letters Helvetica hasn't (EXPORT.H's exp_font): Chinese, Japanese,
 * Korean, Greek and Cyrillic past WinAnsi, Indian scripts, symbols, an emoji's outline. Each is read through
 * GetFontData, a table at a time -- a .TTF, or a face of a .TTC alike -- from a font selected into a memory DC; TTF.C
 * cuts it down to what the figure uses and the PDF embeds that. A face this Windows hasn't is passed over (Windows'
 * font mapper would hand back another: its name is checked). In the order a figure looks for a letter: the first
 * that has it is taken.
 * A part of StarStereo 93 for Windows.
 */
#include <string.h>
#include "app.h"
#include "export.h"

static const char *const FACES[EXP_NFONT] = {
    "Arial", "Segoe UI", "Microsoft YaHei", "SimSun", "Yu Gothic", "MS Gothic", "Malgun Gothic", "Nirmala UI",
    "Segoe UI Symbol", "Segoe UI Emoji" };
typedef struct { HDC dc; HFONT font, old; } wfont;
static wfont F[EXP_NFONT];

static long wf_read(void *ctx, ttag tag, unsigned long off, void *buf, unsigned long len)
{
    wfont *w = (wfont *)ctx;
    DWORD t = (DWORD)((tag >> 24) | ((tag >> 8) & 0xFF00UL) | ((tag << 8) & 0xFF0000UL) | (tag << 24)), r;   /* (GetFontData's tag: little-endian) */
    if (!w || !w->dc) return -1;
    r = GetFontData(w->dc, t, (DWORD)off, buf, buf ? (DWORD)len : 0);
    return r == GDI_ERROR ? -1 : (long)r;
}
static long wf_none(void *ctx, ttag tag, unsigned long off, void *buf, unsigned long len)
{
    (void)ctx; (void)tag; (void)off; (void)buf; (void)len;
    return -1;
}
static void let_go(int k)
{
    if (!F[k].dc) return;
    SelectObject(F[k].dc, F[k].old); DeleteObject(F[k].font); DeleteDC(F[k].dc);
    memset(&F[k], 0, sizeof F[k]);
}
static int win_font(int k, ttf_src *src)
{
    char got[LF_FACESIZE];
    const char *p;
    char *o;
    if (k < 0) { if (-1 - k < EXP_NFONT) let_go(-1 - k); return 0; }
    if (k >= EXP_NFONT) return 0;
    memset(src, 0, sizeof *src);
    src->read = wf_none;                                 /* (until it is found: a face not here reads as nothing) */
    let_go(k);
    if (!(F[k].dc = CreateCompatibleDC(NULL))) return 1;
    F[k].font = CreateFont(-100, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, FACES[k]);
    if (!F[k].font) { DeleteDC(F[k].dc); F[k].dc = 0; return 1; }
    F[k].old = (HFONT)SelectObject(F[k].dc, F[k].font);
    got[0] = 0;
    GetTextFace(F[k].dc, sizeof got, got);
    if (lstrcmpi(got, FACES[k])) { let_go(k); return 1; }   /* (another face handed back: this one isn't here) */
    src->ctx = &F[k]; src->read = wf_read;
    for (p = FACES[k], o = src->name; *p && o < src->name + sizeof src->name - 1; p++)
        if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9')) *o++ = *p;
    *o = 0;
    return 1;
}
void fonts_icc_init(void);
void fonts_init(void) { exp_font = win_font; fonts_icc_init(); }

/* ---- the sRGB profile an archival PDF declares its colours by (EXPORT.H's exp_icc): the one Windows keeps in its
   colour folder (Windows 95 and NT 4 on) -- its own, embedded as a profile is meant to be; StarStereo ships none ---- */
#include <stdio.h>
#include <stdlib.h>
#include "fileio.h"
static long win_icc(unsigned char **icc)
{
    char p[MAX_PATH + 64];
    FILE *f;
    long n;
    *icc = 0;
    if (!GetSystemDirectory(p, MAX_PATH)) return 0;
    strcat(p, "\\spool\\drivers\\color\\sRGB Color Space Profile.icm");
    if (!(f = file_open(p, "rb"))) return 0;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
    if (n < 128 || n > 1048576L || !(*icc = (unsigned char *)malloc((size_t)n))) { fclose(f); return 0; }
    if ((long)fread(*icc, 1, (size_t)n, f) != n) { free(*icc); *icc = 0; n = 0; }
    fclose(f);
    return n;
}
void fonts_icc_init(void) { exp_icc = win_icc; }
