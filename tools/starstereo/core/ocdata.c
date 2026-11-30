/*
 * OCDATA.C -- oriented core over a whole dataset. The logged angles (alpha,
 * beta, gamma) stay as they were typed; what they mean, given the hole's
 * direction at each depth, becomes a NEW layer, the row's other columns
 * carried along (the depth, the hole, the notes), so the core log and the
 * net can always be checked one against the other.
 *
 * The hole's direction at a row comes from one of three places: a straight
 * hole's azimuth and plunge, typed once; two columns of the row (a log that
 * carries the desurveyed direction already); or a downhole survey -- a file of
 * stations, hole / depth / azimuth / dip -- looked up by the row's hole and
 * depth. Between two stations the direction turns evenly (the tangent of
 * minimum curvature, the desurvey method every package uses); above the
 * first station it is the first's, below the last the last's.
 *
 * Dips: down positive or down negative (-60), whichever the file uses -- a
 * column or a survey with negatives and no positives is read as down
 * negative; mixed, by the majority (upward holes from underground are real).
 */
#include <stdlib.h>
#include <string.h>
#include "fileio.h"
#include "ocdata.h"
#include "doc.h"

/* ---- the survey ---- */
typedef struct { char hole[LBL]; s32 depth; dvec d; } station;
static station *sv;
static long nsv;
static int sv_neg;

static int hole_cmp(const char *a, const char *b)            /* case-blind */
{
    for (;; a++, b++) {
        int x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y || !x) return x - y;
    }
}
static int st_order(const void *a, const void *b)
{
    const station *p = (const station *)a, *q = (const station *)b;
    int c = hole_cmp(p->hole, q->hole);
    return c ? c : (p->depth < q->depth ? -1 : p->depth > q->depth);
}
static int named(const char *s, const char *const *names) { for (; *names; names++) if (lower_eq(s, *names)) return 1; return 0; }
static const char *const H_HOLE[] = { "hole", "holeid", "hole_id", "hole id", "bhid", "dhid", "borehole", "hole name", 0 };
static const char *const H_DEPTH[] = { "depth", "at", "md", "distance", "dist", "from", "survey depth", 0 };
static const char *const H_AZI[] = { "azimuth", "azi", "az", "azim", "brg", "bearing", 0 };
static const char *const H_DIP[] = { "dip", "inclination", "incl", "inc", "plunge", 0 };

void sv_clear(void) { free(sv); sv = 0; nsv = 0; sv_neg = 0; }
long sv_stations(void) { return nsv; }
int sv_down_negative(void) { return sv_neg; }
int sv_holes(void)
{
    long i;
    int k = 0;
    for (i = 0; i < nsv; i++) if (!i || hole_cmp(sv[i].hole, sv[i - 1].hole)) k++;
    return k;
}

