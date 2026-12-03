/* COMMAND.H -- the command language past STAR19's (COMMAND.C): STAR30's verbs, STAR93's console's. A program fills
   CMDH before the first line and reads the answer in its msg. */
#ifndef COMMAND_H
#define COMMAND_H

#include "data.h"
#include "kin.h"
#include "unc.h"
#include "rose.h"
#include "layerops.h"
#include "ocdata.h"

#define CMD_NOT (-1000)                          /* a program's verb hook: not one of its verbs */
typedef struct {
    char *msg; int msgsz;                        /* the answer, a line */
    void (*text)(const char *title, const char *text);   /* an account shown (and kept: report_add) */
    void (*columns)(void);                       /* the table gained a column (or lost one) */
    void (*replaced)(void);                      /* a new layer made from the data in view (a core log's planes, the data
                                                    turned): STAR30 keeps only it, STAR93 the whole document */
    int  (*verb)(int stage, const char *w, char **p);   /* its own verbs: 0 before the shared ones, 1 after them, 2 last;
                                                    CMD_NOT if w isn't one */
    const char *product, *engine, *who;          /* the report's heading lines; who: "product, engine" */
    int batch;                                   /* no screen: nothing asked (no "keep the changes?") */
} cmd_host;
extern cmd_host cmdh;

int  cmd_run(char *line);                        /* one line; -1: quit */
void cmd_say(const char *s);
void cmd_no(const char *s);                     /* the line refused, and why: cmd_failed set */
extern int cmd_failed;                           /* the last line was refused (cmd_no, or CMDLINE.C's cl_refused) */
void cmd_report(char *out);
int  cmd_figure(int n, int *kind, int *ri, char *name);   /* figure n (1 the net, then the charts, then the Mohr diagram):
                                                            NET.H's fig_kind / fig_res for it, and its name; 0: none */
int  cmd_png(char *p, int (*write)(const char *file, int w, int h), int sized);   /* png FILE [figure N] [W H], by the
                                                            edition's picture writer (w, h 0: its own size); 0, said or refused */

/* the halves the menus share with the verbs */
extern kin_spec cmd_kspec;
extern unc_spec cmd_uspec;
extern dvec cmd_fold_axis;
extern int cmd_have_fold;
int  cmd_core_cols(oc_spec *sp);
int  cmd_core_dir(oc_spec *sp, const char *in);
void cmd_core_make(oc_spec *sp);
void cmd_geo(int op, const char *const ip[3]);
void cmd_fold(void);
void cmd_blind(const char *h, const char *al);
void cmd_sets(int how, int want);
void cmd_rotate(rot_spec *R);
int  cmd_typed_dir(const char *t, int line, dvec *v, s32 *a1, s32 *a2);
int  cmd_unc(const unc_spec *s, int clouds);
int  cmd_rose(const rose_spec *s, int hist);
int  cmd_kin(const kin_spec *s, int show);
int  cmd_kin_mode(const char *a);

#endif
