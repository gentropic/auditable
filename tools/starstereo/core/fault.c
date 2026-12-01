/*
 * FAULT.C -- faults: the slip columns, the sense, the hanging wall's movement, the kinematic axes (FAULT.H).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fault.h"

long fault_nd;
const char *const fault_sense_name[5] = { "unknown", "normal", "reverse", "dextral", "sinistral" };

/* a name as wuffle compares them: lower case, letters and digits only */
static void squash(const char *s, char *o, int size)
{
    int k = 0;
    for (; *s && k < size - 1; s++) {
        char c = *s >= 'A' && *s <= 'Z' ? (char)(*s + 32) : *s;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) o[k++] = c;
    }
    o[k] = 0;
}
static int one_of(const char *s, const char *const *names)
{
    for (; *names; names++) if (!strcmp(s, *names)) return 1;
    return 0;
}
static const char *const TREND[] = { "trend", "tr", "trd", "lineationtrend", "azimuth", "az", "bearing", "plungeazimuth", "plungeaz",
    "plungedirection", "plungedir", "trendazimuth", "lineationazimuth", "slicktrend", "striatrend", "sliptrend", 0 };
static const char *const PLUNGE[] = { "plunge", "pl", "plg", "lineationplunge", "plungeangle", "lineplunge", "slickplunge", "striaplunge",
    "slipplunge", 0 };
static const char *const RAKE[] = { "rake", "pitch", "slickrake", "striarake", 0 };
static const char *const SENSE[] = { "sense", "slipsense", "kinematics", "kin", "movement", 0 };

int fault_find_cols(fault_cols *fc)
{
    int c;
    char s[CNAME];
    fc->trend = fc->plunge = fc->rake = fc->sense = -1;
    for (c = 0; c < ncols; c++) {
        squash(cols[c].name, s, sizeof s);
        if (fc->trend < 0 && cols[c].type == CT_NUM && one_of(s, TREND)) fc->trend = c;
        else if (fc->plunge < 0 && cols[c].type == CT_NUM && one_of(s, PLUNGE)) fc->plunge = c;
        else if (fc->rake < 0 && cols[c].type == CT_NUM && one_of(s, RAKE)) fc->rake = c;
        else if (fc->sense < 0 && one_of(s, SENSE)) fc->sense = c;
    }
    if (fc->trend < 0 || fc->plunge < 0) fc->trend = fc->plunge = -1;
    return fc->trend >= 0 || fc->rake >= 0;
}

int fault_sense_of(const char *t)
{
    char s[24];
    squash(t, s, sizeof s);
    if (!strncmp(s, "normal", 6)) return FS_NORMAL;
    if (!strncmp(s, "reverse", 7) || !strncmp(s, "inverse", 7) || !strncmp(s, "thrust", 6)) return FS_REVERSE;
    if (!strncmp(s, "dextral", 7) || !strncmp(s, "rightlateral", 12)) return FS_DEXTRAL;
    if (!strncmp(s, "sinistral", 9) || !strncmp(s, "leftlateral", 11)) return FS_SINISTRAL;
    while (*t == ' ') t++;                                /* one character (as typed: + and - survive) */
    if (t[0] && (!t[1] || t[1] == ' ')) switch (t[0]) {
        case 'n': case 'N': case '2': case '-': return FS_NORMAL;
        case 'r': case 'R': case 'i': case 'I': case '1': case '+': return FS_REVERSE;
        case 'd': case 'D': case '3': return FS_DEXTRAL;
        case 's': case 'S': case 'l': case 'L': case '4': return FS_SINISTRAL;
    }
    return FS_NONE;
}

/* a number cell as Q16.16 degrees (its decimals honoured), or NOVAL */
static s32 deg_cell(const row *w, int c)
{
    s32 v = w->x[c].v, p10 = 1;
    int k, dec = cols[c].dec;
    if (!CELL_FINITE(v)) return NOVAL;               /* (empty, or inf: no angle) */
    for (k = 0; k < dec; k++) p10 *= 10;
    return divsh(v, p10, 16);                             /* (the full product: 359.99 in 2 decimals is past 32 bits << 16) */
}
static void neg(dvec *d) { d->e = -d->e; d->n = -d->n; d->u = -d->u; }
/* a plane's normal pointing up (a horizontal one: east, then north) -- the sign the kinematics need */
static void upward(const dvec *pole, dvec *up)
{
    *up = *pole;
    if (up->u < 0 || (up->u == 0 && (up->e < 0 || (up->e == 0 && up->n < 0)))) neg(up);
}
/* the right-hand-rule strike of a plane (unit, horizontal) from its upward normal: (-n, e)/h; a horizontal plane: north */
static void strike_of(const dvec *up, dvec *s)
{
    s->e = -up->n; s->n = up->e; s->u = 0;
    if (s->e == 0 && s->n == 0) { s->n = 1L << 30; return; }
    st_unit(s);
}