int sv_load(const char *path, char *msg)
{
    FILE *f = file_open(path, "r");
    char line[512], *fl[24];
    int nf, c, ch = 0, cd = 1, ca = 2, ci = 3, head = 0;
    long cap = 0, k = 0, neg = 0, pos = 0, bad = 0, i;
    station *t = 0;
    s32 *dip = 0;
    if (!f) { strcpy(msg, "can't open the survey"); return 0; }
    while (fgets(line, sizeof line, f)) {
        nf = data_split(line, fl, 24);
        if (!nf) continue;
        if (!head) {                                     /* the first line: names, or (no letters) the data, in order */
            int h = -1, d = -1, a = -1, p = -1;
            head = 1;
            for (c = 0; c < nf; c++) {
                if (h < 0 && named(fl[c], H_HOLE)) h = c;
                else if (d < 0 && named(fl[c], H_DEPTH)) d = c;
                else if (a < 0 && named(fl[c], H_AZI)) a = c;
                else if (p < 0 && named(fl[c], H_DIP)) p = c;
            }
            if (h >= 0 && d >= 0 && a >= 0 && p >= 0) { ch = h; cd = d; ca = a; ci = p; continue; }
            if (h >= 0 || d >= 0 || a >= 0 || p >= 0) {
                strcpy(msg, "the survey needs hole, depth, azimuth and dip columns");
                fclose(f); free(t); free(dip); return 0;
            }
        }
        {
            s32 dep, az, dp;
            int mx = ch > cd ? ch : cd;
            if (ca > mx) mx = ca;
            if (ci > mx) mx = ci;
            if (nf <= mx || !fl[ch][0] || !parse_num(fl[cd], 2, &dep) || !st_parse_deg(fl[ca], &az) || !st_parse_deg(fl[ci], &dp)
                || dp < -FIX(90) || dp > FIX(90)) { bad++; continue; }
            if (k == cap) {
                long nc = cap ? cap * 2 : 64;
                station *nt = (station *)realloc(t, (size_t)nc * sizeof *t);
                s32 *nd = (s32 *)realloc(dip, (size_t)nc * sizeof *dip);
                if (nt) t = nt;
                if (nd) dip = nd;
                if (!nt || !nd) { strcpy(msg, "no memory for the survey"); fclose(f); free(t); free(dip); return 0; }
                cap = nc;
            }
            strncpy(t[k].hole, fl[ch], LBL - 1); t[k].hole[LBL - 1] = 0;
            t[k].depth = dep;
            t[k].d.e = deg_norm(az); t[k].d.n = dp;     /* (held as angles until the dips' sign is known) */
            dip[k] = dp;
            if (dp < 0) neg++; else if (dp > 0) pos++;
            k++;
        }
    }
    fclose(f);
    if (!k) { strcpy(msg, "no stations in the survey"); free(t); free(dip); return 0; }
    sv_clear();
    sv_neg = neg > pos;
    for (i = 0; i < k; i++) {
        s32 az = t[i].d.e;
        st_line(az, sv_neg ? -dip[i] : dip[i], &t[i].d);
    }
    free(dip);
    qsort(t, (size_t)k, sizeof *t, st_order);
    sv = t; nsv = k;
    sprintf(msg, "%ld stations in %d holes (dips: down %s)%s", k, sv_holes(), sv_neg ? "negative" : "positive", bad ? "; some lines unread" : "");
    return 1;
}

int sv_at(const char *hole, s32 depth, s32 *azi, s32 *plunge)
{
    long i, a = -1, b = -1;
    dvec d;
    for (i = 0; i < nsv; i++) if (!hole_cmp(sv[i].hole, hole)) { if (a < 0) a = i; b = i; }
    if (a < 0) return 0;
    if (depth <= sv[a].depth) d = sv[a].d;
    else if (depth >= sv[b].depth) d = sv[b].d;
    else {
        s32 t, span;
        for (i = a; i < b && sv[i + 1].depth < depth; i++) ;
        span = sv[i + 1].depth - sv[i].depth;
        t = span ? (s32)divsh(depth - sv[i].depth, span, 30) : 0;   /* Q2.30, 0..1 */
        d.e = sv[i].d.e + mulsh(t, sv[i + 1].d.e - sv[i].d.e, 30);  /* (normalised chords: the even turn, to well */
        d.n = sv[i].d.n + mulsh(t, sv[i + 1].d.n - sv[i].d.n, 30);  /*  under a hundredth of a degree at survey  */
        d.u = sv[i].d.u + mulsh(t, sv[i + 1].d.u - sv[i].d.u, 30);  /*  spacing's doglegs)                       */
        st_unit(&d);
    }
    if (d.u > 0) { s32 tr, pl; d.e = -d.e; d.n = -d.n; d.u = -d.u; st_to_line(&d, &tr, &pl); *azi = deg_norm(tr + FIX(180)); *plunge = -pl; }
    else st_to_line(&d, azi, plunge);
    return 1;
}

