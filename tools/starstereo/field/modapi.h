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

typedef struct {
    int version;                                             /* MOD_VERSION */
    void (__far *puts)(const char __far *s);                 /* a line of text onto the text screen ("\n" ends it) */
    int  (__far *key)(void);                                 /* a key: its character, or 0 then a scan code */
    const char __far *product;                               /* "StarStereo 1.9 - Field Edition" */
    int  (__far *command)(const char __far *line);           /* a command line, run by the core: > 0 it did something */
} mod_svc;

/* a module's entry: op asks for one of its jobs; arg is the job's (a far pointer, or 0). Returns >= 0 done */
typedef int (__far *mod_entry)(const mod_svc __far *svc, int op, void __far *arg);

#endif
