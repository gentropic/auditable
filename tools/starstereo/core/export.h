/*
 * EXPORT.H -- the net (and its panel) as a figure file: EPS, PDF 1.0, DXF R12,
 * HP-GL, and a Windows metafile (WMF: not in 1.9's module). Both editions: the DOS
 * one from its batch switches, the Windows one from File > Export the net.
 */
#ifndef EXPORT_H
#define EXPORT_H

#include "net.h"
#include "ttf.h"

enum { EXP_EPS = 1, EXP_PDF, EXP_DXF, EXP_HPGL, EXP_WMF, EXP_PDFA };   /* (PDFA: an archival PDF, PDF/A-3B: every font embedded, the data inside as its source) */

/* the figure of what is shown now, into path; 1 if written. name: the title (the data file's name) */
int net_export(const char *path, int fmt, const char *name, char *msg);
long helv_advances(const char *s, int th, int *dx);   /* Arial's (= Helvetica's) advances at em th, each into dx (0: just the sum) */
/* fonts for the letters Helvetica hasn't -- Chinese, Greek, an emoji: the k-th of them (k from 0) into src, 1; 0 when
   there are no more; called with -1 - k when the figure is done with font k (its source let go). STAR93 sets it
   (Windows' fonts, through GetFontData); 0: none -- those letters are a ? */
#define EXP_NFONT 10
extern int (*exp_font)(int k, ttf_src *src);
/* the sRGB colour profile an archival PDF declares its colours by (PDF/A's output intent): malloc'd bytes into *icc, their
   count (0: none -- no archival PDF then). STAR93 sets it: the profile Windows has (its own, not one of ours) */
extern long (*exp_icc)(unsigned char **icc);

#endif
