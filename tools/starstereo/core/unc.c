/* UNC.C -- the readings' error carried into the answers, by Monte Carlo (UNC.H) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "unc.h"
#include "stats.h"
#include "kin.h"

unc_result unc_last;
int unc_have = 0;
int show_unc = 0;
int unc_ds = -1;

/* mulberry32 (as FAULT.C's): small, and its draws don't line up */
static unsigned long mb32(unsigned long *st)
{
    unsigned long t;
    *st = (*st + 0x6D2B79F5UL) & 0xFFFFFFFFUL;
    t = *st;
    t = ((t ^ (t >> 15)) * (t | 1)) & 0xFFFFFFFFUL;
    t ^= (t + ((t ^ (t >> 7)) * (t | 61))) & 0xFFFFFFFFUL;
    return (t ^ (t >> 14)) & 0xFFFFFFFFUL;
}

/* Box & Muller: r = sqrt(-2 ln u1), at angle 360 u2 -- ln from log2_frac, the root by integers, the angle by cordic */
void unc_normal2(unsigned long *st, s32 *g1, s32 *g2)
{
    s32 u1 = (s32)((mb32(st) >> 2) | 1), v, r, c, s;   /* (0, 1), Q2.30: never 0 */
    s32 th = (s32)((mb32(st) >> 16) * 360L);             /* 0 .. 360, Q16.16 */
    v = mulsh(-log2_frac(u1), 90852L, 16);              /* -2 ln u1 = -2 ln2 log2 u1, Q16.16 (2 ln 2: 90852 / 65536) */
    r = (s32)(isqrt32((u32)v << 8) << 4);               /* sqrt, Q16.16 (v below 2^24: the shift fits) */
    cordic_rot(th, &c, &s);
    *g1 = mulsh(r, c, 30); *g2 = mulsh(r, s, 30);
}

static void squash(const char *s, char *o, int size)
{
    int k = 0;
    for (; *s && k < size - 1; s++) {
        char c = *s >= 'A' && *s <= 'Z' ? (char)(*s + 32) : *s;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) o[k++] = c;
    }
    o[k] = 0;
}
static const char *const AZE[] = { "azimutherror", "azerror", "dipdirerror", "dipdirectionerror", "strikeerror", "trenderror", "sigmaaz",
    "sigmaazimuth", "azsigma", "azimuthsigma", "erraz", "errorazimuth", 0 };
static const char *const DIPE[] = { "diperror", "plungeerror", "sigmadip", "dipsigma", "sigmaplunge", "plungesigma", "errdip", "errordip", 0 };
void unc_columns(int *caz, int *cdip)
{
    int c, k;
    char s[CNAME];
    *caz = *cdip = -1;
    for (c = 0; c < ncols; c++) {
        if (cols[c].type != CT_NUM) continue;
        squash(cols[c].name, s, sizeof s);
        for (k = 0; AZE[k]; k++) if (*caz < 0 && !strcmp(s, AZE[k])) *caz = c;
        for (k = 0; DIPE[k]; k++) if (*cdip < 0 && !strcmp(s, DIPE[k])) *cdip = c;
    }
}
/* a number cell as Q16.16 (its decimals honoured), or the default */
static s32 cell_deg(const row *w, int c, s32 dflt)
{
    s32 v, p10 = 1;
    int j;
    if (c < 0 || !w->x) return dflt;
    v = w->x[c].v;
    if (v == NOVAL || v < 0) return dflt;
    for (j = 0; j < cols[c].dec; j++) p10 *= 10;
    return divsh(v, p10, 16);
}

/* one row moved by its error: a plane's dip direction and dip, a line's trend and plunge, each by a normal deviate
   times its sigma; past the horizontal or the vertical, folded back (a dip of -3 is a dip of 3 the other way) */
static void perturb(const row *w, s32 saz, s32 sdip, unsigned long *st, dvec *out)
{
    s32 g1, g2, a, b;
    unc_normal2(st, &g1, &g2);
    a = w->a1 + mulsh(saz, g1, 16); b = w->a2 + mulsh(sdip, g2, 16);
    if (b < 0) { b = -b; a += FIX(180); }
    if (b > FIX(90)) { b = FIX(180) - b; a += FIX(180); }
    a = deg_norm(a);
    if (w->kind == 0) st_pole(a, b, out); else st_line(a, b, out);
}

int unc_scatter(const row *w, const unc_spec *s, int caz, int cdip, long seed, dvec *out, int k)
{
    unsigned long st = (unsigned long)seed * 2654435761UL + 1993UL;
    s32 saz = cell_deg(w, caz, s->saz), sdip = cell_deg(w, cdip, s->sdip);
    int i;
    for (i = 0; i < k; i++) perturb(w, saz, sdip, &st, &out[i]);
    return k;
}

static s32 axial(const dvec *a, const dvec *b) { s32 c = st_dot(a, b); return frac_acos(c < 0 ? -c : c); }
static int cmp_s32(const void *a, const void *b) { s32 x = *(const s32 *)a, y = *(const s32 *)b; return x < y ? -1 : x > y; }
static s32 pct(s32 *v, int n, int p) { int i = (int)((long)p * (n - 1) / 1000); return v[i]; }   /* p in tenths of a per cent, sorted */

