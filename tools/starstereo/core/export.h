/*
 * EXPORT.H -- the net (and its panel) as a figure file: EPS, PDF 1.0, DXF R12,
 * HP-GL, and a Windows metafile (WMF: not in 1.9's module). Both editions: the DOS
 * one from its batch switches, the Windows one from File > Export the net.
 */
#ifndef EXPORT_H
#define EXPORT_H

#include "net.h"

enum { EXP_EPS = 1, EXP_PDF, EXP_DXF, EXP_HPGL, EXP_WMF };

/* the figure of what is shown now, into path; 1 if written. name: the title (the data file's name) */
int net_export(const char *path, int fmt, const char *name, char *msg);
long helv_advances(const char *s, int th, int *dx);   /* Arial's (= Helvetica's) advances at em th, each into dx (0: just the sum) */

#endif
