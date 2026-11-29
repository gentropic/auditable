/*
 * EDIT.H -- every change to a dataset through here, so it can be undone and
 * redone. A change records what it replaced; changes made between ed_begin and
 * ed_end are one step ("delete 12 rows"). Each dataset keeps its own history
 * (data_undo, carried by data_take/data_give). The 16-bit field edition has
 * no undo and doesn't link this.
 */
#ifndef EDIT_H
#define EDIT_H

#include "data.h"

#define ED_STEPS 100                     /* the oldest steps fall off */

void ed_begin(const char *what);         /* a step of several changes; nests (only the outermost counts) */
void ed_end(void);

long ed_insert(long at, int kind);       /* as data_insert */
void ed_delete(long r);
void ed_attitude(long r, int kind, s32 a1, s32 a2);
void ed_label(long r, const char *s);
int  ed_cell(long r, int c, const char *text);       /* 0: it doesn't fit the column's type (nothing changed) */
int  ed_col_add(int at, const char *name, int type, int dec);
void ed_col_delete(int c);
void ed_col_rename(int c, const char *name);

int  ed_undo(char *what);                /* 1: a step undone (its name into what, if not null); 0: nothing to undo */
int  ed_redo(char *what);
const char *ed_undo_name(void);          /* what Undo would undo ("" if nothing) -- for "Undo delete 12 rows" */
const char *ed_redo_name(void);
void ed_forget(void);                    /* no history (a file just read is where undo stops) */

#endif
