/*
 * STATS.C -- directional statistics past the orientation tensor: Fisher's
 * (1953) mean, precision and confidence cone; the cone again by the
 * bootstrap; Vollmer's and Woodcock's shape numbers; Bingham's test of
 * uniformity; Terzaghi's weights for what a scanline or a hole under-samples.
 *
 * Orientation data here are axial (a pole is as good as its opposite), so
 * before a mean is taken every direction is folded into the hemisphere of the
 * principal axis S1 -- the mean of a cluster, not of a cluster and its
 * antipode. Significance is read against the tabled critical values, as a
 * 1993 program would: "significant at 1%", not a p-value to six places.
 */
#include <stdlib.h>
#include "stats.h"

static s32 m30(s32 a, s32 b) { return mulsh(a, b, 30); }

/* log2 of a positive whole number, Q16.16 (log2_frac takes the mantissa, in [1, 2)) */
static s32 log2_long(u32 v)
{
    int p = 31;
    if (!v) return -FIX(32);
    while (!(v & (1UL << p))) p--;
    return log2_frac((s32)(p <= 30 ? v << (30 - p) : v >> 1)) + ((s32)p << 16);
}
#define LOG2E_Q30 1549082005L                           /* log2(e), Q2.30 */
static s32 exp_neg(s32 t) { s32 u = mulsh(t, LOG2E_Q30, 30); return u >= FIX(17) ? 0 : fix_exp2(-u); }   /* e^-t, t >= 0, Q16.16 */

/* the kernel density's concentration, by likelihood cross-validation (Diggle & Fisher 1985): the kappa of the kernel
   exp(kappa (|cos| - 1)) that best predicts each measurement from the others -- the sum over them of log f_-i(x_i),
   f_-i the density of the rest (normalised: kappa / (4 pi (1 - e^-kappa)) each). A coarse search (kappa x 1.5 from 2)
   and a fine one (x 1.1) about the best. A large dataset is judged on an even subsample of 400 (every n/400th, so the
   answer is the same each time) and the kappa scaled up by (n / 400)^(1/3), as a two-dimensional density's best
   kappa grows. Few data (under 3): the rule of thumb, a smoothing of 90 / sqrt(n) degrees. Never sharper than 3
   degrees (kappa 730): measurements are seldom better, the net's grid can't show finer -- and readings in whole
   degrees tie, and a tie makes the likelihood ask for a narrower kernel without end */
#define KD_MAX 47820257L                                /* 1 / (1 - cos 3 deg) = 729.68, Q16.16 */
#define KD_M 400
static s32 kabs(s32 v) { return v < 0 ? -v : v; }
static long kd_m;
static s32 *kd_c;                                        /* the subsample's 1 - |cos|, pairwise, Q2.30 */
static const dvec *kd_d;
static long kd_n;
static s32 kd_one(long a, long b)
{
    if (kd_c) return kd_c[a * kd_m + b];
    return FRAC_ONE - kabs(st_dot(&kd_d[a * kd_n / kd_m], &kd_d[b * kd_n / kd_m]));
}
/* the cross-validated log-likelihood (log2, Q16.16; constants left out): a term for each of the subsample's directions
   -- each the same integer work whichever thread does it (stat_parallel, where the program has threads), kept in its
   own slot, then added in order: the same score however many shared it */