/* ---- the dataset ---- */
static int deg_of(long r, int c, s32 *v)
{
    char t[64];
    if (c < 0 || c >= ncols) return 0;
    cell_text(t, sizeof t, &rows[r], c);
    return t[0] && st_parse_deg(t, v);
}

long oc_to_layer(const oc_spec *sp, const char *name, char *msg)
{
    held_row *h;
    coldef *cd = 0;
    long i, j = 0, made, empty = 0, range = 0, nohole = 0, nogamma = 0, neg = 0, pos = 0, total = nrows;   /* (nrows is the new layer's, after) */
    int nc = ncols, dneg = 0;
    char t[64], hole[LBL];
    if (!nrows) { strcpy(msg, "no rows to convert"); return 0; }
    if (sp->src == OC_SURVEY && !nsv) { strcpy(msg, "load a survey first"); return 0; }
    if (sp->src == OC_COLS) {                            /* the dip column's sign: by its values */
        s32 v;
        for (i = 0; i < nrows; i++) if (deg_of(i, sp->hdip, &v)) { if (v < 0) neg++; else if (v > 0) pos++; }
        dneg = neg > pos;
    }
    if (!(h = (held_row *)calloc((size_t)nrows, sizeof *h))) { strcpy(msg, "no memory"); return -1; }
    if (nc && !(cd = (coldef *)malloc(nc * sizeof *cd))) { free(h); strcpy(msg, "no memory"); return -1; }
    if (nc) memcpy(cd, cols, nc * sizeof *cd);
    for (i = 0; i < nrows; i++) {
        s32 al, be, ga = 0, az = sp->azi, pl = sp->plunge, a1, a2;
        dvec v;
        int ok;
        if (!deg_of(i, sp->alpha, &al) || !deg_of(i, sp->beta, &be)) { empty++; continue; }
        if (sp->lines && !deg_of(i, sp->gamma, &ga)) { nogamma++; continue; }
        if (sp->src == OC_COLS) {
            if (!deg_of(i, sp->hazi, &az) || !deg_of(i, sp->hdip, &pl)) { nohole++; continue; }
            if (dneg) pl = -pl;
        } else if (sp->src == OC_SURVEY) {
            s32 dep;
            if (sp->hole < 0 || sp->depth < 0) { nohole++; continue; }
            cell_text(hole, sizeof hole, &rows[i], sp->hole);
            cell_text(t, sizeof t, &rows[i], sp->depth);
            if (!parse_num(t, 2, &dep) || !sv_at(hole, dep, &az, &pl)) { nohole++; continue; }
        }
        ok = sp->lines ? oc_line(az, pl, al, be, ga, sp->ref, &v) : oc_plane(az, pl, al, be, sp->ref, &v);
        if (!ok) { range++; continue; }
        if (sp->lines) st_to_line(&v, &a1, &a2); else st_to_plane(&v, &a1, &a2);
        if (!held_take(&h[j], &rows[i], nc)) break;
        h[j].kind = (char)(sp->lines ? 1 : 0); h[j].a1 = a1; h[j].a2 = a2;
        j++;
    }
    made = j ? doc_from_held(name, h, j, cd, nc) : 0;
    held_free(h, j, nc);
    free(h); free(cd);
    if (made < 0) { strcpy(msg, "a document holds 16 datasets at most"); return -1; }
    sprintf(msg, "%ld %s from %ld rows", made, sp->lines ? (made == 1 ? "line" : "lines") : (made == 1 ? "plane" : "planes"), total);
    if (empty) sprintf(msg + strlen(msg), "; %ld without alpha/beta", empty);
    if (nogamma) sprintf(msg + strlen(msg), "; %ld without gamma", nogamma);
    if (nohole) sprintf(msg + strlen(msg), "; %ld without the hole's direction", nohole);
    if (range) sprintf(msg + strlen(msg), "; %ld out of range", range);
    if (sp->src == OC_COLS && neg > pos) strcat(msg, " (hole dips read as down negative)");
    return made;
}
