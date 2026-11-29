/*
 * SETS.C -- joint sets, found by the program: spherical k-means, and a
 * mixture of Fisher distributions fitted by EM with BIC to say how many.
 *
 * Joints are axial: a pole and its opposite are the same plane. So the
 * distance is 1 - |cos|, a set's centre is the principal axis (S1) of its
 * members' orientation tensor, and the distribution in the mixture is the
 * BIPOLAR Fisher -- the Fisher and its antipode, half each:
 *
 *     f(x) = kappa / (4 pi sinh kappa) * cosh(kappa x.mu)
 *
 * Its normalising constant is closed (no Bessel, no Kummer: the reason it is
 * the one used here), and its mean |cos| to the axis is 1 - tanh(kappa/2)/kappa,
 * which is inverted by bisection for kappa.
 *
 * Everything is done in base-2 logarithms (log2_frac and fix_exp2 are what an
 * integer machine has), reported in natural units. A measurement whose
 * density under the fitted mixture is below the uniform one, 1/(4 pi), is an
 * outlier: no set explains it better than no sets at all. The number of sets
 * is the k with the least BIC = -2 ln L + (4k - 1) ln n (two angles, a kappa
 * and a share per set, the shares summing to one), against k = 0, the uniform
 * sphere. k-means starts are k-means++ from a fixed seed, the best of five:
 * the same sets every time, on every machine.
 */
#include <stdlib.h>
#include <string.h>
#include "sets.h"
#include "stats.h"

#define LOG2E     94548L                 /* log2 e, Q16.16 */
#define LN2       45426L                 /* ln 2 */
#define LOG2_4PI  239304L                /* log2 (4 pi) */
#define KLO       3277L                  /* kappa from 0.05 */
#define KHI       FIX(400)               /* to 400 */
#define INF       0x7FFFFFFFL

static s32 m30(s32 a, s32 b) { return mulsh(a, b, 30); }
static s32 absdot(const dvec *a, const dvec *b) { s32 c = st_dot(a, b); return c < 0 ? -c : c; }
static s32 exp2n(s32 x) { return x <= -FIX(17) ? 0 : fix_exp2(x); }       /* 2^x, x <= 0 (below 2^-17: under one unit; and fix_exp2 would shift by 32) */
static s32 lg2(s32 q16) { return log2_frac(q16) + FIX(14); }              /* log2 of a Q16.16 */

/* log2(1 + e^-2y), log2(1 - e^-2y), y >= 0 Q16.16 */
static s32 l2_1pe(s32 y)
{
    s32 t = mulsh(y, 2 * LOG2E, 16), u;
    if (t > FIX(17)) return 0;
    u = exp2n(-t);
    return u >= FIX_ONE ? FIX(1) : log2_frac((FIX_ONE + u) << 14);
}
static s32 l2_1me(s32 y)
{
    s32 t = mulsh(y, 2 * LOG2E, 16), u;
    if (t > FIX(17)) return 0;
    u = FIX_ONE - exp2n(-t);
    return log2_frac((u < 1 ? 1 : u) << 14);
}
static s32 log2cosh(s32 y) { return mulsh(y, LOG2E, 16) - FIX(1) + l2_1pe(y); }
static s32 log2sinh(s32 k) { return mulsh(k, LOG2E, 16) - FIX(1) + l2_1me(k); }

/* the mean |cos| a bipolar Fisher of kappa has to its axis: 1 - tanh(kappa/2)/kappa, Q2.30 */
static s32 g_of(s32 k)
{
    s32 u = exp2n(-mulsh(k, LOG2E, 16)), th = divsh(FIX_ONE - u, FIX_ONE + u, 30);
    return FRAC_ONE - divsh(th, k, 16);
}
s32 set_kappa_of(s32 r)
{
    s32 lo = KLO, hi = KHI, mid;
    int i;
    if (r <= g_of(lo)) return lo;
    if (r >= g_of(hi)) return hi;
    for (i = 0; i < 30 && hi - lo > 1; i++) { mid = lo + (hi - lo) / 2; if (g_of(mid) < r) lo = mid; else hi = mid; }
    return lo;
}