int fault_of(const row *w, const fault_cols *fc, fault_t *f)
{
    dvec up, st, dd;
    s32 a, b, c;
    if (w->kind != 0 || !data_valid(w) || !w->x || (fc->trend < 0 && fc->rake < 0)) return 0;
    f->pole = w->d;
    upward(&w->d, &up);
    if (fc->trend >= 0) {
        if ((a = deg_cell(w, fc->trend)) == NOVAL || (b = deg_cell(w, fc->plunge)) == NOVAL) return 0;
        st_line(a, b, &f->line);
    } else {                                              /* a rake from the strike (RHR): strike cos r + dip-down sin r */
        s32 cs, sn;
        if ((a = deg_cell(w, fc->rake)) == NOVAL) return 0;
        a %= FIX(180); if (a < 0) a += FIX(180);
        strike_of(&up, &st);
        st_cross(&st, &up, &dd);                          /* strike x up = down the dip */
        cordic_rot(a, &cs, &sn);
        f->line.e = mulsh(st.e, cs, 30) + mulsh(dd.e, sn, 30);
        f->line.n = mulsh(st.n, cs, 30) + mulsh(dd.n, sn, 30);
        f->line.u = mulsh(st.u, cs, 30) + mulsh(dd.u, sn, 30);
        st_unit(&f->line); st_lower(&f->line);
    }
    c = st_dot(&up, &f->line); if (c < 0) c = -c;
    f->off = FIX(90) - frac_acos(c);                      /* 90 - (the angle to the normal) */
    f->sense = fc->sense >= 0 && cols[fc->sense].type == CT_TEXT && w->x[fc->sense].s ? fault_sense_of(w->x[fc->sense].s) : FS_NONE;
    if (fc->sense >= 0 && cols[fc->sense].type == CT_NUM && w->x[fc->sense].v != NOVAL) {   /* a number column: 1..4 */
        long v = w->x[fc->sense].v;
        int k;
        for (k = 0; k < cols[fc->sense].dec; k++) v /= 10;
        f->sense = v >= 1 && v <= 4 ? (v == 1 ? FS_REVERSE : v == 2 ? FS_NORMAL : v == 3 ? FS_DEXTRAL : FS_SINISTRAL) : FS_NONE;
    }
    if (f->sense == FS_NONE) { f->slip = f->line; return 1; }
    /* the line put back on its plane, then pointed the way the hanging wall moved */
    f->slip.e = f->line.e - mulsh(up.e, st_dot(&up, &f->line), 30);
    f->slip.n = f->line.n - mulsh(up.n, st_dot(&up, &f->line), 30);
    f->slip.u = f->line.u - mulsh(up.u, st_dot(&up, &f->line), 30);
    if (f->slip.e == 0 && f->slip.n == 0 && f->slip.u == 0) { f->sense = FS_NONE; f->slip = f->line; return 1; }   /* (the line WAS the normal) */
    st_unit(&f->slip);
    switch (f->sense) {
    case FS_NORMAL: if (f->slip.u > 0) neg(&f->slip); break;
    case FS_REVERSE: if (f->slip.u < 0) neg(&f->slip); break;
    default:
        strike_of(&up, &st);
        if (f->sense == FS_DEXTRAL ? st_dot(&st, &f->slip) > 0 : st_dot(&st, &f->slip) < 0) neg(&f->slip);
    }
    return 1;
}

void fault_pt(const fault_t *f, dvec *p, dvec *t, dvec *b)
{
    dvec up;
    upward(&f->pole, &up);
    p->e = up.e - f->slip.e; p->n = up.n - f->slip.n; p->u = up.u - f->slip.u;   /* (|up - slip| is sqrt 2: Q2.30 holds it) */
    t->e = up.e + f->slip.e; t->n = up.n + f->slip.n; t->u = up.u + f->slip.u;
    st_unit(p); st_unit(t);
    st_cross(&up, &f->slip, b); st_unit(b);
    st_lower(p); st_lower(t); st_lower(b);
}

int fault_kinematic(fault_kin *k)
{
    fault_cols fc;
    fault_t f;
    acc64 S[6], off;
    s32 T[6];
    long i;
    int j;
    dvec up;
    memset(k, 0, sizeof *k);
    if (!fault_find_cols(&fc)) return 0;
    for (j = 0; j < 6; j++) acc_zero(&S[j]);
    acc_zero(&off);
    for (i = 0; i < nrows; i++) {
        if (!fault_of(&rows[i], &fc, &f)) continue;
        k->faults++;
        acc_add(&off, f.off);
        if (f.off > k->off_max) k->off_max = f.off;
        if (f.sense == FS_NONE) continue;
        k->sensed++;
        upward(&f.pole, &up);
        /* (n s + s n)/2: each entry |.| <= 1 */
        acc_add(&S[0], mulsh(up.e, f.slip.e, 30));
        acc_add(&S[1], (mulsh(up.e, f.slip.n, 30) + mulsh(up.n, f.slip.e, 30)) / 2);
        acc_add(&S[2], (mulsh(up.e, f.slip.u, 30) + mulsh(up.u, f.slip.e, 30)) / 2);
        acc_add(&S[3], mulsh(up.n, f.slip.n, 30));
        acc_add(&S[4], (mulsh(up.n, f.slip.u, 30) + mulsh(up.u, f.slip.n, 30)) / 2);
        acc_add(&S[5], mulsh(up.u, f.slip.u, 30));
    }
    if (k->faults) k->off_mean = acc_div(&off, (s32)k->faults);
    if (!k->sensed) return 1;
    for (j = 0; j < 6; j++) T[j] = acc_div(&S[j], (s32)k->sensed);
    if (!st_eigen3(T, &k->M)) return 1;                  /* (no preferred axes: they cancel) */
    k->ok = 1;
    k->t = k->M.vec[0]; k->b = k->M.vec[1]; k->p = k->M.vec[2];
    return 1;
}

