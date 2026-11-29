/* TOOLS.H -- the desk tools (see TOOLS.C) */
#ifndef TOOLS_H
#define TOOLS_H

void tools_geometry(void);
void tools_fold(void);
void tools_blind(void);
void tools_rotate(void);
void tools_clear(void);
void tools_weights(void);
void tools_cone(void);
void tools_kent(void);
void tools_bingham(void);
void tools_faults(void);
void tools_stress(int method);         /* 0 Michael's inversion, 1 the rotational optimisation */
void tools_tendency(void);
void tools_phases(void);
void tools_kinematic(void);
void tools_kin_go(void);                 /* the computing, the settings set (the dialog's, or the Properties form's) */
void tools_rose_go(int hist);
void tools_unc_go(void);
HWND tools_form(int kind, int ri, HWND parent);   /* a Properties form (RK_ kind), filled from result ri (-1: the last used) */
void tools_form_go(int kind, int ri);    /* its settings computed into result ri (-1: a new one) */
void tools_uncertainty(void);         /* the readings' error carried into the answers, by Monte Carlo */
void tools_rose(int hist);            /* a rose diagram (0) or a histogram (1) in the net's place; again: the net back */           /* a slope face: the planes that could slide or topple, drawn */              /* several stresses: the faults sorted, a column "phase" */            /* slip and dilation tendency: the magnitudes, the contours, the report */              /* Michael's inversion: in words, s1 s2 s3 drawn */              /* the faults' slip and kinematic axes, in words */
void tools_sets(void);
void tools_split(void);
void tools_compare(void);
void tools_spacing(void);
void tools_text(const char *title, const char *text);   /* a page of text in a fixed font (tables line up) */

#endif