/* the principal axis of the measurements weighted by w (Q2.30, `stride` apart), or of those labelled `want` (w
   null); *share: the mean weight. And the weighted mean |cos| to it */
static int axis_of(const dvec *d, long n, const s32 *w, int stride, const unsigned char *lab, int want, dvec *ax, s32 *share, s32 *rb)
{
    acc64 a[6], sq, sr;
    s32 T[6], Q, q, e, nn, u;
    long i, c = 0;
    int j;
    st_eigen E;
    for (j = 0; j < 6; j++) acc_zero(&a[j]);
    acc_zero(&sq); acc_zero(&sr);
    for (i = 0; i < n; i++) {
        q = w ? w[i * stride] : lab[i] == want ? FRAC_ONE : 0;
        if (q <= 0) continue;
        e = d[i].e; nn = d[i].n; u = d[i].u;
        acc_add(&a[0], m30(m30(e, e), q)); acc_add(&a[1], m30(m30(e, nn), q)); acc_add(&a[2], m30(m30(e, u), q));
        acc_add(&a[3], m30(m30(nn, nn), q)); acc_add(&a[4], m30(m30(nn, u), q)); acc_add(&a[5], m30(m30(u, u), q));
        acc_add(&sq, q);
        c++;
    }
    if (!c || (Q = acc_div(&sq, (s32)n)) <= 0) return 0;
    for (j = 0; j < 6; j++) T[j] = divsh(acc_div(&a[j], (s32)n), Q, 30);
    if (!st_eigen3(T, &E)) return 0;
    *ax = E.vec[0];
    if (share) *share = Q;
    if (rb) {
        for (i = 0; i < n; i++) {
            q = w ? w[i * stride] : lab[i] == want ? FRAC_ONE : 0;
            if (q > 0) acc_add(&sr, m30(absdot(&d[i], ax), q));
        }
        *rb = divsh(acc_div(&sr, (s32)n), Q, 30);
    }
    return 1;
}

/* the mixture at each measurement: r (n x (k + 1) responsibilities, Q2.30, the background's last; n x k without
   one) or null; lab (the likeliest set, SET_NONE when it is the background) or null. Returns ln L, Q8 */
static s32 estep(const dvec *d, long n, const set_fit *f, s32 *r, unsigned char *lab, long *nout)
{
    s32 C[SET_MAX + 1], L[SET_MAX + 1], e[SET_MAX + 1], m, s, p, x;
    long i;
    int j, b, k = f->k;
    acc64 S;
    int kk = k + (f->noise > 0);                         /* the background, when there is one, is "set" k */
    for (j = 0; j < k; j++) C[j] = log2_frac(f->pi[j]) + lg2(f->kappa[j]) - LOG2_4PI - log2sinh(f->kappa[j]);
    if (kk > k) C[k] = log2_frac(f->noise) - LOG2_4PI;
    acc_zero(&S);
    if (nout) *nout = 0;
    for (i = 0; i < n; i++) {
        m = -INF; b = 0;
        for (j = 0; j < kk; j++) {
            L[j] = j < k ? C[j] + log2cosh(mulsh(f->kappa[j], absdot(&d[i], &f->axis[j]), 30)) : C[j];
            if (L[j] > m) { m = L[j]; b = j; }
        }
        for (s = 0, j = 0; j < kk; j++) { x = L[j] - m; e[j] = exp2n(x); s += e[j]; }
        p = m + lg2(s);                                  /* log2 of the mixture's density here */
        acc_add(&S, p);
        if (r) for (j = 0; j < kk; j++) r[i * kk + j] = divsh(e[j], s, 30);
        if (lab) {
            if (b == k) { lab[i] = SET_NONE; if (nout) (*nout)++; }   /* the background explains it best */
            else lab[i] = (unsigned char)b;
        }
    }
    return mulsh(acc_div(&S, 256), LN2, 16);             /* log2 Q16 summed -> /256: Q8; times ln 2 */
}

