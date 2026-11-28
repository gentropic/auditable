/*
 * DATA.H -- StarStereo 93's measurements and what is computed from them: the
 * rows, reading and saving them, the analysed set, its statistics and its
 * contour counts. Shared by both editions (no screen, no keyboard here).
 */
#ifndef DATA_H
#define DATA_H

#include "stereo.h"

#define G         40                     /* the counting grid, as wuffle's */
#define LBL       16                     /* a label's length */
#define NOVAL     (-0x7FFFFFFFL)         /* an attitude not filled in yet */

/* ---- the data: one row a measurement ---- */
typedef struct {
    char kind;                           /* 0 plane, 1 line */
    s32  a1, a2;                         /* dip direction / dip, or trend / plunge (Q16.16), NOVAL if empty */
    dvec d;                              /* its pole, or the line (when a1, a2 are set) */
    char label[LBL];
} row;

extern row  *rows;
extern long  nrows;
extern int   akind;                      /* what the statistics are of: 0 planes' poles, 1 lines */
extern dvec *dv;                         /* the analysed set, contiguous */
extern long  n;                          /* its size */
extern long  nplanes, nlines, skipped;
extern char  fname[80];
extern int   changed;                    /* edited since it was read or saved */

int  data_load(const char *path, int want, char *msg);
int  data_save(const char *path, char *msg);
void data_new(void);
long data_insert(long at, int kind);     /* an empty row after `at` (-1: at the top); its index */
void data_delete(long r);
void data_set(long r, s32 a1, s32 a2);   /* fill in a row's attitude */
int  data_valid(const row *w);
void data_refresh(void);                 /* after any change: the analysed set, the counts */

/* ---- the analysis ---- */
extern st_eigen E;
extern s32  K, rbar;
extern int  Kinf;
extern dvec mean;
extern long counts[G * G];
extern int  dirty, cdirty;               /* the statistics / the counts are stale */
extern int  cnt_method, cnt_proj;        /* what the counts were last computed for */
void analyse(void);
/* the counts for a contour method (1 Kamb, 2 one per cent), on a projection, a row at a time; `progress`
   (may be null) hears (done, of) every few rows */
void data_count(int method, int proj, void (*progress)(void *ctx, int done, int of), void *ctx);

/* ---- the active dataset as a value: several datasets live in a document (doc.c) and take turns being the active
   one -- the globals above. take: the active one into s, the globals left empty (a new file can be read); give: s
   becomes the active one (the counts come along when they are still good for (method, proj)) ---- */
typedef struct {
    row *rows; long nrows, cap, nplanes, nlines, skipped;
    int akind, changed;
    char fname[80];
    long *counts;                         /* G*G, or null: the contour counts as last computed, and for what */
    int cmethod, cproj, cvalid;
} data_state;
void data_take(data_state *s);
void data_give(const data_state *s);
void data_keep_counts(data_state *s, int method, int proj);   /* the counts just computed, into s's cache */

/* ---- numbers without floating point ---- */
void fdeg(char *s, s32 q16, int width);              /* "047" */
void fdec(char *s, s32 v, int shift, int dec);       /* "0.5883" */
void fval(char *s, s32 q16);                         /* "147.7", "64.85" -- as few decimals as it needs */
void fatt(char *s, const dvec *v, int plane);        /* "047/53" */
int  lower_eq(const char *a, const char *b);

#endif
