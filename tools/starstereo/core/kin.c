/* KIN.C -- kinematic analysis of a rock slope (KIN.H) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kin.h"


#define ONE30 (1L << 30)

static s32 dot3(const dvec *a, const dvec *b) { return mulsh(a->e, b->e, 30) + mulsh(a->n, b->n, 30) + mulsh(a->u, b->u, 30); }

/* the upward normal of a plane dipping dip toward dd */
static void up_normal(s32 dd, s32 dip, dvec *n)
{
    s32 ca, sa, cd, sd;
    cordic_rot(dd, &ca, &sa); cordic_rot(dip, &cd, &sd);
    n->e = mulsh(sd, sa, 30); n->n = mulsh(sd, ca, 30); n->u = cd;
}

void kin_setup(kin_result *k, const kin_spec *s)
{
    s32 c, sn;
    k->s = *s;
    if (k->s.tlat <= 0) k->s.tlat = 30L << 16;          /* (a spec from before toppling had its own: Goodman's 30) */
    up_normal(s->dd, s->dip, &k->nf);
    up_normal(s->dd, s->phi, &k->nphi);
    k->topple_ok = s->dip > s->phi;
    up_normal(s->dd, k->topple_ok ? s->dip - s->phi : 0, &k->nslip);
    cordic_rot(s->dd, &c, &sn); k->ae = sn; k->an = c;
    cordic_rot(s->phi, &c, &sn); k->sinphi = sn;
    cordic_rot(s->lat, &c, &sn); k->coslat = c;
    cordic_rot(k->s.tlat, &c, &sn); k->coslatt = c;
}

/* a horizontal direction (he, hn) within the lateral limits of the face's dip direction (a vertical one: no) */
static int within(const kin_result *k, s32 he, s32 hn, s32 coslat)
{
    s32 len = frac_sqrt(mulsh(he, he, 30) + mulsh(hn, hn, 30));
    if (len < (1L << 16)) return 0;
    return mulsh(he, k->ae, 30) + mulsh(hn, k->an, 30) >= mulsh(coslat, len, 30);
}

int kin_zone(const kin_result *k, int mode, const dvec *d)
{
    if (mode == KM_PLANAR) {                             /* d a pole: its plane's dip vector v, tested */
        dvec n, v;
        s32 s;
        n.e = -d->e; n.n = -d->n; n.u = -d->u;           /* (the upward normal) */
        s = frac_sqrt(ONE30 - mulsh(n.u, n.u, 30));      /* sin of the dip */
        if (s < (1L << 18)) return 0;                    /* (horizontal: no dip direction) */
        v.e = divsh(mulsh(n.u, n.e, 30), s, 30); v.n = divsh(mulsh(n.u, n.n, 30), s, 30); v.u = -s;
        if (dot3(&v, &k->nf) <= 0) return 0;             /* it doesn't daylight */
        if (s <= k->sinphi) return 0;                    /* no steeper than phi: friction holds it */
        if (!k->s.nolim && !within(k, n.e, n.n, k->coslat)) return 0;
        return 1;
    }
    if (mode == KM_TOPPLE) {                             /* d a pole */
        if (!k->topple_ok) return 0;
        if (!within(k, d->e, d->n, k->coslatt)) return 0;            /* (a plane dipping into the slope: its pole toward the face) */
        return dot3(d, &k->nslip) > 0;                   /* less steep than the slip limit plane */
    }
    if (mode == KM_WEDGE) {                              /* d a line */
        if (dot3(d, &k->nf) <= 0) return 0;              /* it doesn't daylight */
        if (-d->u > k->sinphi) return 1;                 /* steeper than phi: the primary crescent */
        return dot3(d, &k->nphi) < 0 ? 2 : 0;            /* between the face and the phi plane: on one plane */
    }
    return 0;
}

/* the text column "kinematic", made (or remade) */
static int kin_column(void)
{
    int c;
    for (c = 0; c < ncols && !lower_eq(cols[c].name, "kinematic"); c++) ;
    if (c < ncols && cols[c].type != CT_TEXT) { col_delete(c); c = ncols; }
    if (c == ncols && !col_add(ncols, "kinematic", CT_TEXT, 0)) return -1;
    return c;
}

