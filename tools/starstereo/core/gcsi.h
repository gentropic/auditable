/* GCSI.H -- GCS's insides, shared by its parts: GCS_VAL.C (values), GCS_PARSE.C (reading a script), GCS_RUN.C (running
   it), GCS_LIB.C (the library), GCS_SS.C (StarStereo: its commands, the functions that are their twins, layers) */
#ifndef GCSI_H
#define GCSI_H

#include <setjmp.h>
#include "gcs.h"
#include "dec.h"

/* ---- values ---- */
enum { T_NOTHING, T_NUM, T_TEXT, T_BOOL, T_PLANE, T_LINE, T_LIST, T_REC, T_TABLE };
typedef struct gobj gobj;
typedef struct {
    unsigned char t;
    unsigned char path;                   /* a text that came in as a parameter: a file the script may name anywhere */
    union { dec n; int b; gobj *o; struct { dec a1, a2; } att; } u;   /* att: plane dip direction/dip, line trend/plunge */
} gval;

struct gobj { long refs; int kind; };
typedef struct { long refs; int kind; long len; char s[1]; } gtext;              /* UTF-8, len bytes, NUL after */
typedef struct { long refs; int kind; long n, cap; gval *v; } glist;
typedef struct { long refs; int kind; int n, cap; const char **k; gval *v; } grec;   /* names interned, as written */
typedef struct { long refs; int kind; int nc; long nr; const char **names; gval *c; } gtable;   /* row-major nr x nc */

extern const gval G_NOTHING;
void   gv_ref(const gval *v);             /* one more owner */
void   gv_drop(gval *v);                  /* one fewer (freed at none); v left as nothing */
gval   gv_num(const dec *d);
gval   gv_int(long v);
gval   gv_bool(int b);
gval   gv_text(const char *s, long len);  /* copied (len < 0: strlen) */
gval   gv_att(int line, const dec *a1, const dec *a2);   /* normalised: an azimuth to 0..360 */
glist *gl_new(long cap);
gval   gv_list(glist *l);                 /* (takes the reference) */
void   gl_push(glist *l, gval v);         /* (takes v) */
grec  *gr_new(int cap);
gval   gv_rec(grec *r);
void   gr_set(grec *r, const char *name, gval v);   /* (takes v; replaces a field of that name, any case) */
gval  *gr_get(grec *r, const char *name); /* 0: no such field */
gtable *gt_new(int nc, long nr);          /* (cells nothing) */
gval   gv_table(gtable *t);
gval   gt_row(gtable *t, long i);         /* the row as a record, with `row` (i + 1) */
gval   gt_col(gtable *t, int c);          /* a column as a list */
int    gt_colof(gtable *t, const char *name);   /* -1: none */
gobj  *gv_unique(gval *v);                /* the list / record behind v, copied first if shared (copy on write) */
const char *gv_s(const gval *v);          /* a text's bytes */
long   gv_len(const gval *v);             /* a text's bytes */
const char *gv_type(const gval *v);       /* "a number", "a text" ... for messages */
const char *intern(const char *s);        /* one copy of each name, as written (case kept) */
int    name_eq(const char *a, const char *b);   /* names: any case */

/* text */
long   u8_count(const char *s, long len);            /* characters */
long   u8_offset(const char *s, long len, long ch);  /* the byte at character ch (len past the end) */
int    u8_next(const char *s, long len, long *i);    /* the code point at *i, *i past it; -1 at the end */
int    u8_put(char *o, long cp);                     /* bytes written */
int    u8_valid(const char *s, long len);
char  *cp1252_to_u8(const char *s, long len, long *outlen);   /* malloc'd */
gval   tx_nfc(const char *s, long len);              /* canonical composition (Latin letters with their marks) */
int    tx_equal(const gval *a, const gval *b);       /* the same text, composed or not */
int    tx_order(const gval *a, const gval *b);       /* the written-down order (Appendix B): -1 0 1 */
gval   tx_upper(const gval *v, int up);

/* to text: the print form (numbers to 10 digits), and text() (numbers exactly) */
typedef struct { char *s; long n, cap; } sbuf;
void   sb_add(sbuf *b, const char *s, long len);    /* len < 0: strlen */
void   sb_free(sbuf *b);
void   gv_show(sbuf *b, const gval *v, int exact, int quoted);   /* quoted: a text inside a list or record */
void   att_text(char *s, const gval *v, int exact);
int    gv_equal(const gval *a, const gval *b);       /* = (deep; planes and lines as orientations) */