static void finish(set_fit *f, const unsigned char *lab, long n)
{
    long i;
    s32 lnn = mulsh(log2_frac((s32)n) + FIX(30), LN2, 24);   /* ln n, Q8 */
    int j;
    for (j = 0; j < f->k; j++) f->cnt[j] = 0;
    for (i = 0; i < n; i++) if (lab[i] < f->k) f->cnt[lab[i]]++;
    f->bic = -2 * f->ll + (4 * f->k - 1 + (f->noise > 0)) * lnn;   /* two angles, a kappa, a share a set; the background's share */
}

/* ---- k-means ---- */
static unsigned long seed;
static s32 rnd24(void) { seed = seed * 1103515245UL + 12345UL; return (s32)((seed >> 8) & 0xFFFFFFUL); }

static s32 nearest(const dvec *v, const dvec *ax, int k, int *which)
{
    s32 best = -1, c;
    int j;
    for (j = 0; j < k; j++) if ((c = absdot(v, &ax[j])) > best) { best = c; if (which) *which = j; }
    return best;
}

/* one run: k-means++ seeds, then Lloyd to a standstill. The score: the mean |cos| to the centres, Q2.30 */
static int kmeans_once(const dvec *d, long n, int k, unsigned char *lab, dvec *ax, s32 *score, int *iters)
{
    long i;
    int c, j, it;
    acc64 S;
    ax[0] = d[mulsh(rnd24(), (s32)n, 24)];
    for (c = 1; c < k; c++) {                            /* the next seed: likelier the farther from those chosen */
        u32 total = 0, t, run = 0;
        for (i = 0; i < n; i++) total += (u32)(FRAC_ONE - nearest(&d[i], ax, c, 0)) >> 20;
        if (!total) return 0;                            /* (fewer distinct directions than sets) */
        t = (u32)mulsh(rnd24(), (s32)total, 24);
        for (i = 0; i < n; i++) { run += (u32)(FRAC_ONE - nearest(&d[i], ax, c, 0)) >> 20; if (run > t) break; }
        ax[c] = d[i < n ? i : n - 1];
    }
    for (i = 0; i < n; i++) lab[i] = SET_NONE;
    for (it = 0; it < 100; it++) {
        long moved = 0;
        for (i = 0; i < n; i++) { nearest(&d[i], ax, k, &j); if (lab[i] != j) { lab[i] = (unsigned char)j; moved++; } }
        if (!moved) break;
        for (j = 0; j < k; j++) if (!axis_of(d, n, 0, 0, lab, j, &ax[j], 0, 0)) {
            long far = 0;                                /* emptied: it takes the measurement worst served */
            s32 worst = INF, q;
            for (i = 0; i < n; i++) if ((q = absdot(&d[i], &ax[lab[i]])) < worst) { worst = q; far = i; }
            ax[j] = d[far]; lab[far] = (unsigned char)j;
        }
    }
    acc_zero(&S);
    for (i = 0; i < n; i++) acc_add(&S, absdot(&d[i], &ax[lab[i]]));
    *score = acc_div(&S, (s32)n);
    *iters = it;
    return 1;
}

int set_kmeans(const dvec *d, long n, int k, unsigned char *lab, set_fit *f)
{
    unsigned char *tl;
    dvec ax[SET_MAX];
    s32 score, best = -1, rb;
    int run, j, it;
    if (k < 1 || k > SET_MAX || n < 2 * k || !(tl = (unsigned char *)malloc((size_t)n))) return 0;
    seed = 19930401UL;
    f->k = k; f->iters = 0; f->noise = 0;
    for (run = 0; run < (k == 1 ? 1 : 5); run++) {
        if (!kmeans_once(d, n, k, tl, ax, &score, &it) || score <= best) continue;
        best = score;
        memcpy(lab, tl, (size_t)n);
        memcpy(f->axis, ax, sizeof ax);
        f->iters = it;
    }
    free(tl);
    if (best < 0) return 0;
    for (j = 0; j < k; j++) {
        s32 sh;
        if (!axis_of(d, n, 0, 0, lab, j, &f->axis[j], &sh, &rb)) return 0;
        f->pi[j] = sh < 1 ? 1 : sh;
        f->kappa[j] = set_kappa_of(rb);
    }
    f->outliers = 0;
    f->ll = estep(d, n, f, 0, 0, 0);
    finish(f, lab, n);
    return 1;
}

