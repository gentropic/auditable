/*
 * GCS.H -- GCS 1, the GCU Command System: StarStereo's macro language (STAR30 and STAR93; not the Field Edition's
 * 8086). A script whose first line is `gcs 1` is read whole -- variables, if/for/while, subs and functions, lists,
 * records and tables, numbers in decimal (DEC.H) -- and any line that starts with a command's verb runs as typed at
 * the console, its {braces} filled in from the script. Without the version line, a script is an old command script:
 * a command a line, as before. The language: docs/manual, Chapter "Scripts" and Appendix B; the design of record,
 * spec_inbox/gcs-v1-SPEC.md.
 *
 * The same script, data and parameters give the same bytes out on any machine: decimal in software, a specified
 * random generator (PCG32), a stable sort, a written-down order for text, no clock, no locale.
 *
 * A script can't reach outside its folder: no programs run, no network, and every file it names is read or written
 * in the script's own folder -- unless the name came in as a parameter (GCS_BOX in FILEIO.H).
 */
#ifndef GCS_H
#define GCS_H

/* a script's parameters as a form: one field a `param`, in order, under its `group` -- what each takes from its default
   (a number, a plane, true or false ...) or its clauses (choose: one of a list; file: a file's name) */
enum { GF_TEXT, GF_NUM, GF_BOOL, GF_PLANE, GF_LINE, GF_CHOOSE, GF_FILE };
#define GCS_MAXFIELD 32
#define GCS_MAXCHOICE 12
typedef struct gcs_field_ {
    const char *name;                     /* the param's name */
    char label[64];                       /* its label, else its name */
    char group[64];                       /* its group's heading ("" none) */
    int  kind;                            /* GF_ */
    char value[160];                      /* the default, as text; then what was typed (true / false for GF_BOOL) */
    char hint[64];                        /* what it takes: "0 to 60", "dip direction/dip (120/35)" */
    char choices[GCS_MAXCHOICE][40]; int nchoices;
    int  required;                        /* no default: must be filled in */
    char lo[24], hi[24];                  /* a range's ends ("" none) */
} gcs_field;

/* what the program running a script lends it */
typedef struct {
    int  (*command)(char *line, char *why, int size);   /* a command line, run as if typed (shown, its answer shown):
                                             0 done; 1 refused, and why; -1 the line said quit */
    void (*print)(const char *line);      /* a line out: the console, or stdout (UTF-8) */
    int  (*ask)(const char *name, char *val, int size);   /* a parameter's value from the user (0: none -- cancelled, or
                                             no one to ask: a batch run) */
    void (*changed)(void);                /* the layers or the data changed under it (STAR93: the tree, the net) */
    void (*replaced)(void);               /* a new layer made (new_layer): STAR93 shows it with the others, STAR30 the one in view */
    int  (*form)(const char *title, gcs_field *f, int n);   /* the parameters asked, all at once: 1 OK (the values
                                             filled in, each passed gcs_field_check), 0 cancelled. 0: no form here */
} gcs_host;
/* is what was typed in a field what it takes? 0: no, and why (the form says it and stays) */
int  gcs_field_check(const gcs_field *f, char *why, int size);
extern gcs_host gcsh;

#define GCS_MAXPARAM 16

/* is this a GCS script (its first line `gcs 1`, after blank lines and comments)? 1 yes; -1 `gcs` with another
   version (err says so); 0 an old command script */
int  gcs_is_script(const char *text, char *err);
/* run a script read whole (text: as read, any line ends, UTF-8 or Windows' code page). path: its name, for messages and
   its folder (the box). params: "name=value", n of them. form: ask for the parameters first (gcsh.form), with their
   defaults filled in -- someone is there, and none was given. 0 done; -1 the script said quit; 1 an error (err holds
   it: where, the line, a point under the place -- three lines, \n between); 2 the form cancelled (nothing ran) */
int  gcs_run(const char *text, const char *path, const char *const *params, int nparams, int form, char *err, int errsz);
extern int gcs_strict;                   /* the run line's /STRICT: every run strict from its first line (GCS 1, special
                                             values: an inf or nan made from numbers stops the script at its line) */
/* a report template (.GCT): Markdown text lines, {braces} filled in, and GCS statements on lines starting with a dot
   (\. or .. at a text line's start: a dot itself); its first line `.gcs 1`. The document, Markdown, into *doc
   (malloc'd; RTF is made from it, MDRTF.H). Returns as gcs_run */
int  gcs_template(const char *text, const char *path, const char *const *params, int nparams, int form, char **doc, char *err, int errsz);
int  gcs_running(void);                   /* a script or template is running now */
/* the console's `? expr`: its value as print shows it, in out; 0 an error (out says what) */
int  gcs_query(const char *expr, char *out, int size);
/* help for a function or keyword (one source: the console's `help NAME` and Appendix B): 0 if there's none */
int  gcs_help(const char *name, char *out, int size);
/* every function's help, one after another (the manual's appendix is made from it) */
void gcs_help_all(void (*each)(const char *name, const char *sig, const char *what, const char *example));
/* ... as text (help functions): each its signature, then what it does and an example, indented. malloc'd */
char *gcs_help_text(void);

/* the box (FILEIO.H's file_box, while a script runs): may it open this path, and by what name? 0: outside it */
int  gcs_box_path(const char *path, char *out, int size);
extern char gcs_box_refused[80];          /* the last path the box refused ("" none): a command's "can't open" explained */

#endif