long fault_dihedra(int pj, long *counts)
{
    fault_cols fc;
    fault_t f;
    dvec *nv = 0, *sv = 0, node;
    long i, m = 0, c;
    s32 step = divsh(2, G - 1, 30), x, y, h, lim, limh, a, b;
    int ii, j;
    if (!fault_find_cols(&fc)) return 0;
    for (i = 0; i < nrows; i++) if (fault_of(&rows[i], &fc, &f) && f.sense != FS_NONE) m++;
    if (!m || !(nv = (dvec *)malloc((size_t)m * sizeof *nv)) || !(sv = (dvec *)malloc((size_t)m * sizeof *sv))) { free(nv); return 0; }
    for (i = m = 0; i < nrows; i++) if (fault_of(&rows[i], &fc, &f) && f.sense != FS_NONE) { upward(&f.pole, &nv[m]); sv[m] = f.slip; m++; }
    /* the nodes as st_counts_row walks them (STEREO.C): the same grid, the same rim */
    lim = (1L << 30) + step + step / 2;
    limh = mulsh(lim, lim, 31);
    if (limh < (1L << 29) + (1L << 30) / 100) limh = (1L << 29) + (1L << 30) / 100;
    for (j = 0; j < G; j++) {
        y = (1L << 30) - j * step;
        for (ii = 0; ii < G; ii++) {
            long *o = counts + (long)j * G + ii;
            x = -(1L << 30) + ii * step;
            *o = -1;
            if ((x < 0 ? -x : x) > (9L << 27) || (y < 0 ? -y : y) > (9L << 27)) continue;
            h = mulsh(x, x, 31) + mulsh(y, y, 31);
            if (h > limh || !st_inverse(x, y, pj, &node)) continue;
            for (c = 0, i = 0; i < m; i++) {           /* (nv: the UPWARD normals -- the pole's sign flips the quadrants) */
                a = st_dot(&node, &nv[i]); b = st_dot(&node, &sv[i]);
                if ((a > 0 && b < 0) || (a < 0 && b > 0)) c++;
            }
            *o = c;
        }
    }
    free(nv); free(sv);
    return m;
}

/* ---- the stress inversion (Michael 1984): FAULT.H ---- */
/* one fault's three equations, halved (every coefficient then within +-1, so Q2.30 holds them and their products):
   the slip's components as the deviatoric tension T (t11 t12 t13 t22 t23; t33 = -t11 - t22) acting on the upward
   normal n: s = T n - (n.T n) n */
static void rows3(const dvec *up, s32 A[3][5])
{
    s32 n[3], dT[5][3], ds[5];
    int j, k;
    n[0] = up->e; n[1] = up->n; n[2] = up->u;
    /* d(Tn)/dt and d(n.Tn)/dt for each unknown */
    dT[0][0] = n[0]; dT[0][1] = 0;    dT[0][2] = -n[2]; ds[0] = mulsh(n[0], n[0], 30) - mulsh(n[2], n[2], 30);
    dT[1][0] = n[1]; dT[1][1] = n[0]; dT[1][2] = 0;     ds[1] = 2 * mulsh(n[0], n[1], 30);
    dT[2][0] = n[2]; dT[2][1] = 0;    dT[2][2] = n[0];  ds[2] = 2 * mulsh(n[0], n[2], 30);
    dT[3][0] = 0;    dT[3][1] = n[1]; dT[3][2] = -n[2]; ds[3] = mulsh(n[1], n[1], 30) - mulsh(n[2], n[2], 30);
    dT[4][0] = 0;    dT[4][1] = n[2]; dT[4][2] = n[1];  ds[4] = 2 * mulsh(n[1], n[2], 30);
    for (k = 0; k < 3; k++) for (j = 0; j < 5; j++) A[k][j] = (dT[j][k] >> 1) - (mulsh(ds[j], n[k], 30) >> 1);
}
/* the fit, over the faults idx[0..m-1] (or all m when idx is 0): x the deviatoric tension in Q8.24. 0: singular */
static int michael_fit(const dvec *up, const dvec *sl, const long *idx, long m, s32 x[5])
{
    acc64 M[5][5], v[5];
    s32 A[3][5], a[5][5], b[5], L[5][5], d[5], y[5], s[3], t;
    long i;
    int j, k, q;
    for (j = 0; j < 5; j++) { acc_zero(&v[j]); for (k = 0; k < 5; k++) acc_zero(&M[j][k]); }
    for (i = 0; i < m; i++) {
        long f = idx ? idx[i] : i;
        rows3(&up[f], A);
        s[0] = sl[f].e; s[1] = sl[f].n; s[2] = sl[f].u;
        for (k = 0; k < 3; k++) for (j = 0; j < 5; j++) {
            acc_add(&v[j], mulsh(A[k][j], s[k], 30));
            for (q = j; q < 5; q++) acc_add(&M[j][q], mulsh(A[k][j], A[k][q], 30));
        }
    }
    /* the normal equations, averaged, in Q8.24: (A/2)'(A/2) y = (A/2)' s, so y = 2x */
    for (j = 0; j < 5; j++) {
        b[j] = acc_div(&v[j], (s32)m) >> 6;
        for (q = j; q < 5; q++) a[j][q] = a[q][j] = acc_div(&M[j][q], (s32)m) >> 6;
    }
    /* L D L' (symmetric positive definite: no pivoting) */
    for (j = 0; j < 5; j++) {
        t = a[j][j];
        for (k = 0; k < j; k++) t -= mulsh(mulsh(L[j][k], L[j][k], 24), d[k], 24);
        if (t < (a[j][j] >> 12) || t < 64) return 0;      /* (a pivot gone to nothing: the faults don't fix this stress) */
        d[j] = t;
        for (i = j + 1; i < 5; i++) {
            t = a[i][j];
            for (k = 0; k < j; k++) t -= mulsh(mulsh(L[i][k], L[j][k], 24), d[k], 24);
            L[i][j] = divsh(t, d[j], 24);
        }
    }
    for (i = 0; i < 5; i++) { t = b[i]; for (k = 0; k < i; k++) t -= mulsh(L[i][k], y[k], 24); y[i] = t; }
    for (i = 0; i < 5; i++) y[i] = divsh(y[i], d[i], 24);
    for (i = 4; i >= 0; i--) { t = y[i]; for (k = i + 1; k < 5; k++) t -= mulsh(L[k][i], x[k], 24); x[i] = t; }
    for (i = 0; i < 5; i++) x[i] /= 2;
    return 1;
}
/* the tension tensor scaled into Q2.30 (its largest entry about 1/2: the directions and phi don't mind a scale) */
static void tensor_of(const s32 x[5], s32 T[6])
{
    s32 e[6], m = 0;
    int k, sh = 0;
    e[0] = x[0]; e[1] = x[1]; e[2] = x[2]; e[3] = x[3]; e[4] = x[4]; e[5] = -x[0] - x[3];
    for (k = 0; k < 6; k++) if ((e[k] < 0 ? -e[k] : e[k]) > m) m = e[k] < 0 ? -e[k] : e[k];
    if (!m) m = 1;
    while (m < (1L << 28)) { m <<= 1; sh++; }
    while (m >= (1L << 29)) { m >>= 1; sh--; }
    for (k = 0; k < 6; k++) T[k] = sh >= 0 ? e[k] << sh : e[k] >> -sh;
}
/* the principal stresses: T is tension positive, so sigma1 (most compressive) is its LEAST eigenvalue's axis */
static int principal(const s32 x[5], dvec *s1, dvec *s2, dvec *s3, s32 *phi)
{
    s32 T[6];
    st_eigen E;
    tensor_of(x, T);
    if (!st_eigen3(T, &E) || E.val[0] - E.val[2] <= 0) return 0;
    *s1 = E.vec[2]; *s2 = E.vec[1]; *s3 = E.vec[0];
    *phi = divsh(E.val[0] - E.val[1], E.val[0] - E.val[2], 16);   /* (s2 - s3)/(s1 - s3), compression positive */
    return 1;
}
static s32 axial(const dvec *a, const dvec *b) { s32 c = st_dot(a, b); return frac_acos(c < 0 ? -c : c); }
static int cmp_s32(const void *a, const void *b) { s32 x = *(const s32 *)a, y = *(const s32 *)b; return x < y ? -1 : x > y; }
/* mulberry32: a small generator good enough that its draws don't line up (an LCG's did, in the girdle test) */
static unsigned long mb_state;
static unsigned long mb32(void)
{
    unsigned long t;
    mb_state = (mb_state + 0x6D2B79F5UL) & 0xFFFFFFFFUL;
    t = mb_state;
    t = ((t ^ (t >> 15)) * (t | 1)) & 0xFFFFFFFFUL;
    t ^= (t + ((t ^ (t >> 7)) * (t | 61))) & 0xFFFFFFFFUL;
    return (t ^ (t >> 14)) & 0xFFFFFFFFUL;
}

