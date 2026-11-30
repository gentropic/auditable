/*
 * FILEIO.H -- a file opened by its path. Everywhere but STAR93 this is fopen and remove. STAR93 on Windows NT (2000,
 * XP ... 11) keeps a path in UTF-8 when it has to -- a name outside the code page: CJK, or Lodz's L-stroke on a
 * Brazilian machine -- and opens it by its Unicode name (WIN/WIDE.C); on Win32s and 9x, and for an ordinary name, it
 * is fopen as ever.
 */
#ifndef FILEIO_H
#define FILEIO_H

#include <stdio.h>

#ifdef STAR_WIDE
FILE *file_open(const char *path, const char *mode);
int   file_remove(const char *path);
#else
#define file_open(p, m) fopen(p, m)
#define file_remove(p) remove(p)
#endif

#endif
