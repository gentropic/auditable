/*
 * RAILS.H -- the workspace's layout: @gcu/rails's model (ext/rails/src/state.js, the operations of api.js) in C, so
 * STAR93's windows arrange themselves as Auditable Works's do -- the same shape, the same rules, tested against rails
 * itself (test/railstest.mjs: random sequences of operations through both, the layouts compared).
 *
 *   a layout is a tree: SPLITS lay their children along a direction (a ROW left to right, a COLumn top to bottom),
 *   each child weighted by its flex (or a fixed size); the leaves are STACKS of TABS, one tab of each shown (active).
 *   FLOATS are stacks on their own, at a place and size, over the tree -- inside the workspace (no OS window: in
 *   Windows every panel stays a child of the frame, always).
 *   After every operation the tree is normal (rails's cleanup): no empty stack, no split with fewer than two children,
 *   no split directly inside a split of the same direction (merged, the weights scaled to keep their share).
 *
 * A tab is the program's (an id it chooses: the net, the table, a result's text); the model only arranges them.
 * Weights are Q16.16 (RL_UNSET: none -- rails's "flex undefined", which reads as 1). Pure: no windows here.
 */
#ifndef RAILS_H
#define RAILS_H

#include "fixmath.h"

#define RL_MAXN   64                     /* splits and stacks, at most */
#define RL_MAXC   12                     /* a split's children */
#define RL_MAXT   32                     /* a stack's tabs */
#define RL_MAXF   8                      /* floats */
#define RL_UNSET  (-1L)                  /* a flex or size not set */

enum { RL_FREE, RL_SPLIT, RL_STACK };
enum { RL_ROW, RL_COL };
enum { RL_LEFT, RL_RIGHT, RL_TOP, RL_BOTTOM };
/* where a tab goes (rails's MoveTarget): into a stack (at: the index, -1 the end); a new stack as a child of a split
   (at); a new stack beside a node (side; node -1: the root); into a float's stack; a new float (x y w h) */
enum { RL_TO_STACK, RL_TO_INSERT, RL_TO_SPLIT, RL_TO_FLOAT, RL_TO_NEWFLOAT, RL_TO_DEFAULT };

typedef struct {
    int kind;                            /* RL_FREE (unused), RL_SPLIT, RL_STACK */
    int id;
    int dir;                             /* a split's RL_ROW / RL_COL */
    s32 flex;                            /* Q16.16, or RL_UNSET */
    long size;                           /* fixed size (pixels), or RL_UNSET */
    int collapsible, collapsed;
    int child[RL_MAXC], nchild;          /* a split's: node indices */
    int tab[RL_MAXT], ntab;              /* a stack's: tab ids */
    int active;                          /* a stack's shown tab (an id) */
} rl_node;

typedef struct {
    int id;
    int stack;                           /* its stack (a node index) */
    long x, y, w, h, z;
    int minimized, maximized;
    long px, py, pw, ph;                 /* the bounds before it was maximized */
} rl_float;

typedef struct {
    rl_node node[RL_MAXN];
    int root;                            /* a node index, or -1: an empty workspace */
    rl_float fl[RL_MAXF];
    int nfl;
    int next_id;                         /* (fresh ids for splits, stacks and floats) */
} rl_state;

typedef struct { int to; int id; int at; int side; long x, y, w, h; } rl_target;

void rl_init(rl_state *s);
/* the operations (api.js's): each leaves the tree normal. 0: refused (no such tab / stack / node, a duplicate, full) */
int  rl_add(rl_state *s, int tab, const rl_target *t);
int  rl_close(rl_state *s, int tab);
int  rl_move(rl_state *s, int tab, const rl_target *t);
int  rl_activate(rl_state *s, int tab);
int  rl_float_tab(rl_state *s, int tab, long x, long y, long w, long h);   /* (w, h 0: 400 x 300; x, y -1: 80, 80) */
int  rl_float_bounds(rl_state *s, int fid, long x, long y, long w, long h);
int  rl_raise(rl_state *s, int fid);
int  rl_toggle_min(rl_state *s, int fid);
int  rl_toggle_max(rl_state *s, int fid, long ww, long wh);   /* (ww, wh: the workspace's size) */
int  rl_toggle_collapsed(rl_state *s, int nid);
/* a splitter dragged: the bar between children idx and idx+1 of split nid, at fraction f (Q16.16, 0..1) of the two's
   span -- their weights changed, their sum kept (the others don't move) */
int  rl_split_at(rl_state *s, int nid, int idx, s32 f);
void rl_cleanup(rl_state *s);
void rl_scale(rl_state *s, long num, long den);         /* every fixed size and float's place times num/den (a monitor of
                                                         another scale: the panels the same size to the eye) */
/* where things are: the stack holding a tab (a node index, or -1; *fid the float's index, -1 docked) */
int  rl_find_tab(const rl_state *s, int tab, int *fid);
int  rl_find_node(const rl_state *s, int id);            /* a node by its id -> its index, or -1 */
void rl_rename_tab(rl_state *s, int from, int to);       /* a tab's id changed, wherever it is (and as a stack's active) */
/* the state as text and back (the .SSD's "layout=", the oracle's comparison): 1 read; 0 malformed */
int  rl_write(const rl_state *s, char *out, int size);
int  rl_read(rl_state *s, const char *in);

/* ---- geometry: the tree laid out in a rectangle (Windows' side; pure arithmetic here) ---- */
#define RL_MAXRECT (RL_MAXN + RL_MAXF)
typedef struct { int node; long x, y, w, h; } rl_rect;   /* a node's area (a stack's, with its tab strip) */
/* each docked node's rectangle, in tree order; splitter thickness gap; *n the count. Collapsed nodes get only gap */
void rl_layout(const rl_state *s, long x, long y, long w, long h, long gap, rl_rect *out, int *n);

#endif
