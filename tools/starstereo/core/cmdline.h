/* CMDLINE.H -- the command language both DOS editions speak: STAR19's command line, and STARSTER's (the `:` key,
   scripts, /RUN). Any unambiguous beginning of a verb will do; the verbs are tried in order, so the commonest wins a
   tie ("s" is save). See CMDLINE.C */
#ifndef CMDLINE_H
#define CMDLINE_H

char *cl_word(char **p);                          /* the next word, in lower case (one starting " as typed); 0: none */
char *cl_rest(char **p);                          /* the rest of the line, as typed (an expression); 0: nothing */
int   cl_is(const char *w, const char *name);     /* w is a beginning of name */
int   cl_onoff(const char *w, int *v, int autov); /* on | off (| auto, when autov): 0 if neither */
void  cl_auto_circles(void);                      /* great circles by themselves: on for 60 planes or fewer */
const char *cl_base(void);                        /* the data's name, as the screens show it */

/* the verbs every edition has: add del save net poles circles contour stats eps pdf dxf hpgl. w: the verb, *p the
   rest. CL_NO: not one of these; CL_DONE: done, msg says how; CL_DRAW: done, and the picture changed */
enum { CL_NO, CL_DONE, CL_DRAW };
int   cl_common(const char *w, char **p, char *msg);

#endif
