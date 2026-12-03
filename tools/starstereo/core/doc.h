/*
 * DOC.H -- a document: several datasets, and the layers that show them on the
 * net, bottom to top. One dataset at a time is the ACTIVE one (the engine's
 * globals: rows, nrows ...); the others wait as values (data_state). The DOS
 * edition makes no layers and draws as it always did; the Windows edition's
 * layer list is these.
 */
#ifndef DOC_H
#define DOC_H

#include "net.h"

#define MAXDS 64                 /* datasets in a document (1993: 16) -- fixed tables, so a pointer into them never
                                     moves; 620 bytes a slot, a dataset's counts made only when it is contoured */
#define MAXDS_SAY "64"

/* a layer: which dataset, and how it is shown */
typedef struct {
    int ds;                               /* the dataset (index into the document's) */
    int visible;
    int points;                           /* poles / lines */
    int circles;                          /* planes' great circles: 1 on, 0 off, -1 by themselves (60 planes or fewer) */
    int contour;                          /* 0 none, 1 Kamb, 2 one per cent, 3 right dihedra (faults: FAULT.H) */
    int faults;                           /* a fault dataset's: 1 the slip arrows (Angelier), 2 the P and T axes (bits) */
    int stats;                            /* eigenvectors (and the beta circle) */
    int pcol, gcol;                       /* colour roles: the points, the great circles */
    int group;                            /* the group it's in (GROUPS below), -1 none: the top of the tree */
    int intext;                           /* its statistics in the net's text (with two layers or more: a block each) */
    int uid;                              /* this session's name for it, kept while layers move and others go (a window
                                             bound to it finds it by this); not saved */
} layer;

/* ---- groups: the layer list as a tree (STAR93's list; OpenStereo's and wuffle's nested layers). A group has a name, a
   parent (another group, or -1), and is open or shut in the list; it holds layers and groups. Its members are kept
   TOGETHER in the drawing order -- the layers are put back in the tree's order after every change (siblings ordered
   by their topmost layer) -- so the tree reads the way the net is drawn. A group that holds no layer any more goes.
   Shown or not is the layers' own: a group's check is all / some / none of them ---- */
#define MAXGRP 16
typedef struct { char name[32]; int parent; int open; } lgroup;
extern int ngroups;
extern lgroup groups[MAXGRP];
typedef struct { char isgroup; int index, depth; } tree_row;   /* a row of the list: a group or a layer, how deep */
int  doc_tree(tree_row *out, int max);                 /* the tree, top first; a shut group's insides left out. The rows */
int  doc_group_make(const char *name, int parent);     /* an empty group (fill it at once: an empty one is cleared away) */
int  doc_group_new(int li, const char *name);          /* a new group, where layer li was, holding it. Its index, or -1 */
void doc_group_join(int li, int g);                    /* layer li into group g (-1: out to the top) */
void doc_ungroup(int g);                               /* g's layers and groups up to its parent; g gone */
int  doc_in_group(int li, int g);                      /* layer li is under g, at any depth */
int  doc_group_state(int g);                           /* its layers shown: 0 none, 1 some, 2 all */
void doc_group_show(int g, int on);
int  doc_step(int isgroup, int index, int up);         /* a layer or group past its neighbour, up or down, inside its
                                                          parent (never out of it). 0: it was already at that end */
void doc_tidy(void);                                   /* the drawing order put back in the tree's; empty groups gone */

extern int ndocs, active;                 /* datasets in the document; the active one */
extern int nlayers;                       /* layers, bottom (0) to top */
extern layer layers[MAXDS];
extern char ds_name[MAXDS][32];

int  doc_add(const char *path, int want, char *msg);   /* a file as a new dataset + a layer on top; it becomes active. 0: refused */
int  doc_add_map(const char *path, int want, const int *map, char *msg);   /* ... with the columns chosen by hand */
int  doc_changed(void);                                /* anything not saved, in any dataset */
int  doc_layer_by_uid(int uid);                        /* the layer with that uid (its index), or -1: gone */
#ifndef FIELD_EDITION
const char *doc_history(int d);                         /* how dataset d was made from its source (rotations), or "" */
#endif
int  doc_new(const char *name);                        /* an empty dataset + a layer on top, active (to fill). 0: no room */
void doc_select(int i);                                /* dataset i becomes the active one */
void doc_remove(int layer_index);                      /* a layer and its dataset */
void doc_clear(void);                                  /* nothing: a new document */
void doc_move(int layer_index, int to);                /* reorder (in the stack, groups disregarded: doc_step keeps them) */
void doc_detach(void);                                 /* the document forgotten, the active dataset kept as the globals (the DOS edition's one view) */
int  doc_layer_of(int ds);                             /* the layer showing dataset ds, or -1 */
long doc_count(int ds, long *planes, long *lines);     /* a dataset's measurements (planes, lines may be null) */
/* draw every visible layer onto the net (the graticule drawn by net_draw first); the active dataset restored */
void doc_draw_layers(canvas *c);
void doc_counts_stale(void);                           /* every dataset's contour counts out of date */
void doc_counts_view_stale(void);                      /* the view turned: the square grid's out of date, the lattice's not */

/* rows held as values and text while datasets change hands (a new layer made from the active one's rows) */
typedef struct { char kind; s32 a1, a2; char label[LBL]; char **cells; } held_row;
int  held_take(held_row *h, const row *w, int nc);     /* w's attitude, label and cells (as text) into h; 0: no memory */
void held_free(held_row *h, long nh, int nc);          /* the cells' text */
/* a new dataset of them (columns cd), with a layer on top, active; the rows made, or -1: no room */
long doc_from_held(const char *name, const held_row *h, long nh, const coldef *cd, int nc);

#endif
