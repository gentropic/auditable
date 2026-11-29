/* STATDATA.H -- the statistics over the active dataset: the report's added part, Terzaghi weights as a column */
#ifndef STATDATA_H
#define STATDATA_H

#include "stats.h"

/* the statistics past the tensor, for the report (lines ended by nl: "\n" or "\r\n"); out holds 900 */
void stat_report_more(char *out, const char *nl);
/* Terzaghi weights for a scanline or a hole along `line`, capped at wmax, into the column "terzaghi" (made, or
   filled again), which then weights the statistics; the rows weighted, or -1: no room for a column */
long stat_terzaghi_column(const dvec *line, s32 wmax, char *msg);
int  stat_weight_by(const char *colname, char *msg);   /* a number column weights the statistics ("" or 0: none) */
/* the Fisher mean, its a95 cone and (n <= 1000, unweighted) the bootstrap's, drawn as constructions; 0: too few */
int  stat_cone_overlays(char *msg);

#endif
