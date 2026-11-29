/*
 * SSD.H -- the StarStereo document (.SSD): every dataset with its layer, and
 * the net's settings, in one text file a 1993 user could read in Notepad:
 *
 *   ; StarStereo 93 document
 *   [StarStereo]
 *   version=1
 *   projection=schmidt
 *
 *   [dataset 1]
 *   name=FIELD94.DAT
 *   source=C:\FIELD\FIELD94.DAT
 *   convention=dipdir
 *   statistics=planes
 *   shown=1
 *   points=1
 *   circles=auto
 *   contours=kamb
 *   eigenvectors=1
 *   colour=1
 *   circle colour=green
 *
 *   [data 1]
 *   type,dip_dir_or_trend,dip_or_plunge,label,station
 *   plane,45,30,a,ST1
 *   ...
 *
 * The datasets in their layers' order, bottom first. A [data n] section is a
 * field-log CSV as data_save writes it: a program that knows only CSV can still
 * cut it out with an editor.
 */
#ifndef SSD_H
#define SSD_H

extern char ssd_path[260];               /* the document's file ("" until saved or opened) */
int ssd_save(const char *path, char *msg);
int ssd_load(const char *path, char *msg);   /* in place of the document there was; 0 (and why): nothing changed */

/* the workspace's arrangement (STAR93: WORK.C) -- the program says it as text and is given it back after the results are
   in; none (STARSTER): no [workspace] written, one read is ignored */
extern const char *(*ssd_layout_out)(void);
extern void (*ssd_layout_in)(const char *text);

#endif