int (*stat_parallel)(long items, void (*work)(void *ctx, long item, int slot), void *ctx) = 0;
static s32 kd_terms[KD_M], kd_kappa;
static void kd_term(void *ctx, long a, int slot)
{
    long b;
    s32 t, S;
    acc64 c;
    (void)ctx; (void)slot;
    acc_zero(&c);
    for (b = 0; b < kd_m; b++) if (b != a) {
        t = mulsh(kd_kappa, kd_one(a, b), 30);
        if (mulsh(t, LOG2E_Q30, 30) < FIX(17)) acc_add(&c, exp_neg(t));
    }
    S = acc_div(&c, 1);
    kd_terms[a] = log2_long((u32)(S > 0 ? S : 1)) - FIX(16);
}
static s32 kd_score(s32 kappa)
{
    long a;
    s32 L = 0, norm;
    kd_kappa = kappa;
    if (!stat_parallel || !stat_parallel(kd_m, kd_term, 0)) for (a = 0; a < kd_m; a++) kd_term(0, a, 0);
    for (a = 0; a < kd_m; a++) L += kd_terms[a];
    norm = divsh(kappa, FIX(1) - exp_neg(kappa), 16);    /* kappa / (1 - e^-kappa), Q16.16 */
    return L + (s32)kd_m * (log2_long((u32)norm) - FIX(16));
}
int (*stat_tick)(int step) = 0;
s32 stat_kernel_kappa(const dvec *d, long n)
{
    s32 k, best = 0, bestL = 0, L, lo, hi;
    long a, b;
    int first = 1, step = 0;
    if (n < 3) {                                         /* the rule of thumb: sigma 90 / sqrt(n) degrees, kappa 1 / (1 - cos sigma) */
        s32 c, s, sig = divsh(90, (s32)isqrt32((u32)(n > 0 ? n : 1) << 16), 24);
        cordic_rot(sig, &c, &s);
        return divsh(FIX(1), FRAC_ONE - c, 30);
    }
    kd_m = n > KD_M ? KD_M : n; kd_d = d; kd_n = n;
    kd_c = (s32 *)malloc((size_t)kd_m * (size_t)kd_m * sizeof *kd_c);
    if (kd_c) for (a = 0; a < kd_m; a++) for (b = 0; b < kd_m; b++) kd_c[a * kd_m + b] = FRAC_ONE - kabs(st_dot(&d[a * n / kd_m], &d[b * n / kd_m]));
    for (k = FIX(2); k <= FIX(5000); k = mulsh(k, 98304L, 16)) {      /* x 1.5 */
        L = kd_score(k);
        if (first || L > bestL) { best = k; bestL = L; first = 0; }
        if (stat_tick && stat_tick(step++)) break;
    }
    lo = mulsh(best, 43691L, 16); hi = mulsh(best, 98304L, 16);       /* (between its neighbours, x 1.1) */
    for (k = lo; k <= hi && !(stat_tick && stat_tick(step++)); k = mulsh(k, 72090L, 16)) {
        L = kd_score(k);
        if (L > bestL) { best = k; bestL = L; }
    }
    free(kd_c); kd_c = 0;
    if (n > kd_m) {                                       /* the subsample's kappa, scaled up to all n: x (n / m)^(1/3) */
        s32 up = fix_exp2((log2_long((u32)n) - log2_long((u32)kd_m)) / 3);
        best = best >= divsh(KD_MAX, up, 16) ? KD_MAX : mulsh(best, up, 16);   /* (capped before, not after: a large n's
                                                                                  product outgrew Q16.16 and came out negative) */
    }
    return best > KD_MAX ? KD_MAX : best;
}

void stat_fold(const dvec *d, long n, const dvec *axis, dvec *out)
{
    long i;
    for (i = 0; i < n; i++) {
        out[i] = d[i];
        if (st_dot(&out[i], axis) < 0) { out[i].e = -out[i].e; out[i].n = -out[i].n; out[i].u = -out[i].u; }
    }
}

/* weights scaled to the largest (each q in (0, 1], Q2.30): a weighted mean is then sum(x q) / sum(q), both sums
   averaged over n first -- nothing overflows, whatever the weights' size, and no 64-bit division is needed */
static s32 wmax_of(const s32 *w, long n) { long i; s32 m = 0; for (i = 0; i < n; i++) if (w[i] > m) m = w[i]; return m; }
static s32 qof(const s32 *w, long i, s32 wm) { return !w ? FRAC_ONE : w[i] <= 0 ? 0 : divsh(w[i], wm, 30); }

/* the (weighted) mean of folded directions, Q2.30; the measurements counted (weight above 0) */
static long wsum(const dvec *d, long n, const s32 *w, const dvec *axis, dvec *m, long *count)
{
    acc64 se, sn, su, sq;
    long i;
    s32 wm = w ? wmax_of(w, n) : 0, Q;
    *count = 0;
    if (w && wm <= 0) { m->e = m->n = m->u = 0; return 0; }
    acc_zero(&se); acc_zero(&sn); acc_zero(&su); acc_zero(&sq);
    for (i = 0; i < n; i++) {
        dvec v = d[i];
        s32 q = qof(w, i, wm);
        if (q <= 0) continue;
        if (st_dot(&v, axis) < 0) { v.e = -v.e; v.n = -v.n; v.u = -v.u; }
        acc_add(&se, m30(v.e, q)); acc_add(&sn, m30(v.n, q)); acc_add(&su, m30(v.u, q)); acc_add(&sq, q);
        (*count)++;
    }
    if (!*count) { m->e = m->n = m->u = 0; return 0; }
    Q = acc_div(&sq, (s32)n);
    m->e = divsh(acc_div(&se, (s32)n), Q, 30); m->n = divsh(acc_div(&sn, (s32)n), Q, 30); m->u = divsh(acc_div(&su, (s32)n), Q, 30);
    return *count;
}

