/* MODLOAD.H -- the core's side of the modules (see MODAPI.H, MODLOAD.C) */
#ifndef MODLOAD_H
#define MODLOAD_H

#include <dos.h>                                       /* (MK_FP, for MOD_DATA / MOD_CODE) */

/* where the program's own file is: argv[0] (DOS 3 on), else STAR19.EXE or STAR93.EXE in the current directory */
void mod_init(const char *argv0);
/* the module `name` (loaded the first time, kept while memory lasts) asked to do op with arg. Its result (>= 0), or:
   MOD_NOFILE the program's file can't be found or read, MOD_NONE no such module in it, MOD_NOMEM not enough memory */
int  mod_call(const char *name, int op, void __far *arg);
enum { MOD_NOFILE = -1, MOD_NONE = -2, MOD_NOMEM = -3 };
const char *mod_why(int r);                              /* a message for one of those */
void mod_commands(int (*run)(char *line));               /* how the core runs a command line (the `command` service) */

/* far pointers into the core made at run time, from the registers: a constant one is a relocation, and the core may
   have no more than 16 (they live in the gap before STAR93.EXE's Windows header). Small model: one code segment, one
   data segment, so CS:offset and DS:offset are the whole of it */
unsigned mod_cs(void);
unsigned mod_ds(void);
#pragma aux mod_cs = "mov ax, cs" __value [__ax];
#pragma aux mod_ds = "mov ax, ds" __value [__ax];
#define MOD_DATA(p) ((void __far *)MK_FP(mod_ds(), (unsigned)(p)))
#define MOD_CODE(f) MK_FP(mod_cs(), (unsigned)(void (__near *)(void))(f))

#endif
