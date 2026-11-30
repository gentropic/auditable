/* FILEIO.C -- file_open and file_remove (FILEIO.H) where they are plain fopen and remove: everywhere but STAR93 (whose
   own are WIN/WIDE.C's) and the Field Edition (a macro there). The box a running script lives in is checked first. */
#include <stdio.h>
#include "fileio.h"

int (*file_box)(const char *path, char *out, int size) = 0;

#ifndef STAR_WIDE
FILE *file_open(const char *path, const char *mode)
{
    char b[300];
    if (file_box) { if (!file_box(path, b, sizeof b)) return 0; path = b; }
    return fopen(path, mode);
}
int file_remove(const char *path)
{
    char b[300];
    if (file_box) { if (!file_box(path, b, sizeof b)) return -1; path = b; }
    return remove(path);
}
#endif