int fault_invert(fault_stress *r, int boot, char *err)
{
    fault_cols fc;
    fault_t f;
    dvec *up = 0, *sl = 0, b1, b2, b3;
    s32 x[5], T[6], *a1 = 0, *a3 = 0, *ph = 0, bp;
    long i, m = 0, *idx = 0;
    acc64 mis;
    int k, ok = 0;
    memset(r, 0, sizeof *r);
    if (!fault_find_cols(&fc)) { strcpy(err, "no faults here: no slip columns (trend and plunge, or rake)"); return 0; }
    for (i = 0; i < nrows; i++) if (fault_of(&rows[i], &fc, &f) && f.sense != FS_NONE) m++;
    if (m < 4) { sprintf(err, "%ld fault%s with a sense of movement: a stress needs 4 or more", m, m == 1 ? "" : "s"); return 0; }
    if (!(up = (dvec *)malloc((size_t)m * sizeof *up)) || !(sl = (dvec *)malloc((size_t)m * sizeof *sl))) { free(up); strcpy(err, "out of memory"); return 0; }
    for (i = m = 0; i < nrows; i++) if (fault_of(&rows[i], &fc, &f) && f.sense != FS_NONE) { upward(&f.pole, &up[m]); sl[m] = f.slip; m++; }
    if (!michael_fit(up, sl, 0, m, x) || !principal(x, &r->s1, &r->s2, &r->s3, &r->phi)) {
        strcpy(err, "the faults don't fix a stress (all alike, or nearly)"); goto done;
    }
    r->n = m;
    /* the misfits: each slip against the shear the fitted stress puts on its plane */
    tensor_of(x, T);
    acc_zero(&mis);
    for (i = 0; i < m; i++) {
        dvec tn, tau;
        s32 nn, ang;
        tn.e = mulsh(T[0], up[i].e, 30) + mulsh(T[1], up[i].n, 30) + mulsh(T[2], up[i].u, 30);
        tn.n = mulsh(T[1], up[i].e, 30) + mulsh(T[3], up[i].n, 30) + mulsh(T[4], up[i].u, 30);
        tn.u = mulsh(T[2], up[i].e, 30) + mulsh(T[4], up[i].n, 30) + mulsh(T[5], up[i].u, 30);
        nn = st_dot(&tn, &up[i]);
        tau.e = tn.e - mulsh(nn, up[i].e, 30); tau.n = tn.n - mulsh(nn, up[i].n, 30); tau.u = tn.u - mulsh(nn, up[i].u, 30);
        if ((tau.e < 0 ? -tau.e : tau.e) + (tau.n < 0 ? -tau.n : tau.n) + (tau.u < 0 ? -tau.u : tau.u) < (1L << 12)) ang = FIX(90);   /* (no shear on it) */
        else { st_unit(&tau); ang = frac_acos(st_dot(&tau, &sl[i])); }
        acc_add(&mis, ang);
        if (ang > r->misfit_max) r->misfit_max = ang;
        k = (int)(ang / FIX(10)); if (k > 17) k = 17;
        r->hist[k]++;
    }
    r->misfit_mean = acc_div(&mis, (s32)m);
    ok = 1;
    fault_last = *r; fault_have = 1;                     /* (the program's stress now: before the bootstrap, then again) */
    /* the bootstrap */
    if (boot > 0 && m < 65536L && (idx = (long *)malloc((size_t)m * sizeof *idx)) != 0 && (a1 = (s32 *)malloc((size_t)boot * sizeof *a1)) != 0 &&
        (a3 = (s32 *)malloc((size_t)boot * sizeof *a3)) != 0 && (ph = (s32 *)malloc((size_t)boot * sizeof *ph)) != 0) {
        int done = 0, b;
        mb_state = 1;                                     /* (the same every time: a figure that doesn't change on its own) */
        for (b = 0; b < boot; b++) {
            for (i = 0; i < m; i++) {                     /* floor(x / 2^32 * m) in 32-bit pieces (m < 65536): wuffle's draw */
                unsigned long u = mb32(), hi = u >> 16, lo = u & 0xFFFFUL;
                idx[i] = (long)((hi * (unsigned long)m + ((lo * (unsigned long)m) >> 16)) >> 16);
            }
            if (!michael_fit(up, sl, idx, m, x) || !principal(x, &b1, &b2, &b3, &bp)) continue;
            a1[done] = axial(&b1, &r->s1); a3[done] = axial(&b3, &r->s3); ph[done] = bp; done++;
        }
        if (done >= 20) {
            qsort(a1, (size_t)done, sizeof *a1, cmp_s32); qsort(a3, (size_t)done, sizeof *a3, cmp_s32); qsort(ph, (size_t)done, sizeof *ph, cmp_s32);
            r->boot = done;
            r->c1 = a1[(long)done * 95 / 100]; r->c3 = a3[(long)done * 95 / 100];
            r->phi_lo = ph[(long)done * 25 / 1000]; r->phi_hi = ph[(long)done * 975 / 1000 < done ? (long)done * 975 / 1000 : done - 1];
        }
    }
done:
    if (ok) fault_last = *r;                             /* (with its confidence, when the bootstrap ran) */
    free(up); free(sl); free(idx); free(a1); free(a3); free(ph);
    return ok;
}

