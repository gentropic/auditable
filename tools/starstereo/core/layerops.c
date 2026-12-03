/*
 * LAYEROPS.C -- a dataset turned: about an axis, untilted by its bedding, a
 * plunging fold axis levelled, a declination applied. The source stays as it
 * is; the turned rows are a new layer, and its history line says every step
 * that made it ("untilted by 090/30; declination +12.5"), saved in the .SSD:
 * a restoration in stages, each one written down.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "layerops.h"
#include "data.h"
#include "doc.h"

void rot_describe(const rot_spec *r, char *s)
{
    char a[12], b[12];
    s32 tr, pl;
    switch (r->mode) {
    case ROT_AXIS: { char g[12]; st_to_line(&r->axis, &tr, &pl); fdeg(a, tr, 3); fdeg(b, pl, 2); fval(g, r->angle); sprintf(s, "turned %s about %s/%s", g, a, b); } break;
    case ROT_UNTILT: fdeg(a, r->dd, 3); fdeg(b, r->dip, 2); sprintf(s, "untilted by %s/%s", a, b); break;
    case ROT_LEVEL: st_to_line(&r->axis, &tr, &pl); fdeg(a, tr, 3); fdeg(b, pl, 2); sprintf(s, "axis %s/%s levelled", a, b); break;
    default: fval(a, r->angle < 0 ? -r->angle : r->angle); sprintf(s, "declination %s%s", r->angle < 0 ? "-" : "+", a); break;
    }
}

static void turn(const rot_spec *r, const dvec *v, dvec *o)
{
    dvec down;
    switch (r->mode) {
    case ROT_AXIS: geo_rotate(v, &r->axis, r->angle, o); break;
    case ROT_UNTILT: geo_untilt(v, r->dd, r->dip, o); break;
    case ROT_LEVEL: geo_level(v, &r->axis, o); break;
    default: down.e = 0; down.n = 0; down.u = -FRAC_ONE; geo_rotate(v, &down, r->angle, o); break;   /* clockwise from above */
    }
}

long rot_to_layer(const rot_spec *r, const char *name, char *msg)
{
    held_row *h;
    coldef *cd = 0;
    long i, j = 0, made;
    int nc = ncols;
    char step[60], hist[HIST];
    if (!nrows) { strcpy(msg, "nothing to turn"); return 0; }
    if (!(h = (held_row *)calloc((size_t)nrows, sizeof *h))) { strcpy(msg, "no memory"); return -1; }
    if (nc && !(cd = (coldef *)malloc(nc * sizeof *cd))) { free(h); strcpy(msg, "no memory"); return -1; }
    if (nc) memcpy(cd, cols, nc * sizeof *cd);
    for (i = 0; i < nrows; i++) {
        if (!held_take(&h[j], &rows[i], nc)) break;
        if (data_valid(&rows[i])) {
            dvec o;
            turn(r, &rows[i].d, &o);
            st_lower(&o);
            if (rows[i].kind) st_to_line(&o, &h[j].a1, &h[j].a2); else st_to_plane(&o, &h[j].a1, &h[j].a2);
        }
        j++;
    }
    rot_describe(r, step);
    strcpy(hist, data_hist);
    made = doc_from_held(name, h, j, cd, nc);
    held_free(h, j, nc);
    free(h); free(cd);
    if (made < 0) { strcpy(msg, "a document holds " MAXDS_SAY " datasets at most"); return -1; }
    if (hist[0] && strlen(hist) + strlen(step) + 3 < HIST) { strcpy(data_hist, hist); strcat(data_hist, "; "); strcat(data_hist, step); }
    else strcpy(data_hist, step);
    sprintf(msg, "%ld rows into a new layer: %.80s", made, data_hist);   /* (callers' buffers: 120 and up) */
    return made;
}
