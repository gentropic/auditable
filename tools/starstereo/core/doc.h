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

#define MAXDS 16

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
} layer;

extern int ndocs, active;                 /* datasets in the document; the active one */
extern int nlayers;                       /* layers, bottom (0) to top */
extern layer layers[MAXDS];
extern char ds_name[MAXDS][32];

int  doc_add(const char *path, int want, char *msg);   /* a file as a new dataset + a layer on top; it becomes active. 0: refused */
int  doc_add_map(const char *path, int want, const int *map, char *msg);   /* ... with the columns chosen by hand */
int  doc_changed(void);                                /* anything not saved, in any dataset */
int  doc_new(const char *name);                        /* an empty dataset + a layer on top, active (to fill). 0: no room */
void doc_select(int i);                                /* dataset i becomes the active one */
void doc_remove(int layer_index);                      /* a layer and its dataset */
void doc_clear(void);                                  /* nothing: a new document */
void doc_move(int layer_index, int to);                /* reorder */
void doc_detach(void);                                 /* the document forgotten, the active dataset kept as the globals (the DOS edition's one view) */
int  doc_layer_of(int ds);                             /* the layer showing dataset ds, or -1 */
long doc_count(int ds, long *planes, long *lines);     /* a dataset's measurements (planes, lines may be null) */
/* draw every visible layer onto the net (the graticule drawn by net_draw first); the active dataset restored */
void doc_draw_layers(canvas *c);

/* rows held as values and text while datasets change hands (a new layer made from the active one's rows) */
typedef struct { char kind; s32 a1, a2; char label[LBL]; char **cells; } held_row;
int  held_take(held_row *h, const row *w, int nc);     /* w's attitude, label and cells (as text) into h; 0: no memory */
void held_free(held_row *h, long nh, int nc);          /* the cells' text */
/* a new dataset of them (columns cd), with a layer on top, active; the rows made, or -1: no room */
long doc_from_held(const char *name, const held_row *h, long nh, const coldef *cd, int nc);

#endif
