/*
 * DATA.H -- StarStereo 93's measurements and what is computed from them: the
 * rows, reading and saving them, the analysed set, its statistics and its
 * contour counts. Shared by both editions (no screen, no keyboard here).
 */
#ifndef DATA_H
#define DATA_H

#include <stdio.h>
#include "stereo.h"

#define G         40                     /* the counting grid, as wuffle's */
#ifdef STAR_WIDE                         /* STAR93: room for a name in UTF-8 (a CJK character is 3 bytes) */
#define LBL       48                     /* a label's length */
#else
#define LBL       16
#endif
#define NOVAL     (-0x7FFFFFFFL - 1)     /* an attitude not filled in yet; a number cell empty -- its NaN (GCS 1).
                                            INT_MIN: the one s32 with no negative, as NaN has no order (C89: no
                                            -0x80000000L, which a 16-bit compiler reads as an unsigned long) */
#define VINF      (0x7FFFFFFFL)          /* a number cell: +inf -- what fixmath saturates at, so saturating IS inf */
#define VNINF     (-0x7FFFFFFFL)         /* ... -inf, its negative: finite cells are symmetric, -0x7FFFFFFE .. 0x7FFFFFFE */
#define CELL_FINITE(v) ((v) != NOVAL && (v) != VINF && (v) != VNINF)

/* ---- a dataset's own columns, beside the attitude: a station, a set, a date, a depth, notes. Typed: a number is
   an integer counted in its column's decimals (a northing of 7 500 000.25 fits: no floating point, as everywhere
   here), a date is yyyymmdd, text is its own string ---- */
enum { CT_TEXT, CT_NUM, CT_DATE };
#ifdef STAR_WIDE
#define CNAME     64
#else
#define CNAME     24
#endif
#define MAXCOL    32
typedef struct { char name[CNAME]; char type, dec; } coldef;     /* dec: a number column's decimals (0..4) */
typedef union { s32 v; char *s; } cell;                        /* number, date: v (NOVAL empty); text: s (0 empty) */

/* ---- the data: one row a measurement ---- */
#define ROW_SEL   1                      /* flags: selected */
typedef struct {
    char kind;                           /* 0 plane, 1 line */
    unsigned char flags;
    s32  a1, a2;                         /* dip direction / dip, or trend / plunge (Q16.16), NOVAL if empty */
    dvec d;                              /* its pole, or the line (when a1, a2 are set) */
    char label[LBL];
    cell *x;                             /* ncols cells, or 0 when there are none */
} row;

extern row  *rows;
extern long  nrows;
extern int    ncols;                     /* the extra columns */
extern coldef *cols;
extern int   akind;                      /* what the statistics are of: 0 planes' poles, 1 lines */
extern dvec *dv;                         /* the analysed set, contiguous */
extern long  n;                          /* its size */
extern long  nplanes, nlines, skipped;
extern char  fname[260];
#ifndef FIELD_EDITION
#define HIST 200
extern char  data_hist[HIST];
extern int   data_wcol;                    /* the column weighting the statistics (Terzaghi, or the user's), -1 none */
extern s32  *dw;                          /* the analysed set's weights (Q16.16; an empty cell weighs 1), or 0: none */             /* what was done to it, in order ("untilted by 090/30; ..."): saved in the .SSD */
#endif
extern int   changed;                    /* edited since it was read or saved */
extern int   data_conv;                  /* how a plain pair is typed in: 0 dip direction/dip, 1 strike (right-hand rule)/dip */
extern void *data_undo;                  /* the active dataset's undo history (edit.c), carried along by take/give */

/* src into dst (size bytes with its 0): a UTF-8 character the size cuts dropped whole -- half of one shows as junk in
   STAR93; what isn't UTF-8 is cut where it falls, as ever (the Field Edition: always so, its bytes kept for its 64 KB) */
#ifdef FIELD_EDITION
#define text_copy(d, s, size) (strncpy((d), (s), (size) - 1), (d)[(size) - 1] = 0)
#else
void text_copy(char *dst, const char *src, unsigned size);
#endif
int  data_load(const char *path, int want, char *msg);
int  data_load_map(const char *path, int want, const int *map, char *msg);   /* columns by hand: dd, dip, type, label, strike?, kind */
int  data_read(FILE *f, int want, const int *map, char *stop, char *msg);  /* from an open file (stop: at a [section]) */
long data_write(FILE *f);                                                   /* to one; the rows written */
int  data_header(const char *path, char names[][CNAME], int max);         /* a file's column names (0: no header) */
#ifndef FIELD_EDITION
int  data_first_numbers(const char *path, int *isnum, int max);           /* which columns hold numbers (the first row's) */
#endif
int  data_save(const char *path, char *msg);
int  data_save_eu(const char *path, char *msg);
long data_write_as(FILE *f, char sep, char dec, int selonly);   /* data_write's rows with another separator and decimal
                                                                   mark (the clipboard: a tab, Windows' own); selonly: the selected rows only */  /* the same as pt-BR/EU Excel writes it: ';' and decimal commas */
void data_new(void);
long data_insert(long at, int kind);     /* an empty row after `at` (-1: at the top); its index */
void data_delete(long r);
void data_set(long r, s32 a1, s32 a2);   /* fill in a row's attitude */
int  data_valid(const row *w);
void data_refresh(void);                 /* after any change: the analysed set, the counts */

