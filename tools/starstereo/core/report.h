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
/* ... made by a template (.GCT, GCS.H gcs_template) of the user's; tpl 0: the built-in one (REPORT_GCT). report_error
   has a template's error whole (msg its first line) */
int  report_write_with(const char *path, int rtf, const char *who, const char *tpl, int form, char *msg);   /* form: its params asked */
extern const char REPORT_GCT[];
extern char report_tpl[260];                             /* the template report_write uses ("": REPORT_GCT) -- a setting */
int  report_tpl_check(const char *path, char *msg);      /* 1: a template (there, .gcs 1 first); 0, msg why */
extern char report_error[1200];

/* what a template has while it makes a report (GCS_SS.C's md() head() code() figure() results() references() report):
   Markdown pieces (malloc'd, lines ending \n), the figures, the references, the heading's facts */
extern int report_writing;
extern const char *report_who;
char *report_md(const char *s);                          /* text as text: Markdown's marks escaped */
char *report_head(int level, const char *s);             /* a heading: underlined (1 =, 2 -), or ### */
char *report_code(const char *s);                        /* an account: its lines indented four (a code block) */
int  report_figure_md(int n, char *out);                 /* figure n's picture line (RTF), out 120; 0: none ("" in text) */
int  report_figures_after(int ri, int *list, int max);   /* the figures under result ri's account */
int  report_fig_file(const char *path);                  /* one of the figure files being written beside the report */
int  report_refs(const char **out);                      /* the references, in order (out: room for 64) */
const char *report_contour(char *t);                     /* the contouring's name; 0: none */
const char *report_date(char *t);                        /* when written; 0: no clock */
const char *report_file(void);                           /* the data's name, or (untitled) */
/* the figures, numbered: 1 the net; then each chart (a rose, a histogram) as made; then the Mohr diagram, if a stress
   is held. Figure n -> what net_figure draws for it (NET.H's fig_kind, fig_res) and its name; 0: no such. An RTF report
   has them in it (Windows metafiles): the net after the heading, a chart after its own account, the Mohr diagram
   after the stress's; the text report is text only */
int  report_figure(int n, int *kind, int *ri, char *name);

#endif