void stat_tensor_w(const dvec *d, long n, const s32 *w, s32 T[6])
{
    acc64 a[6], sq;
    long i;
    int k;
    s32 wm, Q;
    if (!w) { st_tensor(d, n, T); return; }
    wm = wmax_of(w, n);
    for (k = 0; k < 6; k++) { acc_zero(&a[k]); T[k] = 0; }
    if (wm <= 0) return;
    acc_zero(&sq);
    for (i = 0; i < n; i++) {
        s32 q = qof(w, i, wm), e, nn, u;
        if (q <= 0) continue;
        e = d[i].e; nn = d[i].n; u = d[i].u;
        acc_add(&a[0], m30(m30(e, e), q)); acc_add(&a[1], m30(m30(e, nn), q)); acc_add(&a[2], m30(m30(e, u), q));
        acc_add(&a[3], m30(m30(nn, nn), q)); acc_add(&a[4], m30(m30(nn, u), q)); acc_add(&a[5], m30(m30(u, u), q));
        acc_add(&sq, q);
    }
    Q = acc_div(&sq, (s32)n);
    for (k = 0; k < 6; k++) T[k] = divsh(acc_div(&a[k], (s32)n), Q, 30);
}

int stat_fisher(const dvec *d, long n, const s32 *w, st_fisher *f)
{
    s32 T[6], om, ratio, x, p, xp, Nq;
    st_eigen E;
    long W, cnt;
    if (n < 2) return 0;
    stat_tensor_w(d, n, w, T);
    if (!st_eigen3(T, &E)) return 0;
    W = wsum(d, n, w, &E.vec[0], &f->mean, &cnt);        /* folded to S1's hemisphere */
    if (!W) return 0;
    f->rbar = frac_sqrt(m30(f->mean.e, f->mean.e) + m30(f->mean.n, f->mean.n) + m30(f->mean.u, f->mean.u));
    if (f->rbar > FRAC_ONE) f->rbar = FRAC_ONE;
    st_unit(&f->mean); st_lower(&f->mean);
    f->nw = FIX(cnt);                                    /* N: the measurements (weights shape the mean, not the sample's size -- Priest 1993) */
    Nq = f->nw;
    om = FRAC_ONE - f->rbar;                             /* 1 - Rbar, Q2.30 */
    if (om < 2) om = 2;
    ratio = divsh(Nq - (Nq >= FIX(3) ? FIX(2) : FIX(1)), Nq, 30);   /* (N - 2)/N (N >= 3; the unbiased form), Q2.30 */
    x = divsh(ratio, om, 16);                            /* kappa = (N - 2)/(N - R), as bearing (and wuffle) */
    f->kappa = x < 0 || x > FIX(32767) ? FIX(32767) : x;
    /* a95: cos = 1 - ((N - R)/R)(20^(1/(N-1)) - 1), (N - R)/R = (1 - Rbar)/Rbar */
    if (Nq <= FIX(1)) { f->a95 = FIX(180); }
    else {
        x = divsh(om, f->rbar, 30);                      /* (N - R)/R, Q2.30 */
        if (Nq > FIX(4)) {                               /* p = e^y - 1, y = ln 20/(N - 1) < 1: the series, in Q2.30 */
            s32 y = divsh(196328L /* ln 20, Q16.16 */, Nq - FIX(1), 30), t = y;
            int k;
            p = y;
            for (k = 2; k < 14 && t; k++) { t = mulsh(t, y, 30) / k; p += t; }
            xp = mulsh(x, p, 30);                        /* Q2.30 */
            f->a95 = xp >= FRAC_ONE + (FRAC_ONE - 1) ? FIX(180) : frac_acos(FRAC_ONE - xp);
        } else {                                         /* few: p is large, Q16.16 is precise enough */
            p = fix_exp2(divsh(283242L /* log2 20, Q16.16 */, Nq - FIX(1), 16)) - FIX(1);
            xp = mulsh(x, p, 30);                        /* Q16.16 */
            f->a95 = xp >= FIX(2) - 1 ? FIX(180) : frac_acos(FRAC_ONE - mulsh(x, p, 16));
        }
    }
    /* t63: cos = 1 + ln(0.37)/kappa  (ln 0.37 = -0.99425); meaningless below kappa 1/2 (cos would pass -1) */
    if (f->kappa < FIX(1) / 2) f->t63 = FIX(180);
    else f->t63 = frac_acos(FRAC_ONE - divsh(65159L /* 0.99425 in Q16.16 */, f->kappa, 30));
    return 1;
}

s32 stat_bootstrap(const dvec *d, long n, int b, const dvec *mean)
{
    s32 *ang, r;
    unsigned long x = 19930401UL;                        /* (the fixed seed: a release date) */
    long i, k;
    int j, a, c;
    dvec m, ax = *mean;
    if (n < 2 || b < 20 || !(ang = (s32 *)malloc((size_t)b * sizeof *ang))) return FIX(180);
    for (j = 0; j < b; j++) {
        acc64 se, sn, su;
        acc_zero(&se); acc_zero(&sn); acc_zero(&su);
        for (k = 0; k < n; k++) {
            dvec v;
            x = x * 1103515245UL + 12345UL;
            i = (long)((x >> 8) % (unsigned long)n);
            v = d[i];
            if (st_dot(&v, &ax) < 0) { v.e = -v.e; v.n = -v.n; v.u = -v.u; }
            acc_add(&se, v.e); acc_add(&sn, v.n); acc_add(&su, v.u);
        }
        m.e = acc_div(&se, (s32)n); m.n = acc_div(&sn, (s32)n); m.u = acc_div(&su, (s32)n);
        st_unit(&m);
        r = st_dot(&m, &ax);
        if (r < 0) r = -r;
        if (r > FRAC_ONE) r = FRAC_ONE;
        ang[j] = frac_acos(r);
    }
    for (a = 1; a < b; a++) { s32 t = ang[a]; for (c = a; c > 0 && ang[c - 1] > t; c--) ang[c] = ang[c - 1]; ang[c] = t; }
    r = ang[(b * 95 + 99) / 100 - 1];
    free(ang);
    return r;
}

