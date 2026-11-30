/* CMDLINE.H -- the command language both DOS editions speak: STAR19's command line, and STAR30's (the `:` key,
   scripts, /RUN). See CMDLINE.C.

   The rules, which GCS -- the GCU Command System -- keeps (its commands are these):
   - a line that starts with a command's verb is a command: the rest of it is words, an attitude bare (045/30,
     30->090), so `/` never has to mean division there;
   - at the prompt, and in scripts without a version line, any beginning of a verb will do, tried in order (the
     commonest wins a tie: "s" is save). A script whose first line is `gcs 1` must spell its verbs out in full --
     a verb added in years to come can't change what its abbreviations meant;
   - "quoted text" is one word, kept exactly as typed: spaces, capitals and all ("" inside is a quote);
   - # starts a comment, to the end of the line (outside quotes); a line starting with ; is one too (old scripts);
   - verbs and keywords match regardless of case; anything else (a file's name) is kept as typed. */
#ifndef CMDLINE_H
#define CMDLINE_H

extern int cl_refused;                            /* the last common verb was refused (GCS stops a script there) */
extern int cl_strict;                             /* a `gcs 1` script: whole verbs only */
char *cl_word(char **p);                          /* the next word, as typed (quotes taken off); 0: no more (or a #) */
char *cl_rest(char **p);                          /* the rest of the line, as typed, to a # (an expression); 0: nothing */
int   cl_is(const char *w, const char *name);     /* w names it: a beginning of it (the whole of it when strict), any case */
int   cl_onoff(const char *w, int *v, int autov); /* on | off (| auto, when autov): 0 if neither */
void  cl_auto_circles(void);                      /* great circles by themselves: on for 60 planes or fewer */
const char *cl_base(void);                        /* the data's name, as the screens show it */
int cl_pipe_dot(const char *line);                 /* /PIPE: a reply line given a dot in front (it starts with one,
                                                     is "ok", or starts "error:" -- what would read as its end) */

/* the verbs every edition has: add del save net poles circles contour stats eps pdf dxf hpgl, and gcs (the version
   line). w: the verb, *p the rest. CL_NO: not one of these; CL_DONE: done, msg says how; CL_DRAW: done, and the
   picture changed */
enum { CL_NO, CL_DONE, CL_DRAW };
int   cl_common(const char *w, char **p, char *msg);

#endif