/* ---- the stress held, and the tendencies (FAULT.H) ---- */
fault_stress fault_last;
int fault_have, fault_mags;
s32 fault_s1mag, fault_s3mag, fault_pf;

void fault_on_plane(const fault_stress *S, const dvec *pole, s32 *sn, s32 *tau)
{
    s32 l1 = st_dot(pole, &S->s1), l2 = st_dot(pole, &S->s2), a = mulsh(l1, l1, 30), b = mulsh(l2, l2, 30), ph = S->phi << 14, t2;
    /* the traction in the principal frame is (l1, phi l2, 0): sn its part along the normal, tau the rest */
    *sn = a + mulsh(ph, b, 30);
    t2 = a + mulsh(mulsh(ph, ph, 30), b, 30) - mulsh(*sn, *sn, 30);
    *tau = t2 > 0 ? frac_sqrt(t2) : 0;
}
s32 fault_slip_tendency(s32 sn, s32 tau)
{
    s32 d = fault_s1mag - fault_s3mag, nn;
    if (!fault_mags) return -1;
    nn = fault_s3mag + mulsh(sn, d, 30) - fault_pf;
    if (nn <= 0) return 0x7FFFFFFFL;
    return divsh(mulsh(tau, d, 30), nn, 16);
}
void fault_tendency_grid(int which, int pj, long *grid)
{
    s32 step = divsh(2, G - 1, 30), x, y, h, lim, limh, sn, tau, ts, most = 0;
    dvec node;
    int i, j;
    for (i = 0; i < G * G; i++) grid[i] = -1;
    if (!fault_have || (which == 1 && !fault_mags)) return;
    lim = (1L << 30) + step + step / 2;                  /* (the nodes as st_counts_row walks them) */
    limh = mulsh(lim, lim, 31);
    if (limh < (1L << 29) + (1L << 30) / 100) limh = (1L << 29) + (1L << 30) / 100;
    for (j = 0; j < G; j++) {
        y = (1L << 30) - j * step;
        for (i = 0; i < G; i++) {
            long *o = grid + (long)j * G + i;
            x = -(1L << 30) + i * step;
            if ((x < 0 ? -x : x) > (9L << 27) || (y < 0 ? -y : y) > (9L << 27)) continue;
            h = mulsh(x, x, 31) + mulsh(y, y, 31);
            if (h > limh || !st_inverse(x, y, pj, &node)) continue;
            fault_on_plane(&fault_last, &node, &sn, &tau);
            if (which == 2) { *o = 1000L - (long)(((s32)(sn >> 14) * 1000L) >> 16); continue; }   /* 1000 (1 - sn) */
            ts = fault_slip_tendency(sn, tau);
            if (ts > FIX(100)) ts = FIX(100);             /* (an opening plane: past any other) */
            *o = ts;
            if (ts > most) most = ts;
        }
    }
    if (which == 1) for (i = 0; i < G * G; i++) if (grid[i] >= 0) grid[i] = most > 0 ? (long)((divsh((s32)grid[i], most, 16) * 1000L) >> 16) : 0;
}