void stat_shape(const st_eigen *E, st_shape *s)
{
    s32 l1 = E->val[0] >> 14, l2 = E->val[1] >> 14, l3 = E->val[2] >> 14;   /* Q16.16 */
    s->p = l1 - l2; s->g = 2 * (l2 - l3); s->r = 3 * l3; s->b = s->p + s->g;
    s->c = E->val[2] > 0 ? mulsh(log2_frac(E->val[0]) - log2_frac(E->val[2]), 45426L /* ln 2 */, 16) : -FIX(1);
    {   s32 sum = 0, d;
        int k;
        for (k = 0; k < 3; k++) { d = E->val[k] - FRAC_ONE / 3; sum += mulsh(d, d, 30) >> 14; }   /* Q16.16 (not mulsh(d, d, 44): the 386 shifts mod 32) */
        s->i = mulsh(sum, FIX(15) / 2, 16);
    }
}

/* chi-square with 5 degrees of freedom, the chance of s or more (s, the result Q16.16). An odd number of degrees has a
   closed form (Abramowitz & Stegun 26.4.4-5): 2 Q(x) + sqrt(2/pi) x e^(-x^2/2) (1 + x^2/3), x = sqrt s -- Q(x), the
   normal tail, phi(x) t (b1 + t (b2 + ... b5 t)), t = 1 / (1 + 0.2316419 x) (26.2.17: within 7.5e-8). So
   p = e^(-s/2) sqrt(2/pi) (poly(t) + x (1 + s/3)) */
s32 stat_chi2_5(s32 s)
{
    static const s32 B[5] = { 342933307L, -382857446L, 1912847369L, -1955558716L, 1428371292L };   /* Q2.30 */
    s32 x, t, poly, e, a, term, p;
    int k;
    if (s <= 0) return FIX(1);
    if (s >= FIX(42)) return 0;                          /* (under 1e-7: no 65536th of it) */
    x = (s32)isqrt32((u32)s << 8) << 4;                  /* sqrt s, Q16.16 (to 1/4096) */
    t = divsh(FIX(1), FIX(1) + mulsh(x, 15181L /* 0.2316419 */, 16), 30);   /* Q2.30 */
    for (poly = B[4], k = 3; k >= 0; k--) poly = B[k] + mulsh(t, poly, 30);
    poly = mulsh(t, poly, 30);
    a = mulsh(s >> 1, 94548L /* log2 e */, 16);          /* e^(-s/2) = 2^-a, a below 30.3 */
    e = fix_exp2(FIX(14) - a);                           /* 2^(14-a) Q16.16: 2^-a in Q2.30 -- the small ones (e^-10 is 4.5e-5:
                                                            three 65536ths) kept to the 2^30th, before the term multiplies them */
    term = (poly >> 14) + mulsh(x, FIX(1) + s / 3, 16);
    p = mulsh(mulsh(e, 52290L /* sqrt(2/pi) */, 16), term, 30);
    return p < 0 ? 0 : p > FIX(1) ? FIX(1) : p;
}
s32 stat_bingham_test(const st_eigen *E, long n, int *level, s32 *p)
{
    s32 sum = 0, d, st = 0, q;
    int k;
    for (k = 0; k < 3; k++) { d = E->val[k] - FRAC_ONE / 3; sum += mulsh(d, d, 30); }   /* Q2.30: squared where the bits
                                                            are (near uniform, S - 1/3 is a few hundredths) -- not after Q16.16 */
    if (n > 0 && sum > 0) {                              /* (15n/2) sum, Q16.16 = sum (Q30) x 15n >> 15, at most 32 767 */
        s32 m = (s32)(15L * (n > 100000000L ? 100000000L : n));
        st = sum >= divsh(FIX(32767), m, 15) ? FIX(32767) : mulsh(sum, m, 15);
    }
    q = stat_chi2_5(st);
    if (p) *p = q;
    *level = q < FIX(1) / 100 ? 1 : q < FIX(1) / 20 ? 5 : 0;
    return st;
}
void stat_shape_tested(st_eigen *E, long n)
{
    int lev;
    stat_bingham_test(E, n, &lev, 0);
    if (!lev) E->shape = ST_UNIFORM;
}

