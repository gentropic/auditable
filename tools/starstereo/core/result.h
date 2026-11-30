/*
 * RESULT.H -- results as things in the document: every analysis the program has done, kept -- under the dataset it was
 * done on, several of a kind, each with the settings it was done with, the account it gave, the user's notes, and
 * whether it is drawn on the net. The workspace's tree shows them; the report is written from them; the .SSD keeps them.
 *
 *   drawn kinds (a slope, a rose, a histogram, uncertainty) carry a PAYLOAD -- what the drawing needs, computed -- and
 *   are computed again from their settings when a document is opened;
 *   the others (the statistics, sets, faults, the stress, phases, tendency, spacing, compare) are ACCOUNTS: text only,
 *   kept as given, and kept honest by the fingerprint.
 * Every result is stamped with the data it was computed on: its dataset's fingerprint (CRC-32 of each row's kind and
 * attitude) and row count. When the dataset no longer matches, the result is STALE -- said so wherever it is shown.
 */
#ifndef RESULT_H
#define RESULT_H

#include "data.h"
#include "kin.h"
#include "rose.h"
#include "unc.h"

enum { RK_TEXT, RK_KIN, RK_ROSE, RK_HIST, RK_UNC };

typedef struct {
    int  kind;                           /* RK_ */
    int  uid;                            /* its own number, for as long as it lives (indices shift when one goes): a tab names it */
    int  ds;                             /* the document's dataset (DOC.H; -1: the one there is) */
    char title[40];                      /* the account's heading: "Kinematic analysis", "Statistics" ... */
    char name[40];                       /* the short label: "Slope 135/60", "Rose: strike" */
    unsigned long fp;                    /* its dataset's fingerprint, and rows, when it was computed */
    long rows;
    int  shown;                          /* drawn on the net (the drawn kinds) */
    int  omit;                           /* left out of the report (the user's choice; 0: in it) */
    int  mode;                           /* RK_KIN: the mode drawn (KM_); RK_UNC: 1 the answers' clouds, 2 and each reading's */
    char *text;                          /* the account (malloc'd; 0: none yet) */
    char *notes;                         /* the user's (malloc'd; 0: none) */
    char script[120];                    /* the GCS script that made its account, with its parameters' values ("" by hand) */
    union { kin_spec kin; rose_spec rose; unc_spec unc; } spec;
    void *pay;                           /* the payload: kin_result, rose_result, unc_result (malloc'd) */
} result;

#define MAXRES 48
extern result results[MAXRES];
extern int nres;
extern int res_made;
extern char res_script[120];             /* while a GCS script runs: its name and parameters (GCS.H), stamped on each account it makes */
/* told when a result's account changes (what 1) or a result goes (what 0) -- by its uid (STAR93: its tab) */
extern void (*res_hook)(int what, int uid);                     /* the result the last stat_kinematic / stat_rose / stat_uncertainty made or redid */
/* the result for these settings on the active dataset: the one there is (its payload freed, to be computed again),
   or a new one. -1: no room */
int  res_for(int kind, const void *spec, const char *title);
extern int res_into;                     /* set: the next res_for of its kind computes into that result, whatever the settings
                                            (STAR93's Properties > Apply); taken once */

int  res_new(int kind, const char *title);               /* appended, of the active dataset, stamped; the index, or -1 */
void res_text(int i, const char *text);                  /* its account (copied) */
void res_notes(int i, const char *notes);                /* its notes (copied; "" or 0: none) */
void res_remove(int i);
void res_clear(void);                                    /* all of them (a new document) */
void res_dataset_gone(int ds);                           /* a dataset removed: its results go, the later ones renumbered */
void res_detached(int ds);                               /* the document dissolved, ds left as the one dataset: its results kept (ds -1) */
void res_free_pay(int i);
int  res_latest(int kind);                               /* the newest of a kind (-1: none) */
int  res_shown(int kind, int from);                      /* the first shown of a kind at or after from (-1: none) */
extern int res_charts_many;              /* 0: one chart shown at a time, in the net's place (STAR30); 1: each its own (STAR93's tabs) */
void res_show_only(int i);                               /* i shown, the others of its kind hidden (a chart: every chart) */
int  res_chart(void);                                    /* the chart in the net's place: a shown rose or histogram (-1) */
void res_hide_charts(void);                              /* the net back (the Mohr diagram shown, or the chart turned off) */
int  res_accounts(void);                                 /* how many results have an account (for the report) */
int  res_report_order(int *out);                         /* the results the report has (an account, not left out), in the
                                                            tree's order -- each layer's in turn, then any of no dataset;
                                                            with no layers (STAR30) as they were made. out: MAXRES */
int  res_stale(int i);                                   /* its dataset no longer the data it was computed on */
unsigned long res_fingerprint(int ds);                   /* a dataset's (DOC.H: the active one's for -1) */
int  res_same_title(const char *a, const char *b);
/* an account the program showed: kept -- attached to its result if it has one (same title, same dataset, the same
   text), else as a text result of that title (the latest replacing the one before) */
void report_add(const char *title, const char *text);

#endif
