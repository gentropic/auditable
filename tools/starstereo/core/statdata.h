/* STATDATA.H -- the statistics over the active dataset: the report's added part, Terzaghi weights as a column.
   The rule here (GCS's functions will be these): what is computed comes back as a value -- a struct (st_fisher,
   set_fit, st_compare, st_kent, st_bingham, st_spacing ...) -- and the words are made from it separately. A command
   prints the words; the same thing called as a function returns the value. */
#ifndef STATDATA_H
#define STATDATA_H

#include "stats.h"
#include "data.h"
#include "kin.h"
#include "rose.h"
#include "unc.h"

/* the statistics past the tensor, for the report (lines ended by nl: "\n" or "\r\n"); out holds 900 */
void stat_report_more(char *out, const char *nl);
/* the statistics in words, whole: the file, the counts, the tensor, K, the mean -- then stat_report_more. out holds 1500 */
void stat_report(char *out, const char *nl);
/* Terzaghi weights for a scanline or a hole along `line`, capped at wmax, into the column "terzaghi" (made, or
   filled again), which then weights the statistics; the rows weighted, or -1: no room for a column */
long stat_terzaghi_column(const dvec *line, s32 wmax, char *msg);
int  stat_weight_by(const char *colname, char *msg);   /* a number column weights the statistics ("" or 0: none) */
/* the Fisher mean, its a95 cone and (n <= 1000, unweighted) the bootstrap's, drawn as constructions; 0: too few */
int  stat_cone_overlays(char *msg);
/* Kent's elliptical 95% cone about the mean, drawn (with the mean, "Kent"); 0: no single mode, or too few */
int  stat_kent_overlays(char *msg);
/* Bingham's 95% cones about the tensor's S1 and S3 axes, drawn; 0: too few */
int  stat_bingham_overlays(char *msg);
/* a fold axis's 95% cone: Bingham's about the poles' S3, drawn; s gets its half-angles ("3.1 x 1.4"). 0: too few */
int  stat_axis_cone(const dvec *poles, long k, char *s);

/* joint sets (core/sets.c) over the analysed set: method 0 EM (k 0: BIC chooses 1 .. 6), 1 k-means (k sets). Each
   row's set goes in the column "set" (1 the largest, 0 in none; empty: not analysed), the sets' means are drawn as
   constructions, the account goes in out (holds 1400; lines ended by nl). Returns the sets found, -1 refused */
int  stat_find_sets(int method, int k, char *out, const char *nl);
/* ... the last ones found, as numbers (GCS's sets()): for the data with that fingerprint and row count (-1: none yet) */
#include "sets.h"
extern set_fit stat_sets;
extern unsigned long stat_sets_fp;
extern long stat_sets_rows;
/* one new layer per value of a column (sets, stations ...), the source layer hidden; the layers made, -1 refused */
int  stat_split_by(const char *colname, char *msg);
/* the analysed rows whose column holds value a, against those holding b: the same mean direction? the same
   spread? (stats.c stat_compare). The account in out (holds 900); 0: refused (out says why) */
int  stat_compare_groups(const char *colname, const char *a, const char *b, char *out, const char *nl);
/* set spacing, computed: one st_spacing a set (in order), Q16.16 in the distance column's units (per_unit: per unit
   length); ok 0 when the set has fewer than 3 planes with a distance. The sets, or 0 (err says why) */
typedef struct { char set[CNAME]; long n; int ok; dvec pole; s32 delta, apparent, normal, median, per_unit; } st_spacing;
int  stat_spacing(const char *setcol, const char *poscol, const dvec *line, st_spacing *out, int max, char *err);
/* ... and in words. Set spacing along a scanline or a hole (Priest & Hudson 1976): the planes of each value of setcol (0 and empty
   left out) ordered by poscol, a number column of distances along the line; the apparent spacings, and the normal
   ones (times |cos| of the angle between the set's mean pole and the line). The account in out (holds 1200);
   0 refused */
int  stat_set_spacing(const char *setcol, const char *poscol, const dvec *line, char *out, const char *nl);

/* the active dataset's faults, in words (FAULT.H): how many, with a sense, how far off their planes, and the kinematic
   axes of them all. The account in out (holds 900); 0: no faults here (out says how to make them: the columns) */
int  stat_faults(char *out, const char *nl);
/* the stress inversion (FAULT.H fault_invert, Michael 1984) in words, boot resamples for its confidence; draw: s1 s2 s3
   on the net as constructions, with s1's and s3's 95% cones. The account in out (holds 2000); 0: refused (out says why) */
int  stat_stress(char *out, const char *nl, int boot, int draw, int method);   /* method 0 Michael, 1 the optimisation (no bootstrap) */
/* the active dataset's planes read against the stress held (FAULT.H): slip tendency (with magnitudes given) and
   dilation tendency, the ten planes likeliest to slip (or to open). The account in out (holds 2000); 0: refused */
int  stat_tendency(char *out, const char *nl);
/* the active dataset's planes against a slope face (KIN.H), in words; show: the mode drawn on the net after (KM_).
   Writes the column "kinematic". The account in out (holds 1200); 0: refused */
int  stat_kinematic(char *out, const char *nl, const kin_spec *s, int show);
/* the active dataset's rose (hist 0) or histogram (hist 1), computed and put in the net's place (ROSE.H), in words:
   the bins, the mean, Rayleigh's test. The account in out (holds 1600); 0: refused */
int  stat_rose(char *out, const char *nl, const rose_spec *s, int hist);
/* the readings' error carried into the answers (UNC.H), in words; clouds: drawn on the net after (show_unc). The account
   in out (holds 1500); 0: refused */
int  stat_uncertainty(char *out, const char *nl, const unc_spec *s, int clouds);
/* several stresses in the faults (FAULT.H fault_separate), want of them (0: as many as hold), in words; draw: each
   one's s1 and s3 on the net. Writes the column "phase". The account in out (holds 1500); 0: refused */
int  stat_phases(char *out, const char *nl, int want, int draw);

#endif