static int cmp_s32(const void *a, const void *b) { s32 x = *(const s32 *)a, y = *(const s32 *)b; return x < y ? -1 : x > y; }

/* sqrt n + a + b / sqrt n, Q16.16 (a, b Q16.16) */
static s32 stephens(long n, s32 a, s32 b)
{
    s32 r = (s32)isqrt32((u32)(n > 65535L ? 65535L : n) << 16) << 8;   /* sqrt n, Q16.16 (to 1/256) */
    return r + a + divsh(b, r, 16);
}
int stat_fisher_fit(const dvec *d, long n, const dvec *mean, st_fisherfit *r)
{
    s32 *x, *u, xbar, F, D = 0, Dp = 0, Dm = 0, t, lo, hi;
    dvec a, b, v;
    acc64 S;
    long i;
    if (n < 5 || !(x = (s32 *)malloc((size_t)n * 2 * sizeof *x))) return 0;
    u = x + n;
    /* a frame about the mean: a, b square to it and to each other */
    v.e = 0; v.n = 0; v.u = FRAC_ONE;
    if (st_dot(mean, &v) > FRAC_ONE / 2 || st_dot(mean, &v) < -FRAC_ONE / 2) { v.e = FRAC_ONE; v.u = 0; }
    st_cross(mean, &v, &a); st_unit(&a);
    st_cross(mean, &a, &b); st_unit(&b);
    acc_zero(&S);
    for (i = 0; i < n; i++) {
        s32 c = st_dot(&d[i], mean), sgn = c < 0 ? -1 : 1;
        if (c < 0) c = -c;
        x[i] = (FRAC_ONE - c) >> 14;                     /* 1 - cos, Q16.16 */
        acc_add(&S, x[i]);
        t = cordic_atan2(sgn * st_dot(&d[i], &b), sgn * st_dot(&d[i], &a));   /* the longitude, (-180, 180] */
        u[i] = divsh(t + FIX(180), FIX(360), 16);        /* [0, 1], Q16.16 */
    }
    xbar = acc_div(&S, (s32)n);
    qsort(x, (size_t)n, sizeof *x, cmp_s32);
    qsort(u, (size_t)n, sizeof *u, cmp_s32);
    for (i = 0; i < n; i++) {
        lo = divsh((s32)i, (s32)n, 16); hi = divsh((s32)(i + 1), (s32)n, 16);   /* (i)/n, (i+1)/n */
        t = xbar > 0 ? mulsh(divsh(x[i], xbar, 16), 94548L /* log2 e */, 16) : FIX(17);   /* e^-(x/xbar) = 2^-t */
        F = FIX(1) - (t >= FIX(17) ? 0 : fix_exp2(-t));  /* (fix_exp2 shifts by 32 or more below 2^-17) */
        if (hi - F > D) D = hi - F;
        if (F - lo > D) D = F - lo;
        if (hi - u[i] > Dp) Dp = hi - u[i];
        if (u[i] - lo > Dm) Dm = u[i] - lo;
    }
    free(x);
    r->me = mulsh(D - (s32)(13107L / n) /* 0.2/n */, stephens(n, 17039L /* 0.26 */, FIX(1) / 2), 16);
    r->mu = mulsh(Dp + Dm, stephens(n, -37159L /* -0.567 */, 106365L /* 1.623 */), 16);   /* (FLE: the mean estimated makes the longitudes evener than uniform; Stephens's fully specified form never rejects) */
    r->lme = r->me >= 85721L /* 1.308 */ ? 1 : r->me >= 71696L /* 1.094 */ ? 5 : 0;
    r->lmu = r->mu >= 88277L /* 1.347 */ ? 1 : r->mu >= 79102L /* 1.207 */ ? 5 : 0;
    return 1;
}

/* x^(1/3), x > 0, Q16.16 */
static s32 cbrt16(s32 x)
{
    s32 l = log2_frac(x) + FIX(14);                       /* log2 x */
    l = l / 3;
    return l <= -FIX(17) ? 0 : l >= FIX(15) ? 0x7FFFFFFFL : fix_exp2(l);
}
s32 stat_f_z(s32 F, long d1, long d2)
{
    s32 a1 = divsh(2, (s32)(9 * d1), 16), a2 = divsh(2, (s32)(9 * d2), 16), c, num, v;
    if (F <= 0) return -FIX(10);
    if (F > FIX(30000)) F = FIX(30000);
    c = cbrt16(F);
    num = mulsh(FIX(1) - a2, c, 16) - (FIX(1) - a1);
    v = a1 + mulsh(mulsh(c, c, 16), a2, 16);              /* the variance, Q16.16 */
    v = (s32)isqrt32((u32)v) << 8;                       /* its root, Q16.16 (to 1/256) */
    return v > 0 ? divsh(num, v, 16) : FIX(10);
}