/* ---- reading a script: the tree ---- */
enum {
    N_LIT, N_VAR, N_LIST, N_REC, N_UNARY, N_BIN, N_FIELD, N_INDEX, N_SLICE, N_CALL, N_INTERP, N_ARG,
    S_ASSIGN, S_PARAM, S_IF, S_FOR, S_EACH, S_WHILE, S_BREAK, S_CONTINUE, S_WITH, S_SUB, S_FUNC, S_RETURN,
    S_PRINT, S_ASSERT, S_USE, S_STOP, S_CMD, S_CALL, S_SEED, S_NOP, S_EMIT, S_STRICT,
    N_COMP                                /* [x for each x in xs if ...], [i for i = 1 to n]: c the item, name the loop's, a the
                                             list (op 0) or the start (op 1), b the end, els the step, body the if */
};
enum { O_OR = 1, O_AND, O_NOT, O_EQ, O_NE, O_LT, O_LE, O_GT, O_GE, O_CAT, O_ADD, O_SUB, O_MUL, O_DIV, O_MOD, O_IDIV, O_NEG, O_POW };
typedef struct gnode gnode;
struct gnode {
    short k, op;
    int line, col;
    gval v;                               /* N_LIT's value; S_CMD and N_INTERP's text pieces */
    const char *name;                     /* a name (interned); a call's: "csv.read", "st.name" */
    gnode *a, *b, *c;                     /* operands, by kind */
    gnode *body, *els;                    /* a block's statements; else (an elseif is an S_IF there) */
    gnode *next;                          /* the next statement, item, argument, part */
    int quoted;                           /* S_CMD's part: inside quotes when it was written */
    const char *file;                     /* the script it came from (messages) */
    gnode *all;                           /* every node a script made, chained (freed with it) */
};
typedef struct gdef { const char *name; int func; gnode *params; gnode *body; const char *module; struct gdef *next; } gdef;
typedef struct gmod { const char *alias; gdef *defs; struct gmod *next; } gmod;
typedef struct gscript {
    const char *file;                     /* its name, for messages */
    char **lines; int nlines;             /* the physical lines (for the point under an error) */
    gnode *body;                          /* the statements */
    gdef *defs;                           /* its subs and functions */
    gnode *nodes;                         /* every node (gcs_free) */
    struct gscript *next;                 /* (the scripts a run has read: its own, and those it uses) */
} gscript;
void   gcs_free(gscript *g);
/* read a script (UTF-8 text). 0, and err: where and what */
gscript *gcs_read(const char *text, const char *file, int expr_only, char *err, int errsz);
int    gcs_is_command(const char *word);  /* a StarStereo command's verb (GCS_SS.C's list) */

/* ---- running ---- */
typedef struct { const char *name; gval v; } gvar;
typedef struct gframe { gvar *v; int n, cap; struct gframe *up; } gframe;
typedef struct {
    jmp_buf jb; int code;                 /* where an error (code 1), stop (2) or quit (3) goes */
    char *err; int errsz;
    gscript *top;
    gframe glob, *fr;
    gmod *mods;
    int depth;                            /* calls deep */
    int loops;                            /* inside a loop (break, continue) */
    int brk, cont, ret;                   /* a break / continue / return on its way out */
    gval retv;
    const char *dir;                      /* the script's folder ("" the current one) */
    char dirbuf[260];                     /* (dir's own copy: a run inside another keeps its own) */
    long nparams; const char *const *params;
    gscript *scripts;                     /* every script read: the one run, the ones it uses */
    int withs[16], nwith;                 /* the layers to put back (with layer), innermost last */
    sbuf *out;                            /* a template's document, being written (0: a script) */
    int strict;                           /* strict (or /STRICT): an inf or nan made from numbers is an error at its line */
    long fl[3];                           /* the flags (GCS 1, special values): invalid, division by zero, overflow -- */
    char flwhere[3][120];                 /*   how many, and the first: its line and what was done */
} grun;
extern grun *GR;
void   gx_error(const gnode *at, const char *fmt, ...);  /* stops the script: where, and why */
/* a dec.h code from arithmetic: OK nothing; BIG an error; the others (the value is already the standard's +-inf or nan)
   a flag counted -- or, strict, an error at the line. what: what was done ("sqrt of a negative number") */
void   gx_dec(const gnode *at, int code, const char *what);
void   gx_eval(const gnode *e, gval *out);
const char *gx_where_file(const gnode *at);
/* an error's place in its line: bytes into it -> the column said (STAR93: characters, UTF-8 counted as such) and the
   cells to the caret under it (a CJK character two of them in the console's font); elsewhere both the bytes, as the
   DOS screen shows a UTF-8 file byte by byte */
int gx_col(const char *line, int bytes, int *cells);
int    gx_whole(const gnode *at, const gval *v, long *out);   /* a whole number, or an error */
void   gx_need(const gnode *at, const gval *v, int t, const char *what);

/* the library (GCS_LIB.C) and StarStereo's functions (GCS_SS.C): by name. 1 found (out set), 0 no such function */
typedef struct { const char *name; gval *named; const char **names; int nnamed; } gnamed;
int    lib_call(const gnode *at, const char *name, gval *args, int nargs, const gnamed *nm, gval *out);
int    ss_call(const gnode *at, const char *name, gval *args, int nargs, gval *out);
int    lib_has(const char *name);         /* a function of that name (for the reader's unknown-name check) */
void   ss_with_begin(const gnode *at, const gval *layer, int *saved);
void   ss_with_end(int saved);
int    ss_command(const gnode *at, char *line);   /* run a command line; refused: an error at `at` */
void   lib_seed(unsigned long n);
void   ss_box_begin(void);
void   ss_box_end(void);

/* help: one table (GCS_LIB.C) */
typedef struct { const char *name, *sig, *what, *example; } ghelp;
extern const ghelp gcs_helps[];

#endif
