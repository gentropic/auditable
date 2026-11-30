/*
 * REPORT.H -- the report: everything computed, written down so a reader can redo it (the GCU thread: auditable results).
 * Every account the program shows passes through report_add (STAR30's show_text, STAR93's tools_text): the latest of
 * each kind is kept, in the order they first came, each stamped with the data it was computed on -- a fingerprint
 * (CRC-32 of the dataset's rows: kind, attitude) and the count. report_write puts them in a file, plain text or RTF
 * (Word for Windows 2.0 reads it), after a header -- the program, its version, the date, the data file and its
 * fingerprint, the conventions -- and before the methods and their references, for the methods that appear. An
 * account computed on other data than the dataset now is marked so, not passed off as current.
 */
#ifndef REPORT_H
#define REPORT_H

#include "data.h"

#define MAXREP 24

/* (the accounts themselves are the results: RESULT.H, report_add there) */
unsigned long report_fingerprint(void);                  /* the active dataset's (CRC-32) */
/* the report into path: rtf 1 RTF, 0 text; who: "StarStereo 93 for Windows 1.0" and the like. 1 written; 0 (msg why) */
int  report_write(const char *path, int rtf, const char *who, char *msg);
/* the figures, numbered: 1 the net; then each chart (a rose, a histogram) as made; then the Mohr diagram, if a stress
   is held. Figure n -> what net_figure draws for it (NET.H's fig_kind, fig_res) and its name; 0: no such. An RTF report
   has them in it (Windows metafiles): the net after the heading, a chart after its own account, the Mohr diagram
   after the stress's; the text report is text only */
int  report_figure(int n, int *kind, int *ri, char *name);

#endif