int set_em(const dvec *d, long n, int k, unsigned char *lab, set_fit *f)
{
    s32 *r, sh, rb, least = divsh(2, (s32)n, 30);
    int it, j, kk = k + 1;
    long i;
    if (!set_kmeans(d, n, k, lab, f)) return 0;
    if (!(r = (s32 *)malloc((size_t)n * kk * sizeof *r))) return 0;
    f->noise = FRAC_ONE / 20;                            /* the background starts with a twentieth */
    for (j = 0; j < k; j++) f->pi[j] = m30(f->pi[j], FRAC_ONE - f->noise);
    /* EM creeps at the end: the likelihood stops rising long before kappa stops moving. So it runs until the
       parameters stand still -- each axis within 0.001 degree (cos 1 - 1.5e-10: 160 in Q2.30), kappa within
       1/4000 of itself, every share within 1/20000 */
    for (it = 0; it < 1000; it++) {
        acc64 S;
        int still = 1;
        estep(d, n, f, r, 0, 0);
        for (j = 0; j < k; j++) {
            dvec was = f->axis[j];
            s32 kw = f->kappa[j], pw = f->pi[j];
            if (!axis_of(d, n, r + j, kk, 0, 0, &f->axis[j], &sh, &rb) || sh < least) { free(r); return 0; }
            f->pi[j] = sh;
            f->kappa[j] = set_kappa_of(rb);
            if (absdot(&was, &f->axis[j]) < FRAC_ONE - 160 || labs((long)(f->kappa[j] - kw)) > kw / 4000 + 1
                || labs((long)(f->pi[j] - pw)) > FRAC_ONE / 20000) still = 0;
        }
        acc_zero(&S);
        for (i = 0; i < n; i++) acc_add(&S, r[i * kk + k]);
        sh = acc_div(&S, (s32)n);
        if (sh < 1024) sh = 1024;                        /* (2^-20: none to speak of, but its log stays finite) */
        if (labs((long)(sh - f->noise)) > FRAC_ONE / 20000) still = 0;
        f->noise = sh;
        if (still) break;
    }
    free(r);
    f->iters = it;
    f->ll = estep(d, n, f, 0, lab, &f->outliers);
    finish(f, lab, n);
    return 1;
}

int set_choose(const dvec *d, long n, int kmax, unsigned char *lab, set_fit *f, s32 *bic)
{
    unsigned char *tl;
    set_fit t;
    int k, kb = 0;
    if (kmax > SET_MAX) kmax = SET_MAX;
    bic[0] = n > 1600000L ? INF : (s32)n * 1296;         /* the uniform sphere: -2 ln L = 2 n ln(4 pi), no parameters */
    f->k = 0;
    if (!(tl = (unsigned char *)malloc((size_t)n + 1))) return 0;
    for (k = 1; k <= kmax; k++) {
        bic[k] = INF;
        if (n < 5L * k || !set_em(d, n, k, tl, &t)) continue;
        bic[k] = t.bic;
        if (t.bic < bic[kb]) { kb = k; *f = t; memcpy(lab, tl, (size_t)n); }
    }
    free(tl);
    if (!kb) { long i; for (i = 0; i < n; i++) lab[i] = SET_NONE; }
    return kb;
}

void set_order(set_fit *f, unsigned char *lab, long n)
{
    int o[SET_MAX], inv[SET_MAX], a, b, t;
    set_fit g = *f;
    long i;
    for (a = 0; a < f->k; a++) o[a] = a;
    for (a = 1; a < f->k; a++) for (b = a; b > 0 && f->cnt[o[b - 1]] < f->cnt[o[b]]; b--) { t = o[b]; o[b] = o[b - 1]; o[b - 1] = t; }
    for (a = 0; a < f->k; a++) {
        inv[o[a]] = a;
        f->axis[a] = g.axis[o[a]]; f->kappa[a] = g.kappa[o[a]]; f->pi[a] = g.pi[o[a]]; f->cnt[a] = g.cnt[o[a]];
    }
    for (i = 0; i < n; i++) if (lab[i] < f->k) lab[i] = (unsigned char)inv[lab[i]];
}