int unc_run(const unc_spec *s, unc_result *r, char *err)
{
    dvec *d = 0;
    s32 *saz = 0, *sdip = 0, *ang = 0, *a95 = 0, *kk = 0, *kp = 0, *kt = 0, T[6];
    long i, m = 0, *idx = 0;
    int b, inf, use_kin, ok = 0;
    unsigned long st = 1993UL;
    st_eigen E;
    st_fisher F;
    memset(r, 0, sizeof *r);
    r->s = *s;
    if (s->draws < 2 || s->draws > UNC_MAXD) { sprintf(err, "the draws: 2 to %d", UNC_MAXD); return 0; }
    if (s->saz < 0 || s->sdip < 0 || s->saz > FIX(45) || s->sdip > FIX(45)) { strcpy(err, "the errors: 0 to 45 degrees"); return 0; }
    unc_columns(&r->caz, &r->cdip);
    for (i = 0; i < nrows; i++) if (data_valid(&rows[i]) && rows[i].kind == akind) m++;
    if (m < 3) { strcpy(err, "fewer than 3 measurements of the kind the statistics are of"); return 0; }
    r->n = m; r->draws = s->draws;
    use_kin = kin_have && akind == 0 && kin_last.planes == m;   /* (the analysis held is of these planes) */
    if (!(d = (dvec *)malloc((size_t)m * sizeof *d)) || !(idx = (long *)malloc((size_t)m * sizeof *idx)) ||
        !(saz = (s32 *)malloc((size_t)m * sizeof *saz)) || !(sdip = (s32 *)malloc((size_t)m * sizeof *sdip)) ||
        !(ang = (s32 *)malloc((size_t)s->draws * sizeof *ang)) || !(a95 = (s32 *)malloc((size_t)s->draws * sizeof *a95)) ||
        !(kk = (s32 *)malloc((size_t)s->draws * sizeof *kk)) || !(kp = (s32 *)malloc((size_t)s->draws * sizeof *kp)) || !(kt = (s32 *)malloc((size_t)s->draws * sizeof *kt))) {
        strcpy(err, "out of memory"); goto done;
    }
    for (i = m = 0; i < nrows; i++) if (data_valid(&rows[i]) && rows[i].kind == akind) {
        idx[m] = i; saz[m] = cell_deg(&rows[i], r->caz, s->saz); sdip[m] = cell_deg(&rows[i], r->cdip, s->sdip);
        d[m] = rows[i].d; m++;
    }
    /* the answers as measured */
    st_tensor(d, m, T);
    if (!st_eigen3(T, &E)) { strcpy(err, "the orientation tensor didn't resolve"); goto done; }
    r->e1_0 = E.vec[0]; r->e3_0 = E.vec[2]; r->k0 = st_woodcock(&E, &inf);
    r->girdle = !inf && r->k0 < FIX(1);
    stat_fisher(d, m, 0, &F); r->mean0 = F.mean; r->a95_0 = F.a95;
    if (use_kin) { r->kin = 1; r->kin0[0] = divsh((s32)kin_last.planar * 100L, (s32)m, 16); r->kin0[1] = divsh((s32)kin_last.topple * 100L, (s32)m, 16); }
    /* the draws */
    for (b = 0; b < s->draws; b++) {
        long np = 0, nt = 0;
        for (i = 0; i < m; i++) {
            perturb(&rows[idx[i]], saz[i], sdip[i], &st, &d[i]);
            if (use_kin) { if (kin_zone(&kin_last, KM_PLANAR, &d[i])) np++; if (kin_zone(&kin_last, KM_TOPPLE, &d[i])) nt++; }
        }
        st_tensor(d, m, T);
        if (!st_eigen3(T, &E)) { E.vec[0] = r->e1_0; E.vec[2] = r->e3_0; }
        stat_fisher(d, m, 0, &F);
        r->mean[b] = F.mean; st_lower(&r->mean[b]);
        r->e3[b] = E.vec[2]; st_lower(&r->e3[b]);
        ang[b] = axial(&E.vec[0], &r->e1_0);             /* (S1's spread: kept as angles only) */
        a95[b] = F.a95; kk[b] = st_woodcock(&E, &inf);
        if (use_kin) { kp[b] = divsh((s32)np * 100L, (s32)m, 16); kt[b] = divsh((s32)nt * 100L, (s32)m, 16); }
    }
    /* the 95%: cones about the measured, ranges of the numbers */
    qsort(ang, (size_t)s->draws, sizeof *ang, cmp_s32); r->c_e1 = pct(ang, s->draws, 950);
    for (b = 0; b < s->draws; b++) ang[b] = axial(&r->mean[b], &r->mean0);
    qsort(ang, (size_t)s->draws, sizeof *ang, cmp_s32); r->c_mean = pct(ang, s->draws, 950);
    for (b = 0; b < s->draws; b++) ang[b] = axial(&r->e3[b], &r->e3_0);
    qsort(ang, (size_t)s->draws, sizeof *ang, cmp_s32); r->c_e3 = pct(ang, s->draws, 950);
    qsort(a95, (size_t)s->draws, sizeof *a95, cmp_s32); r->a95_lo = pct(a95, s->draws, 25); r->a95_hi = pct(a95, s->draws, 975);
    qsort(kk, (size_t)s->draws, sizeof *kk, cmp_s32); r->k_lo = pct(kk, s->draws, 25); r->k_hi = pct(kk, s->draws, 975);
    if (use_kin) {
        qsort(kp, (size_t)s->draws, sizeof *kp, cmp_s32); r->kin_lo[0] = pct(kp, s->draws, 25); r->kin_hi[0] = pct(kp, s->draws, 975);
        qsort(kt, (size_t)s->draws, sizeof *kt, cmp_s32); r->kin_lo[1] = pct(kt, s->draws, 25); r->kin_hi[1] = pct(kt, s->draws, 975);
    }
    unc_last = *r; unc_have = 1;
    ok = 1;
done:
    free(d); free(idx); free(saz); free(sdip); free(ang); free(a95); free(kk); free(kp); free(kt);
    return ok;
}