/* a sample's mean (folded to its principal axis), Q2.30, and R = n Rbar, Q16.16 */
static int resultant(const dvec *d, long n, dvec *m, s32 *R)
{
    s32 T[6];
    st_eigen E;
    long cnt;
    st_tensor(d, n, T);
    if (!st_eigen3(T, &E) || !wsum(d, n, 0, &E.vec[0], m, &cnt)) return 0;
    *R = mulsh(FIX(n), frac_sqrt(m30(m->e, m->e) + m30(m->n, m->n) + m30(m->u, m->u)), 30);
    return 1;
}
int stat_compare(const dvec *a, long na, const dvec *b, long nb, st_compare *r)
{
    dvec m1, m2, mc;
    s32 R1, R2, R, f1, f2, num, den, c;
    long N = na + nb;
    if (na < 3 || nb < 3 || N > 32000L || !resultant(a, na, &m1, &R1) || !resultant(b, nb, &m2, &R2)) return 0;
    if (st_dot(&m1, &m2) < 0) { m2.e = -m2.e; m2.n = -m2.n; m2.u = -m2.u; }   /* (the second to the first's side) */
    f1 = divsh((s32)na, (s32)N, 30); f2 = divsh((s32)nb, (s32)N, 30);
    mc.e = m30(m1.e, f1) + m30(m2.e, f2); mc.n = m30(m1.n, f1) + m30(m2.n, f2); mc.u = m30(m1.u, f1) + m30(m2.u, f2);
    R = mulsh(FIX(N), frac_sqrt(m30(mc.e, mc.e) + m30(mc.n, mc.n) + m30(mc.u, mc.u)), 30);
    r->m1 = m1; r->m2 = m2;
    st_unit(&r->m1); st_unit(&r->m2);
    c = st_dot(&r->m1, &r->m2);
    r->angle = frac_acos(c > FRAC_ONE ? FRAC_ONE : c);
    st_lower(&r->m1); st_lower(&r->m2);
    r->k1 = FIX(na) - R1 > 0 ? divsh(FIX(na - 1), FIX(na) - R1, 16) : FIX(32767);
    r->k2 = FIX(nb) - R2 > 0 ? divsh(FIX(nb - 1), FIX(nb) - R2, 16) : FIX(32767);
    /* the means */
    num = R1 + R2 - R; den = FIX(N) - R1 - R2;
    r->fmean = den > 0 ? mulsh(FIX(N - 2), divsh(num < 0 ? 0 : num, den, 16), 16) : FIX(30000);
    if (den > 0) {                                       /* small kappa: F / (1 + 3/(8 kappa)), kappa pooled = (N - 2)/(N - R1 - R2);
                                                            by Monte Carlo it brings the null rate to 5.5-6% from 6.3-6.5 */
        s32 kp = divsh(FIX(N - 2), den, 16);
        if (kp > 0) r->fmean = divsh(r->fmean, FIX(1) + divsh(FIX(3), mulsh(FIX(8), kp, 16), 16), 16);
    }
    r->dm1 = 2; r->dm2 = 2 * N - 4;
    c = stat_f_z(r->fmean, r->dm1, r->dm2);
    r->lmean = c >= 152437L /* 2.326 */ ? 1 : c >= 107807L /* 1.645 */ ? 5 : 0;
    /* the spreads: the larger ratio, on its degrees of freedom; two-sided, so 2.5% and 0.5% a side */
    num = FIX(na) - R1 > 0 ? mulsh(FIX(nb - 1), FIX(na) - R1, 16) : 1;     /* (n2 - 1)(n1 - R1) */
    den = FIX(nb) - R2 > 0 ? mulsh(FIX(na - 1), FIX(nb) - R2, 16) : 1;     /* (n1 - 1)(n2 - R2) */
    if (num >= den) { r->fdisp = divsh(num, den, 16); r->dd1 = 2 * na - 2; r->dd2 = 2 * nb - 2; }
    else { r->fdisp = divsh(den, num, 16); r->dd1 = 2 * nb - 2; r->dd2 = 2 * na - 2; }
    c = stat_f_z(r->fdisp, r->dd1, r->dd2);
    r->ldisp = c >= 168821L /* 2.576 */ ? 1 : c >= 128451L /* 1.960 */ ? 5 : 0;
    return 1;
}