int kin_analyse(const kin_spec *s, kin_result *r, char *err)
{
    long i, j, m = 0, *idx = 0;
    char *flag = 0;                                      /* per plane: 1 planar, 2 toppling, 4 wedge, 8 wedge2 */
    int c, k;
    memset(r, 0, sizeof *r);
    if (s->dip <= 0 || s->dip > (90L << 16)) { strcpy(err, "the slope face: a dip above 0, up to 90"); return 0; }
    if (s->phi <= 0 || s->phi >= (90L << 16)) { strcpy(err, "the friction angle: between 0 and 90"); return 0; }
    if (s->lat <= 0 || s->lat > (90L << 16)) { strcpy(err, "the lateral limits: between 0 and 90"); return 0; }
    if (s->tlat < 0 || s->tlat > (90L << 16)) { strcpy(err, "toppling's lateral limits: between 0 and 90"); return 0; }
    kin_setup(r, s);
    for (i = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i])) m++;
    if (!m) { strcpy(err, "no planes in this dataset"); return 0; }
    if (m * (m - 1) / 2 > KIN_MAXPAIRS) {
        sprintf(err, "%ld planes make %ld pairs -- more than %ld: use the set means, or a selection", m, m * (m - 1) / 2, KIN_MAXPAIRS);
        return 0;
    }
    if (!(idx = (long *)malloc((size_t)m * sizeof *idx)) || !(flag = (char *)calloc((size_t)m, 1)) ||
        !(r->x = (dvec *)malloc(KIN_MAXX * sizeof *r->x)) || !(r->xz = (char *)malloc(KIN_MAXX))) {
        free(idx); free(flag); kin_free(r); strcpy(err, "out of memory"); return 0;
    }
    for (i = m = 0; i < nrows; i++) if (rows[i].kind == 0 && data_valid(&rows[i])) idx[m++] = i;
    r->planes = m;
    for (i = 0; i < m; i++) {
        const dvec *p = &rows[idx[i]].d;
        if (kin_zone(r, KM_PLANAR, p)) { r->planar++; flag[i] |= 1; }
        if (kin_zone(r, KM_TOPPLE, p)) { r->topple++; flag[i] |= 2; }
    }
    r->nx = 0;
    for (i = 0; i < m; i++) for (j = i + 1; j < m; j++) {
        dvec x;
        s32 len;
        st_cross(&rows[idx[i]].d, &rows[idx[j]].d, &x);
        len = frac_sqrt(mulsh(x.e, x.e, 30) + mulsh(x.n, x.n, 30) + mulsh(x.u, x.u, 30));
        if (len < (1L << 20)) continue;                  /* (parallel planes: no line) */
        x.e = divsh(x.e, len, 30); x.n = divsh(x.n, len, 30); x.u = divsh(x.u, len, 30);
        if (x.u > 0) { x.e = -x.e; x.n = -x.n; x.u = -x.u; }
        r->pairs++;
        k = kin_zone(r, KM_WEDGE, &x);
        if (!k) continue;
        if (k == 1) { r->wedge1++; flag[i] |= 4; flag[j] |= 4; }
        else { r->wedge2++; flag[i] |= 8; flag[j] |= 8; }
        if (r->nx < KIN_MAXX) { r->x[r->nx] = x; r->xz[r->nx] = (char)k; r->nx++; }
    }
    if ((c = kin_column()) < 0) { strcpy(err, "no room for a column \"kinematic\""); free(idx); free(flag); kin_free(r); return 0; }
    for (i = 0; i < nrows; i++) cell_clear(&rows[i], c);
    for (i = 0; i < m; i++) if (flag[i]) {
        char t[40];
        t[0] = 0;
        if (flag[i] & 1) strcat(t, "planar ");
        if (flag[i] & 2) strcat(t, "toppling ");
        if (flag[i] & 4) strcat(t, "wedge ");
        else if (flag[i] & 8) strcat(t, "wedge2 ");
        t[strlen(t) - 1] = 0;
        cell_put(&rows[idx[i]], c, t);
    }
    changed = 1;
    free(idx); free(flag);
    return 1;
}
void kin_free(kin_result *r) { free(r->x); free(r->xz); r->x = 0; r->xz = 0; r->nx = 0; }
