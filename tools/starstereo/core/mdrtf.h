/*
 * MDRTF.H -- Markdown to RTF: the report is written once, as Markdown (plain text a reader can read as it is), and RTF
 * for a word processor is made from it here. A strict subset, enough for reports and notes:
 *   headings      Title / =====  (and ----- : the second level), or # .. ###### Title
 *   paragraphs    lines joined; a line ending in two spaces or a backslash breaks there
 *   lists         - item, * item, + item; 1. item, 1) item
 *   code          lines indented four spaces: kept as they are, in a fixed-width font (the accounts' tables)
 *   rules         --- *** ___ on a line by themselves
 *   inline        **bold**, *italic* (or _ _), `code`, \ before punctuation to take it literally
 *   pictures      ![a caption](FIGURE.WMF) on a line of its own: the metafile, in the document (vector: Word 2.0 on)
 * Anything else is a paragraph, never an error. Text in UTF-8 or in Windows' code page (1252) both come out right:
 * a byte that isn't UTF-8 is taken as 1252. RTF as Word for Windows 2.0 reads it (\u for what 1252 hasn't).
 */
#ifndef MDRTF_H
#define MDRTF_H

#include <stdio.h>

/* in (read as text, line by line) into out as RTF; dir: where the pictures' names are relative to ("" for here).
   1 done; 0 an error writing (out's) */
int md_to_rtf(FILE *in, FILE *out, const char *dir);
/* the file inpath as RTF into outpath (0: inpath with .RTF). 1 done; 0, msg why (msg: 120 bytes is room enough) */
int md_file_to_rtf(const char *inpath, const char *outpath, char *msg);

#endif
