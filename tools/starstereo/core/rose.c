/* ROSE.C -- roses and histograms of the active dataset (ROSE.H) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rose.h"
#include "stats.h"
#include "fault.h"
#include "geom.h"

rose_result rose_last;
int rose_have = 0;
int show_chart = CH_OFF;
int rose_ds = -1;
rose_spec rose_spec_of[2] = { { RS_STRIKE, 1, 1, 0, 10L << 16, 0, 0 }, { HS_DIP, 0, 0, 0, 10L << 16, 0, 0 } };

/* a row's weight for the chart (Q16.16): the statistics' weight column, as data.c reads it (an empty cell 1, none 0) */
static s32 weight_of(const row *w, int use)
{
    s32 v, p10 = 1;
    int j;
    if (!use || data_wcol < 0 || data_wcol >= ncols || cols[data_wcol].type != CT_NUM) return FIX(1);
    v = w->x[data_wcol].v;
    for (j = 0; j < cols[data_wcol].dec; j++) p10 *= 10;
    return v == NOVAL ? FIX(1) : v <= 0 ? 0 : divsh(v, p10, 16);
}

/* the angle a row gives the chart (Q16.16 degrees), or -1: none */
static s32 angle_of(const row *w, int what, int hist, const fault_cols *fc)
{
    if (!data_valid(w)) return -1;
    if (!hist) {
        if (what == RS_TREND) return w->kind == 1 ? deg_norm(w->a1) : -1;
        if (w->kind != 0) return -1;
        return what == RS_DIPDIR ? deg_norm(w->a1) : deg_norm(w->a1 - FIX(90));   /* (the strike, right-hand rule) */
    }
    if (what == HS_DIP) return w->kind == 0 ? w->a2 : -1;
    if (what == HS_PLUNGE) return w->kind == 1 ? w->a2 : -1;
    {   fault_t f;                                       /* the rake of a fault's slip line, 0..180 from the strike */
        s32 off;
        if (w->kind != 0 || !fault_of(w, fc, &f)) return -1;
        return geo_line_rake(w->a1, w->a2, &f.line, &off);
    }
}

/* Rayleigh's p (Zar 1999, 27.4), Z Q16.16, n the count: exp(-Z) (1 + (2Z - Z^2)/4n - (24Z - 132Z^2 + 76Z^3 - 9Z^4)/288n^2) */
static s32 rayleigh_p(s32 Z, long n)
{
    s32 e, z8, z2, z3, z4, t1, t2, p;
    if (n < 2) return FIX(1);
    if (Z > FIX(9)) return 0;                            /* (below 0.0002: and fix_exp2 would underflow) */
    e = fix_exp2(-mulsh(Z, 94548L, 16));                 /* (log2 e, Q16.16) */
    z8 = Z >> 8; z2 = (z8 * z8) >> 8; z3 = (z2 * z8) >> 8; z4 = (z3 * z8) >> 8;   /* Q8: Z^4 below 2^16 */
    t1 = (2 * z8 - z2) * 64L / n;                                                 /* Q16: x256/4 */
    t2 = n > 30000 ? 0 : (s32)((24L * z8 - 132L * z2 + 76L * z3 - 9L * z4) * 8L / 9L / (n * n));   /* Q16: x256/288 = x8/9
                                                        (no product past 2^31 on a 16-bit compiler's long) */
    p = mulsh(e, FIX(1) + t1 - t2, 16);
    return p < 0 ? 0 : p > FIX(1) ? FIX(1) : p;
}

