/*
 * FONTDIR.C -- fonts from files, for the figure files' letters past Helvetica (EXPORT.H's exp_font), where the program
 * can't ask an operating system for them: StarStereo 3.0 on DOS. DOS has no fonts, but the disk it runs on often
 * has Windows' -- Windows 3.1 kept its TrueType fonts in WINDOWS\SYSTEM (ARIAL.TTF), Windows 95 and since in
 * WINDOWS\FONTS, and a DOS box under Windows says where (WINDIR); or the fonts can be put beside the program, or in
 * a FONTS folder there. The same faces as StarStereo 93's (WIN/FONTS.C), by their files' names, in its order; a .TTC
 * is read as its first face (MSYH.TTC: Microsoft YaHei). TTF.C reads them a table at a time: nothing large held.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "export.h"

/* each face: its files (the first found is taken), and its name for the PDF */
static const struct { const char *files[2], *name; } FACE[EXP_NFONT] = {
    { { "ARIAL.TTF", 0 }, "Arial" }, { { "SEGOEUI.TTF", 0 }, "SegoeUI" }, { { "MSYH.TTC", "MSYH.TTF" }, "MicrosoftYaHei" },
    { { "SIMSUN.TTC", "SIMSUN.TTF" }, "SimSun" }, { { "YUGOTHM.TTC", "YUGOTHIC.TTF" }, "YuGothic" },
    { { "MSGOTHIC.TTC", 0 }, "MSGothic" }, { { "MALGUN.TTF", 0 }, "MalgunGothic" }, { { "NIRMALA.TTC", "NIRMALA.TTF" }, "NirmalaUI" },
    { { "SEGUISYM.TTF", 0 }, "SegoeUISymbol" }, { { "SEGUIEMJ.TTF", 0 }, "SegoeUIEmoji" } };
#define NDIR 6
static char dirs[NDIR][200];
static int ndirs;

static long none(void *ctx, ttag tag, unsigned long off, void *buf, unsigned long len)
{
    (void)ctx; (void)tag; (void)off; (void)buf; (void)len;
    return -1;
}
static void add_dir(const char *d, const char *sub)
{
    size_t n;
    if (!d || !*d || ndirs == NDIR || strlen(d) + strlen(sub) + 2 >= sizeof dirs[0]) return;
    strcpy(dirs[ndirs], d);
    n = strlen(dirs[ndirs]);
    if (n && dirs[ndirs][n - 1] != '\\' && dirs[ndirs][n - 1] != '/') strcat(dirs[ndirs], "\\");
    strcat(dirs[ndirs], sub);
    ndirs++;
}
static int file_font(int k, ttf_src *src)
{
    int d, f;
    if (k < 0) { if (src->ctx) ttf_file_close(src); return 0; }   /* (the figure done with it: its file closed) */
    if (k >= EXP_NFONT) return 0;
    for (f = 0; f < 2 && FACE[k].files[f]; f++)
        for (d = 0; d < ndirs; d++) {
            char p[260];
            sprintf(p, "%s%s", dirs[d], FACE[k].files[f]);
            if (ttf_file_src(src, p)) { strcpy(src->name, FACE[k].name); return 1; }
        }
    memset(src, 0, sizeof *src);
    src->read = none;                                    /* (this face isn't on the disk: the next is tried) */
    return 1;
}

/* the folders looked in, the program's own first (exe: its path, argv[0]); exp_font set to them */
void fontdir_init(const char *exe)
{
    char own[200];
    const char *w = getenv("WINDIR"), *b;                /* (a DOS box under Windows sets it lower-case: windir) */
    if (!w) w = getenv("windir");
    ndirs = 0;
    own[0] = 0;
    if (exe && (b = strrchr(exe, '\\')) != 0 && (size_t)(b - exe) < sizeof own - 1) { memcpy(own, exe, (size_t)(b - exe)); own[b - exe] = 0; }
    if (own[0]) { add_dir(own, ""); add_dir(own, "FONTS\\"); }
    if (w) { add_dir(w, "FONTS\\"); add_dir(w, "SYSTEM\\"); }
    if (!w || strcmp(w, "C:\\WINDOWS")) { add_dir("C:\\WINDOWS", "FONTS\\"); add_dir("C:\\WINDOWS", "SYSTEM\\"); }
    exp_font = file_font;
}