/* ---- Kent ---- */
static s32 quad(const s32 T[6], const dvec *a)   /* a'Ta, Q2.30 */
{
    s32 x = a->e, y = a->n, z = a->u;
    return m30(m30(x, x), T[0]) + m30(m30(y, y), T[3]) + m30(m30(z, z), T[5])
         + 2 * (m30(m30(x, y), T[1]) + m30(m30(x, z), T[2]) + m30(m30(y, z), T[4]));
}
static s32 bil(const s32 T[6], const dvec *a, const dvec *b)   /* a'Tb, Q2.30 */
{
    return m30(a->e, m30(T[0], b->e) + m30(T[1], b->n) + m30(T[2], b->u))
         + m30(a->n, m30(T[1], b->e) + m30(T[3], b->n) + m30(T[4], b->u))
         + m30(a->u, m30(T[2], b->e) + m30(T[4], b->n) + m30(T[5], b->u));
}
static void square_to(const dvec *a, dvec *u, dvec *v)   /* two directions square to a and each other */
{
    dvec z;
    z.e = 0; z.n = 0; z.u = FRAC_ONE;
    if (st_dot(a, &z) > FRAC_ONE / 2 || st_dot(a, &z) < -FRAC_ONE / 2) { z.e = FRAC_ONE; z.u = 0; }
    st_cross(a, &z, u); st_unit(u);
    st_cross(a, u, v); st_unit(v);
}
/* the 95% half-angle from sqrt(q), q Q2.30: asin, or 90 when q reaches 1 */
static s32 asin_of_sqrt(s32 q)
{
    s32 s;
    if (q >= FRAC_ONE || q < 0) return FIX(90);
    s = frac_sqrt(q);
    return cordic_atan2(s, frac_sqrt(FRAC_ONE - m30(s, s)));
}
int stat_kent(const dvec *d, long n, st_kent *k)
{
    s32 T[6], buu, buv, bvv, r1, r2, psi, cs, sn, d1, d2, q;
    st_eigen E;
    dvec m, u, v;
    long cnt;
    if (n < 5) return 0;
    st_tensor(d, n, T);
    if (!st_eigen3(T, &E) || !wsum(d, n, 0, &E.vec[0], &m, &cnt)) return 0;
    r1 = frac_sqrt(m30(m.e, m.e) + m30(m.n, m.n) + m30(m.u, m.u));
    k->g1 = m; st_unit(&k->g1);
    square_to(&k->g1, &u, &v);
    buu = quad(T, &u); bvv = quad(T, &v); buv = bil(T, &u, &v);
    psi = cordic_atan2(2 * buv, buu - bvv) / 2;           /* the major axis, from u */
    cordic_rot(psi, &cs, &sn);
    k->g2.e = m30(cs, u.e) + m30(sn, v.e); k->g2.n = m30(cs, u.n) + m30(sn, v.n); k->g2.u = m30(cs, u.u) + m30(sn, v.u);
    st_unit(&k->g2);
    st_cross(&k->g1, &k->g2, &k->g3); st_unit(&k->g3);
    r2 = quad(T, &k->g2) - quad(T, &k->g3);               /* the two eigenvalues' difference, square to g1 */
    d1 = 2 * (FRAC_ONE - r1) - r2; d2 = 2 * (FRAC_ONE - r1) + r2;
    if (d1 <= 0 || d2 <= 0) return 0;
    k->kappa = divsh(FIX(1), d1, 30) + divsh(FIX(1), d2, 30);
    k->beta = (divsh(FIX(1), d1, 30) - divsh(FIX(1), d2, 30)) / 2;
    /* the cone: asin(sqrt(5.991 s / n) / r1), s the scatter along each axis */
    q = divsh(mulsh(quad(T, &k->g2) / (s32)n, 392631L /* 5.991 */, 16), m30(r1, r1), 30);
    k->e2 = asin_of_sqrt(q);
    q = divsh(mulsh(quad(T, &k->g3) / (s32)n, 392631L, 16), m30(r1, r1), 30);
    k->e3 = asin_of_sqrt(q);
    st_lower(&k->g1);
    return 1;
}

/* ---- Bingham ---- */
/* E[(x.e2)^2], E[(x.e3)^2] and the fourth moments, under exp(k2 x2^2 + k3 x3^2), by the midpoint rule in coordinates
   that follow the concentrations: a, the latitude from the e1-e2 great circle (x3 = sin a), and p, the longitude about
   e3 (x2 = cos a sin p); area cos a. Each runs to where the density has fallen to e^-14 along its own axis -- a only
   as far as k3 allows, p as far as k2 -- so a girdle's narrow band and a cluster's both get their 64 x 48 steps. An
   eighth of the sphere, the rest by symmetry */