/* the extra columns. Every row always has ncols cells. */
int  col_add(int at, const char *name, int type, int dec);       /* a new empty column at `at` (ncols: last); 0: no room */
void col_delete(int c);
void cell_clear(row *w, int c);                                  /* empty (a text's string freed) */
int  cell_put(row *w, int c, const char *text);                  /* from what was typed or read: 0 if it doesn't fit the type */
void cell_text(char *s, int size, const row *w, int c);          /* for showing and saving ("" when empty) */
int  parse_date(const char *s, s32 *ymd);                        /* 2026-11-28, 28/11/2026, 28.11.1991 -> 20261128 */
int  num_word(const char *s, s32 *v);                             /* a number cell's words: inf, -inf, nan (NOVAL); 0 if not one */
int  parse_num(const char *s, int dec, s32 *v);                  /* "12.5" in `dec` decimals -> 1250 (dec 2); 0: not one */
int  num_decimals(const char *s);                                /* how many decimals a typed number has (-1: not a number) */

/* ---- the analysis ---- */
extern st_eigen E;
extern s32  K, rbar;
extern int  Kinf;
extern dvec mean;
#ifdef FIELD_EDITION
extern long *counts;                     /* 1.9: made the first time it contours (0 till then: nothing spent on it) */
#define HAVE_COUNTS (counts != 0)
#define COUNTS_SIZE ((size_t)G * G * sizeof(long))
#else
#define CNT_MAX 16460                    /* the most a count holds: the lattice's largest (LATTICE.H's LAT_NODES_MAX) */
extern long counts[CNT_MAX];             /* the square grid's G x G, row by row, or the lattice's nodes (cnt_grid) */
#define HAVE_COUNTS 1
#define COUNTS_SIZE ((size_t)CNT_MAX * sizeof(long))
#endif
extern int  dirty, cdirty;               /* the statistics / the counts are stale */
extern int  cnt_method, cnt_proj;        /* what the counts were last computed for */
#ifndef FIELD_EDITION
extern s32  cnt_kappa;                   /* the kernel density's kappa (method 5), Q16.16, cross-validated */
extern int  cnt_lattice;                 /* the document's counting: 0 the square grid (an older document's), else on the
                                            sphere, a lattice of that many nodes (LATTICE.H; a new document's: LAT_DEFAULT) */
#define CNT_WANT(m) ((m) == 3 ? 0 : cnt_lattice)   /* (the right dihedra: always the square grid) */
extern int  cnt_grid;                    /* what they were counted on: 0 the square grid, else the lattice of that many
                                            nodes inside the rim (LATTICE.H) -- the same in any projection */
extern int  cnt_shift;                   /* the exponential kernels' counts shifted right by this many bits (0 but past a
                                            million directions under a kernel: a node's sum would outgrow the tracing's
                                            Q16.16); the thresholds (net.c) shifted to match */
#define CNT_FRAC(m) ((m) == 4 || (m) == 5 ? 8 : 0)   /* the counts' fraction bits: the exponential kernels' are in 256ths */
#else
#define CNT_FRAC(m) 0
#endif
void analyse(void);
/* the counts for a contour method (1 Kamb, 2 one per cent), on a projection, a row at a time; `progress`
   (may be null) hears (done, of) every row (every few, in 1.9) -- kernel density's cross-validation first */
void data_count(int method, int proj, void (*progress)(void *ctx, int done, int of), void *ctx);
#ifndef FIELD_EDITION
/* a count's progress where its caller gave none (the net drawn, in StarStereo 93): (0, 1) as it starts, (done, of) as
   it goes, (-1, 0) at its end. Setting data_cancel from it stops the count: the counts stay stale (cdirty), and the
   layer being drawn has its contours turned off (doc.c) rather than counted again */
extern void (*data_progress)(int done, int of);
extern int data_cancel;
/* a count's work on several threads, where the program has them (DATA.C says how); data_threads: how many */
extern int (*data_parallel)(long items, void (*work)(void *ctx, long item, int slot), void *ctx,
                            void (*progress)(void *pctx, int done, int of), void *pctx, int base, int of);
extern int data_threads;
#endif
/* the developers' timing log (STARLOG), where the program keeps one: each count, its method, as it starts ('<') and ends ('>') */
extern void (*data_log)(const char *what, int method, int edge);

/* ---- the active dataset as a value: several datasets live in a document (doc.c) and take turns being the active
   one -- the globals above. take: the active one into s, the globals left empty (a new file can be read); give: s
   becomes the active one (the counts come along when they are still good for (method, proj)) ---- */
typedef struct {
    row *rows; long nrows, cap, nplanes, nlines, skipped;
    int akind, changed;
    int ncols; coldef *cols;
    int conv;
    void *undo;                           /* the dataset's undo history (edit.c's; data.c only carries it) */
    char fname[260];
#ifndef FIELD_EDITION
    char hist[HIST];
    int wcol;
#endif
    long *counts;                         /* G*G, or null: the contour counts as last computed, and for what */
    int cmethod, cproj, cvalid;
#ifndef FIELD_EDITION
    s32 ckappa;                           /* (the kernel density's kappa, for those counts) */
    int cshift, cgrid;                    /* (and their shift, and their grid) */
#endif
} data_state;
void data_take(data_state *s);
void data_give(const data_state *s);
void data_keep_counts(data_state *s, int method, int proj);   /* the counts just computed, into s's cache */
void data_free(data_state *s);           /* a dataset kept as a value: its rows, cells, columns, history, counts freed */
extern void (*data_undo_free)(void *);   /* how a history is freed (edit.c sets it; 0 when there is no edit.c) */

/* ---- numbers without floating point ---- */
void fdeg(char *s, s32 q16, int width);              /* "047" */
void fdec(char *s, s32 v, int shift, int dec);       /* "0.5883" */
void fval(char *s, s32 q16);                         /* "147.7", "64.85" -- as few decimals as it needs */
void fatt(char *s, const dvec *v, int plane);        /* "047/53" */
int  lower_eq(const char *a, const char *b);
int  data_split(char *line, char **f, int max);      /* a line's fields, as the reader splits them (in place) */

#endif
