/*
 * FILEIO.H -- a file opened by its path. Everywhere but STAR93 this is fopen and remove. STAR93 on Windows NT (2000,
 * XP ... 11) keeps a path in UTF-8 when it has to -- a name outside the code page: CJK, or Lodz's L-stroke on a
 * Brazilian machine -- and opens it by its Unicode name (WIN/WIDE.C); on Win32s and 9x, and for an ordinary name, it
 * is fopen as ever.
 *
 * While a GCS script runs (GCS.H), every file the program opens passes the box first: file_box says whether the
 * script may reach it, and by what name (its own folder, unless the path came in as a parameter). The Field
 * Edition runs no GCS: there it stays fopen.
 */
#ifndef FILEIO_H
#define FILEIO_H

#include <stdio.h>

#ifdef FIELD_EDITION
#define file_open(p, m) fopen(p, m)
#define file_remove(p) remove(p)
#else
FILE *file_open(const char *path, const char *mode);
int   file_remove(const char *path);
extern int (*file_box)(const char *path, char *out, int size);   /* set while a script runs: 0 refuses the path */
#endif

#endif