/* ---- the rotational optimisation (FAULT.H) ---- */
/* a fault's predicted slip under the stress (axes e1 e2 e3, s1 the most compressive; compression 1, phi, 0): the
   shear the footwall puts on the hanging wall, -(C n - (n.C n) n), n the upward normal. Its (1 - cos) to the slip seen,
   Q2.30; and the angle, if asked */
static s32 one_misfit(const dvec *e, s32 ph30, const dvec *up, const dvec *sl, s32 *ang)
{
    s32 l1 = st_dot(up, &e[0]), l2 = st_dot(up, &e[1]), c1 = l1, c2 = mulsh(ph30, l2, 30), sn, c;
    dvec t;
    t.e = mulsh(c1, e[0].e, 30) + mulsh(c2, e[1].e, 30);  /* C n, in the world: l1 e1 + phi l2 e2 */
    t.n = mulsh(c1, e[0].n, 30) + mulsh(c2, e[1].n, 30);
    t.u = mulsh(c1, e[0].u, 30) + mulsh(c2, e[1].u, 30);
    sn = st_dot(&t, up);
    t.e = -(t.e - mulsh(sn, up->e, 30)); t.n = -(t.n - mulsh(sn, up->n, 30)); t.u = -(t.u - mulsh(sn, up->u, 30));
    if ((t.e < 0 ? -t.e : t.e) + (t.n < 0 ? -t.n : t.n) + (t.u < 0 ? -t.u : t.u) < (1L << 12)) { if (ang) *ang = FIX(90); return 1L << 30; }
    st_unit(&t);
    c = st_dot(&t, sl);
    if (ang) *ang = frac_acos(c);
    return (1L << 30) - c;
}
static s32 total_misfit(const dvec *e, s32 phi, const dvec *up, const dvec *sl, long m)
{
    acc64 a;
    long i;
    s32 ph30 = phi << 14;
    acc_zero(&a);
    for (i = 0; i < m; i++) acc_add(&a, one_misfit(e, ph30, &up[i], &sl[i], 0) >> 6);   /* (>> 6: m of them fit the sum) */
    return acc_div(&a, (s32)m);
}
/* the frame turned by deg about its own axis k: the other two rotate in their plane */
static void turn(dvec *e, int k, s32 deg)
{
    int a = (k + 1) % 3, b = (k + 2) % 3;
    s32 cs, sn;
    dvec x = e[a], y = e[b];
    cordic_rot(deg, &cs, &sn);
    e[a].e = mulsh(cs, x.e, 30) + mulsh(sn, y.e, 30); e[a].n = mulsh(cs, x.n, 30) + mulsh(sn, y.n, 30); e[a].u = mulsh(cs, x.u, 30) + mulsh(sn, y.u, 30);
    e[b].e = mulsh(cs, y.e, 30) - mulsh(sn, x.e, 30); e[b].n = mulsh(cs, y.n, 30) - mulsh(sn, x.n, 30); e[b].u = mulsh(cs, y.u, 30) - mulsh(sn, x.u, 30);
    st_unit(&e[a]); st_unit(&e[b]);
}
/* the search itself, on any set of faults: e (a right-handed frame, e[0] s1) and phi turned and moved in place */
static void opt_search(dvec *e, s32 *phi, const dvec *up, const dvec *sl, long m)
{
    static const s32 steps[] = { FIX(10), FIX(5), FIX(2), FIX(1), FIX(1) / 2, FIX(1) / 5, FIX(1) / 10, FIX(1) / 20 };
    dvec tr[3];
    s32 best = total_misfit(e, *phi, up, sl, m), v, dphi;
    int st, k, sg, better, rounds;
    for (st = 0; st < (int)(sizeof steps / sizeof steps[0]); st++) {
        dphi = steps[st] / 100;                          /* (phi in steps of a hundredth of the angle's degrees: 0.1 .. 0.0005) */
        for (rounds = 0; rounds < 60; rounds++) {
            better = 0;
            for (k = 0; k < 3; k++) for (sg = -1; sg <= 1; sg += 2) {
                memcpy(tr, e, sizeof tr);
                turn(tr, k, sg * steps[st]);
                if ((v = total_misfit(tr, *phi, up, sl, m)) < best) { best = v; memcpy(e, tr, sizeof tr); better = 1; }
            }
            for (sg = -1; sg <= 1; sg += 2) {
                s32 p2 = *phi + sg * dphi;
                if (p2 < 0 || p2 > FIX(1)) continue;
                if ((v = total_misfit(e, p2, up, sl, m)) < best) { best = v; *phi = p2; better = 1; }
            }
            if (!better) break;
        }
    }
}
/* the answer, as fault_invert gives one: the axes lower hemisphere, the misfits counted */
static void opt_result(fault_stress *r, const dvec *e, s32 phi, const dvec *up, const dvec *sl, long m)
{
    acc64 mis;
    long i;
    s32 ang, ph30 = phi << 14;
    int k;
    r->n = m;
    r->s1 = e[0]; r->s2 = e[1]; r->s3 = e[2];
    st_lower(&r->s1); st_lower(&r->s2); st_lower(&r->s3);
    r->phi = phi;
    r->boot = 0; r->c1 = r->c3 = r->phi_lo = r->phi_hi = 0;
    memset(r->hist, 0, sizeof r->hist);
    r->misfit_max = 0;
    acc_zero(&mis);
    for (i = 0; i < m; i++) {
        one_misfit(e, ph30, &up[i], &sl[i], &ang);
        acc_add(&mis, ang);
        if (ang > r->misfit_max) r->misfit_max = ang;
        k = (int)(ang / FIX(10)); if (k > 17) k = 17;
        r->hist[k]++;
    }
    r->misfit_mean = m ? acc_div(&mis, (s32)m) : 0;
}
/* the faults with a sense, as upward normals and slips (malloc'd: free both); their count, or -1 out of memory */
static long gather(dvec **up, dvec **sl, long *rowof)
{
    fault_cols fc;
    fault_t f;
    long i, m = 0;
    *up = *sl = 0;
    if (!fault_find_cols(&fc)) return 0;
    for (i = 0; i < nrows; i++) if (fault_of(&rows[i], &fc, &f) && f.sense != FS_NONE) m++;
    if (!m) return 0;
    if (!(*up = (dvec *)malloc((size_t)m * sizeof **up)) || !(*sl = (dvec *)malloc((size_t)m * sizeof **sl))) { free(*up); *up = 0; return -1; }
    for (i = m = 0; i < nrows; i++) if (fault_of(&rows[i], &fc, &f) && f.sense != FS_NONE) {
        upward(&f.pole, &(*up)[m]); (*sl)[m] = f.slip;
        if (rowof) rowof[m] = i;
        m++;
    }
    return m;
}
int fault_optimise(fault_stress *r, char *err)
{
    dvec *up = 0, *sl = 0, e[3];
    s32 phi;
    long m;
    if (!fault_invert(r, 0, err)) return 0;              /* (the start: Michael's; its refusals are these too) */
    if ((m = gather(&up, &sl, 0)) < 0) { strcpy(err, "out of memory"); return 0; }
    e[0] = r->s1; e[1] = r->s2;
    st_cross(&e[0], &e[1], &e[2]); st_unit(&e[2]);       /* (a right-handed frame: the turns keep it one) */
    phi = r->phi;
    opt_search(e, &phi, up, sl, m);
    opt_result(r, e, phi, up, sl, m);
    fault_last = *r; fault_have = 1;
    free(up); free(sl);
    return 1;
}