int rose_compute(const rose_spec *s, int hist, rose_result *r, char *err)
{
    fault_cols fc;
    long i, m = 0;
    s32 a, q, range = hist ? (s->what == HS_RAKE ? FIX(180) : FIX(90)) : FIX(360);
    int k, b, wd = (int)(s->width >> 16);
    acc64 sw;
    memset(r, 0, sizeof *r);
    r->s = *s;
    if (wd < 1 || (int)(range >> 16) % wd) { sprintf(err, "the bins: a whole number of degrees dividing %d", (int)(range >> 16)); return 0; }
    r->nb = (int)(range >> 16) / wd;
    if (hist && s->what == HS_RAKE && !fault_find_cols(&fc)) { strcpy(err, "no faults here: no slip columns (trend and plunge, or rake)"); return 0; }
    if (!hist && s->what == RS_TREND && !nlines) { strcpy(err, "no lines in this dataset"); return 0; }
    if (!hist && s->what != RS_TREND && !nplanes) { strcpy(err, "no planes in this dataset"); return 0; }
    /* the weights' mean, so they sum to the count (as the statistics do) */
    acc_zero(&sw);
    for (i = 0; i < nrows; i++) if (angle_of(&rows[i], s->what, hist, &fc) >= 0) { acc_add(&sw, weight_of(&rows[i], s->weighted)); m++; }
    if (!m) { strcpy(err, hist ? "nothing to count: no such measurements here" : "nothing to count"); return 0; }
    r->n = m;
    {   s32 mw = acc_div(&sw, (s32)m);
        acc64 C, S, H;
        acc_zero(&C); acc_zero(&S); acc_zero(&H);
        for (i = 0; i < nrows; i++) {
            s32 c, sn;
            if ((a = angle_of(&rows[i], s->what, hist, &fc)) < 0) continue;
            q = mw > 0 ? divsh(weight_of(&rows[i], s->weighted), mw, 16) : FIX(1);   /* (summing to n) */
            r->total += q;
            if (hist) {
                b = (int)(a / s->width); if (b >= r->nb) b = r->nb - 1;
                r->bin[b] += q;
                acc_add(&H, mulsh(q, a, 16));
                continue;
            }
            b = (int)(deg_norm(a - s->offset) / s->width); if (b >= r->nb) b = r->nb - 1;
            r->bin[b] += q;
            if (s->bidir) { b = (int)(deg_norm(a + FIX(180) - s->offset) / s->width); if (b >= r->nb) b = r->nb - 1; r->bin[b] += q; }
            cordic_rot(s->bidir ? deg_norm(2 * a) : a, &c, &sn);   /* (axial data: doubled angles) */
            acc_add(&C, mulsh(q, c, 16)); acc_add(&S, mulsh(q, sn, 16));
        }
        if (hist) r->hmean = acc_div(&H, (s32)m);
        else {
            s32 cb = acc_div(&C, (s32)m), sb = acc_div(&S, (s32)m);
            r->rbar = frac_sqrt(mulsh(cb, cb, 30) + mulsh(sb, sb, 30));
            r->mean = deg_norm(cordic_atan2(sb, cb));
            if (s->bidir) r->mean = r->mean / 2;          /* (an axis: 0..180) */
            r->z = mulsh(mulsh(r->rbar, r->rbar, 30), (s32)(m << 16), 30);   /* n rbar^2, Q16.16 -- the full product: a
                                                                                 near-uniform sample's tiny rbar^2 kept */
            r->p = rayleigh_p(r->z, m);
        }
    }
    for (k = 0; k < r->nb; k++) if (r->bin[k] > r->top) r->top = r->bin[k];
    if (!hist && s->kernel > 0) {                        /* the smoothed rose: 1 - (d/h)^2 within h of each, per degree */
        int d;
        for (d = 0; d < 360; d++) r->smooth[d] = 0;
        for (i = 0; i < nrows; i++) {
            int t, sides;
            if ((a = angle_of(&rows[i], s->what, hist, &fc)) < 0) continue;
            q = weight_of(&rows[i], s->weighted);
            for (sides = 0; sides < (s->bidir ? 2 : 1); sides++) {
                s32 th = sides ? deg_norm(a + FIX(180)) : a;
                int lo = (int)((th - s->kernel) >> 16) - 1, hi = (int)((th + s->kernel) >> 16) + 1;
                for (t = lo; t <= hi; t++) {
                    s32 dl = deg_norm(FIX(t) - th + FIX(180)) - FIX(180), rr;
                    if (dl < 0) dl = -dl;
                    if (dl >= s->kernel) continue;
                    rr = divsh(dl, s->kernel, 16);
                    r->smooth[((t % 360) + 360) % 360] += mulsh(q, FIX(1) - mulsh(rr, rr, 16), 16);
                }
            }
        }
        for (d = 0; d < 360; d++) if (r->smooth[d] > r->stop) r->stop = r->smooth[d];
    }
    rose_last = *r; rose_have = 1;
    rose_spec_of[hist ? 1 : 0] = *s;
    return 1;
}