static s32 reach(s32 k)                                /* the angle where k sin^2 = -14, or 90 */
{
    return k < -FIX(14) ? asin_of_sqrt(divsh(FIX(14), -k, 30)) : FIX(90);
}
static void bmom(s32 k2, s32 k3, s32 *t2, s32 *t3, s32 *q2, s32 *q3)
{
    acc64 Z, A2, A3, B2, B3;
    s32 amax = reach(k3), pmax = reach(k2), al, ca, sa, c2a, ps, cp, sp, x2, x3, arg, w, f;
    int i, j;
    const int NA = 64, NP = 48;
    acc_zero(&Z); acc_zero(&A2); acc_zero(&A3); acc_zero(&B2); acc_zero(&B3);
    for (i = 0; i < NA; i++) {
        al = (s32)((amax / NA) * i + amax / (2 * NA));
        cordic_rot(al, &ca, &sa);
        c2a = m30(ca, ca); x3 = m30(sa, sa);
        for (j = 0; j < NP; j++) {
            ps = (s32)((pmax / NP) * j + pmax / (2 * NP));
            cordic_rot(ps, &cp, &sp);
            x2 = m30(c2a, m30(sp, sp));
            arg = mulsh(mulsh(k2, x2, 30) + mulsh(k3, x3, 30), 94548L /* log2 e */, 16);   /* <= 0, base 2 */
            f = arg <= -FIX(17) ? 0 : fix_exp2(arg);   /* Q16.16 */
            w = m30(f << 14, ca);                         /* the density times the area, Q2.30 (the cells all alike: they cancel) */
            acc_add(&Z, w);
            acc_add(&A2, m30(w, x2)); acc_add(&A3, m30(w, x3));
            acc_add(&B2, m30(m30(w, x2), x2)); acc_add(&B3, m30(m30(w, x3), x3));
        }
    }
    {   s32 z = acc_div(&Z, NA * NP);
        *t2 = divsh(acc_div(&A2, NA * NP), z, 30); *t3 = divsh(acc_div(&A3, NA * NP), z, 30);
        if (q2) { *q2 = divsh(acc_div(&B2, NA * NP), z, 30); *q3 = divsh(acc_div(&B3, NA * NP), z, 30); }
    }
}
void stat_bingham_moments(s32 k2, s32 k3, s32 *t2, s32 *t3) { bmom(k2, k3, t2, t3, 0, 0); }

int stat_bingham(const dvec *d, long n, st_bingham *b)
{
    s32 T[6], tau[3], k2, k3, e2, e3, f2, f3, v2, v3, step;
    int it, i, j;
    if (n < 5) return 0;
    st_tensor(d, n, T);
    if (!st_eigen3(T, &b->E)) return 0;
    for (i = 0; i < 3; i++) tau[i] = b->E.val[i];
    /* a start: the tangent normal's -1/(2 tau), held within (-4000, -0.05) */
    k2 = tau[1] > FRAC_ONE / 3 - (1L << 20) ? -FIX(1) / 20 : -divsh(FIX(1), 2 * tau[1] > 0 ? 2 * tau[1] : 1, 30);
    k3 = tau[2] > FRAC_ONE / 3 - (1L << 20) ? -FIX(1) / 20 : -divsh(FIX(1), 2 * tau[2] > 0 ? 2 * tau[2] : 1, 30);
    for (it = 0; it < 80; it++) {                        /* Newton, each axis by its own derivative (Var of x^2) */
        int done;
        bmom(k2, k3, &e2, &e3, &f2, &f3);
        v2 = f2 - m30(e2, e2); v3 = f3 - m30(e3, e3);
        done = (e2 - tau[1] < 2048 && tau[1] - e2 < 2048) && (e3 - tau[2] < 2048 && tau[2] - e3 < 2048);   /* (2e-6) */
        if (done) break;
        if (v2 > 0) { step = divsh(e2 - tau[1], v2, 16); if (step > -k2 / 2 + FIX(2)) step = -k2 / 2 + FIX(2); if (step < -FIX(500)) step = -FIX(500); k2 -= step; }
        if (v3 > 0) { step = divsh(e3 - tau[2], v3, 16); if (step > -k3 / 2 + FIX(2)) step = -k3 / 2 + FIX(2); if (step < -FIX(500)) step = -FIX(500); k3 -= step; }
        if (k2 > 0) k2 = 0;
        if (k3 > 0) k3 = 0;
        if (k2 < -FIX(4000)) k2 = -FIX(4000);
        if (k3 < -FIX(4000)) k3 = -FIX(4000);
    }
    b->iters = it;
    b->k[0] = 0; b->k[1] = k2; b->k[2] = k3;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) {
        s32 dk = b->k[i] - b->k[j], dt = tau[i] - tau[j], prod, q;
        b->c[i][j] = 0;
        if (i == j) continue;
        prod = mulsh(dk, dt, 30);                         /* (ki - kj)(Si - Sj), Q16.16 */
        if (prod <= 0) { b->c[i][j] = FIX(90); continue; }
        q = divsh((s32)(392631L /* 5.991 */ / (2 * n)), prod, 30);   /* the angle squared, radians, Q2.30 (saturates: 90) */
        b->c[i][j] = asin_of_sqrt(q);
    }
    return 1;
}

s32 stat_terzaghi(const dvec *pole, const dvec *line, s32 wmax)
{
    s32 c = st_dot(pole, line), w;
    if (c < 0) c = -c;
    if (c <= 0) return wmax;
    w = divsh(FRAC_ONE, c, 16);                          /* 1 / |cos delta|, Q16.16 */
    return w > wmax ? wmax : w;
}