/* ---- several stresses in one dataset: the multiple inverse method (Yamaji 2000), and the faults sorted by them ---- */
/* the frame and phi of a Michael fit, right-handed (e[0] s1) */
static int fit_frame(const dvec *up, const dvec *sl, const long *idx, long m, dvec *e, s32 *phi)
{
    s32 x[5];
    if (!michael_fit(up, sl, idx, m, x) || !principal(x, &e[0], &e[1], &e[2], phi)) return 0;
    st_cross(&e[0], &e[1], &e[2]); st_unit(&e[2]);
    return 1;
}
int fault_separate(fault_phases *P, int want, char *err)
{
    dvec *up = 0, *sl = 0, (*fr)[3] = 0, *pu = 0, *ps = 0, e[3];
    s32 *phs = 0, ang, best, phi, tol = FIX(20);         /* (a fault explained: its slip within 20 degrees of the stress's) */
    long *rowof = 0, *ph = 0, i, m, S = 0, idx[4], need;
    int every = 0;                                       /* every subset of 4 (few faults), or drawn */
    int k, q, it, ok = 0, c;
    memset(P, 0, sizeof *P);
    if (want < 0 || want > MAXPH) want = 0;
    {   fault_cols fc;
        if (!fault_find_cols(&fc)) { strcpy(err, "no faults here: no slip columns (trend and plunge, or rake)"); return 0; } }
    if (!(rowof = (long *)malloc((size_t)(nrows + 1) * sizeof *rowof))) { strcpy(err, "out of memory"); return 0; }
    if ((m = gather(&up, &sl, rowof)) < 0) { strcpy(err, "out of memory"); free(rowof); return 0; }
    if (m < 8) { sprintf(err, "%ld faults with a sense: sorting them by stress needs 8 or more", m); goto done; }
    /* the subsets of 4: every one, if there are few enough; else 3000 drawn */
    if (m < 40) {                                        /* (C(39, 4) = 82251: counted without overflow; more is drawn) */
        long all = m * (m - 1) / 2 * (m - 2) / 3 * (m - 3) / 4;
        if (all <= 3000) { S = all; every = 1; }
    }
    if (!every) S = 3000;
    if (!(fr = (dvec (*)[3])malloc((size_t)S * sizeof *fr)) || !(phs = (s32 *)malloc((size_t)S * sizeof *phs)) ||
        !(ph = (long *)malloc((size_t)m * sizeof *ph)) || !(pu = (dvec *)malloc((size_t)m * sizeof *pu)) || !(ps = (dvec *)malloc((size_t)m * sizeof *ps))) {
        strcpy(err, "out of memory"); goto done;
    }
    mb_state = 7;
    {   long a, b, cc, d, n = 0, tries = 0;
        if (every) {
            for (a = 0; a < m && n < S; a++) for (b = a + 1; b < m && n < S; b++) for (cc = b + 1; cc < m && n < S; cc++) for (d = cc + 1; d < m && n < S; d++) {
                idx[0] = a; idx[1] = b; idx[2] = cc; idx[3] = d;
                if (fit_frame(up, sl, idx, 4, fr[n], &phs[n])) n++;
            }
        } else while (n < S && tries < 4 * S) {
            tries++;
            for (k = 0; k < 4; k++) {
                unsigned long u = mb32(), hi = u >> 16, lo = u & 0xFFFFUL;
                idx[k] = (long)((hi * (unsigned long)m + ((lo * (unsigned long)m) >> 16)) >> 16);
                for (q = 0; q < k; q++) if (idx[q] == idx[k]) break;
                if (q < k) { k = -1; continue; }         /* (four different faults) */
            }
            if (fit_frame(up, sl, idx, 4, fr[n], &phs[n])) n++;
        }
        S = n;
    }
    P->subsets = S;
    if (S < 10) { strcpy(err, "the faults don't fix stresses (all alike, or nearly)"); goto done; }
    /* the stresses one at a time, by consensus: of all the fits, the one that explains the most faults not yet explained
       (within 20 degrees); refined on those (the rotational optimisation), recounted, again; kept if it explains enough
       (6, and a tenth of them all); its faults set aside; the next */
    need = m / 10 > 6 ? m / 10 : 6;
    for (i = 0; i < m; i++) ph[i] = -1;
    for (k = 0; k < (want ? want : MAXPH); k++) {
        long bestn = -1, top = -1, nin;
        for (i = 0; i < S; i++) {
            long cnt = 0;
            s32 ph30 = phs[i] << 14;
            for (q = 0; q < m; q++) if (ph[q] < 0) { one_misfit(fr[i], ph30, &up[q], &sl[q], &ang); if (ang <= tol) cnt++; }
            if (cnt > bestn) { bestn = cnt; top = i; }
        }
        if (top < 0) break;
        memcpy(e, fr[top], sizeof e); phi = phs[top];
        for (it = 0, nin = 0; it < 4; it++) {
            for (q = c = 0; q < m; q++) if (ph[q] < 0) { one_misfit(e, phi << 14, &up[q], &sl[q], &ang); if (ang <= tol) { pu[c] = up[q]; ps[c] = sl[q]; c++; } }
            nin = c;
            if (c < 4) break;
            opt_search(e, &phi, pu, ps, c);
        }
        if (nin < need && !want) break;
        if (nin < 4) break;
        memcpy(P->frame[k], e, sizeof e); P->phi0[k] = phi; P->support[k] = nin;
        for (q = 0; q < m; q++) if (ph[q] < 0) { one_misfit(e, phi << 14, &up[q], &sl[q], &ang); if (ang <= tol) ph[q] = k; }
        P->nph = k + 1;
    }
    if (!P->nph) { strcpy(err, "no stress explains enough of the faults"); goto done; }
    /* each fault to the stress that explains it best (none past 30 degrees); each refined on its own; again */
    for (it = 0; it < 3; it++) {
        for (i = 0; i < m; i++) {
            ph[i] = -1; best = FIX(30);
            for (k = 0; k < P->nph; k++) { one_misfit(P->frame[k], P->phi0[k] << 14, &up[i], &sl[i], &ang); if (ang < best) { best = ang; ph[i] = k; } }
        }
        for (k = 0; k < P->nph; k++) {
            for (i = c = 0; i < m; i++) if (ph[i] == k) { pu[c] = up[i]; ps[c] = sl[i]; c++; }
            if (c >= 4) { memcpy(e, P->frame[k], sizeof e); phi = P->phi0[k]; opt_search(e, &phi, pu, ps, c); memcpy(P->frame[k], e, sizeof e); P->phi0[k] = phi; }
        }
    }
    /* the answer: each phase's stress and faults; drop a phase left with fewer than 4 */
    for (k = q = 0; k < P->nph; k++) {
        for (i = c = 0; i < m; i++) if (ph[i] == k) { pu[c] = up[i]; ps[c] = sl[i]; c++; }
        if (c < 4) { for (i = 0; i < m; i++) if (ph[i] == k) ph[i] = -1; continue; }
        for (i = 0; i < m; i++) if (ph[i] == k) ph[i] = q;
        opt_result(&P->ph[q], P->frame[k], P->phi0[k], pu, ps, c);
        if (q != k) { memcpy(P->frame[q], P->frame[k], sizeof P->frame[k]); P->phi0[q] = P->phi0[k]; P->support[q] = P->support[k]; }
        q++;
    }
    P->nph = q;
    for (i = 0; i < m; i++) if (ph[i] < 0) P->none++;
    if (!P->nph) { strcpy(err, "no stress explains 4 faults or more"); goto done; }
    /* the column "phase": 1, 2 ... for each fault; empty for none (and the rows that aren't faults with a sense) */
    {   int pc;
        for (pc = 0; pc < ncols && !lower_eq(cols[pc].name, "phase"); pc++) ;
        if (pc < ncols && cols[pc].type != CT_NUM) { col_delete(pc); pc = ncols; }
        if (pc == ncols && !col_add(ncols, "phase", CT_NUM, 0)) { strcpy(err, "no room for a column \"phase\""); goto done; }
        for (i = 0; i < nrows; i++) cell_clear(&rows[i], pc);
        for (i = 0; i < m; i++) if (ph[i] >= 0) { char t[8]; sprintf(t, "%ld", ph[i] + 1); cell_put(&rows[rowof[i]], pc, t); }
        changed = 1;
    }
    fault_last = P->ph[0]; fault_have = 1;               /* (the first phase's stress is the one held) */
    ok = 1;
done:
    free(up); free(sl); free(rowof); free(fr); free(phs); free(ph); free(pu); free(ps);
    return ok;
}
