/*
 * MODAPI.H -- StarStereo 1.9's modules: parts of the program kept at the end
 * of its file and read in when they are used (overlays, in the period's word).
 * The core that DOS loads stays one small-model segment; a module is a little
 * DOS program of its own, appended after it, which the core loads, relocates
 * and calls (MODLOAD.C).
 *
 * The rules at the boundary, because breaking them fails silently on an 8086:
 *   - a module has its own data segment, the core has its own: every function
 *     called across is __far and loads its own DS on entry (__loadds);
 *   - every pointer that crosses is __far (a near one means a different place
 *     on the other side);
 *   - a module runs on the core's stack: it is compiled -zu (SS isn't its DS)
 *     and -s (no stack checks: those read the core's stack limit from the
 *     module's own data, which the C runtime never set up -- a module has no
 *     C runtime, and calls nothing from the C library);
 *   - a module only calls down, into these services; never into another module.
 *
 * In the file: each module is an ordinary DOS EXE image; after them, a
 * directory -- for each, its name (8 characters) and its distance back from
 * the end of the file -- and a footer: "S19M", the count. Distances from the
 * END, so the same tail serves in STAR19.EXE alone and grafted onto
 * STAR93.EXE, wherever it starts.
 */
#ifndef MODAPI_H
#define MODAPI_H

#define MOD_VERSION 1

/* the core's services, through ONE far entry: each function a core lends a module is a __loadds function, and each
   __loadds is a relocation (its DS is a constant segment) -- STAR19's core may have only 16 (they live in the gap before
   STAR93.EXE's Windows header). So one dispatcher, `call`, and a service number; the S_ macros say it plainly */
enum {
    MS_PUTS = 1,      /* p: text onto the text screen ("\n" ends a line) */
    MS_KEY,           /* a key: its character, or 0 then a scan code */
    MS_COMMAND,       /* p: a command line, run by the core: > 0 it did something */
    MS_OPEN,          /* p: a file to write (one at a time): 1 opened */
    MS_WRITE,         /* p, a bytes: written to it */
    MS_TELL,          /* where in it we are */
    MS_CLOSE,         /* closed: 1 if every write went in */
    MS_FIGURE         /* the net as a figure: p the sink (a mod_sink), q its title; a x b of the format's units, c a pixel's
                         worth, d the text's height. The core draws it, calling the sink's functions for every mark */
};
typedef struct {
    int version;                                             /* MOD_VERSION */
    const char __far *product;                               /* "StarStereo 1.9 - Field Edition" */
    long (__far *call)(int op, const void __far *p, const void __far *q, long a, long b, long c, long d);
} mod_svc;
#define S_PUTS(v, s)          ((v)->call(MS_PUTS, (s), 0, 0L, 0L, 0L, 0L))
#define S_KEY(v)              ((int)(v)->call(MS_KEY, 0, 0, 0L, 0L, 0L, 0L))
#define S_COMMAND(v, s)       ((int)(v)->call(MS_COMMAND, (s), 0, 0L, 0L, 0L, 0L))
#define S_OPEN(v, path)       ((int)(v)->call(MS_OPEN, (path), 0, 0L, 0L, 0L, 0L))
#define S_WRITE(v, s, n)      ((v)->call(MS_WRITE, (s), 0, (long)(n), 0L, 0L, 0L))
#define S_TELL(v)             ((v)->call(MS_TELL, 0, 0, 0L, 0L, 0L, 0L))
#define S_CLOSE(v)            ((int)(v)->call(MS_CLOSE, 0, 0, 0L, 0L, 0L, 0L))
#define S_FIGURE(v, k, w, h, u, th, name) ((v)->call(MS_FIGURE, (k), (name), (long)(w), (long)(h), (long)(u), (long)(th)))

/* what a figure is drawn into: a module's far functions (EXPORT's) */
typedef struct {
    void (__far *line)(int x0, int y0, int x1, int y1, int col);
    void (__far *dline)(int x0, int y0, int x1, int y1, int col, int on, int off);
    void (__far *circle)(int x, int y, int r, int col);
    void (__far *fill)(int x0, int y0, int x1, int y1, int col);
    void (__far *rect)(int x0, int y0, int x1, int y1, int col);
    void (__far *text)(int x, int y, const char __far *s, int col);
} mod_sink;

/* EXPORT's job (op: the format, EXP_EPS ...): where, and the figure's title */
typedef struct { const char __far *path; const char __far *name; } mod_export;

/* a module's entry: op asks for one of its jobs; arg is the job's (a far pointer, or 0). Returns >= 0 done */
typedef int (__far *mod_entry)(const mod_svc __far *svc, int op, void __far *arg);

#endif
