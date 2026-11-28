/*
 * DATA.C -- the measurements: reading (wuffle's CSVs, plain pairs), saving
 * (wuffle's own field-log columns, so a file edited here opens there), the
 * rows the table edits, and the set the statistics are of.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "data.h"

row  *rows = 0;
long  nrows = 0, nplanes = 0, nlines = 0, skipped = 0;
static long cap = 0;
int   akind = 0;
dvec *dv = 0;
long  n = 0;
char  fname[80] = "";
int   changed = 0;

st_eigen E;
s32  K, rbar;
int  Kinf;
dvec mean;
long counts[G * G];
int  dirty = 1, cdirty = 1;
int  cnt_method = 0, cnt_proj = 0;               /* what the counts were last computed for */

void analyse(void)
{
    s32 T[6];
    if (!dirty) return;
    dirty = 0;
    if (n < 2) return;
    st_tensor(dv, n, T);
    st_eigen3(T, &E);
    K = st_woodcock(&E, &Kinf);
    st_mean(dv, n, &mean, &rbar);
}

void data_count(int method, int pj, void (*progress)(void *ctx, int done, int of), void *ctx)
{
    s32 cosc;
    int j;
    cosc = method == 1 ? st_kamb_cos(n) : st_percent_cos(1L << 16);
    for (j = 0; j < G; j++) {
        st_counts_row(dv, n, pj, G, cosc, j, counts + (long)j * G);
        if (progress && (j & 3) == 3) progress(ctx, j + 1, G);
    }
    cdirty = 0; cnt_method = method; cnt_proj = pj;
}

/* ---- numbers without floating point ---- */
void fdeg(char *s, s32 q16, int width)
{
    long v = (long)((q16 + 32768L) >> 16);
    sprintf(s, "%0*ld", width, ((v % 360) + 360) % 360);
}
void fdec(char *s, s32 v, int shift, int dec)
{
    s32 scale = 1, whole, frac;
    int i, neg = v < 0;
    u32 a = neg ? (u32)0 - (u32)v : (u32)v;
    for (i = 0; i < dec; i++) scale *= 10;
    whole = (s32)(a >> shift);
    frac = (mulsh((s32)(a & ((1UL << shift) - 1)), 2 * scale, shift) + 1) / 2;
    if (frac >= scale) { whole++; frac -= scale; }
    sprintf(s, "%s%ld.%0*ld", neg ? "-" : "", (long)whole, dec, (long)frac);
}
void fval(char *s, s32 q16)
{
    int k;
    fdec(s, q16, 16, 3);
    k = (int)strlen(s);
    while (k > 0 && s[k - 1] == '0') s[--k] = 0;
    if (k > 0 && s[k - 1] == '.') s[--k] = 0;
}
void fatt(char *s, const dvec *v, int plane)
{
    s32 x, y;
    char t1[8], t2[8];
    if (plane) st_to_plane(v, &x, &y); else st_to_line(v, &x, &y);
    fdeg(t1, x, 3); fdeg(t2, y, 2);
    sprintf(s, "%s/%s", t1, t2);
}
int lower_eq(const char *a, const char *b)
{
    while (*a && *b) { char x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; a++; b++; }
    return !*a && !*b;
}

/* ---- rows ---- */
int data_valid(const row *w) { return w->a1 != NOVAL && w->a2 != NOVAL; }

void data_take(data_state *s)
{
    s->rows = rows; s->nrows = nrows; s->cap = cap; s->nplanes = nplanes; s->nlines = nlines; s->skipped = skipped;
    s->akind = akind; s->changed = changed;
    memcpy(s->fname, fname, sizeof s->fname);
    rows = 0; nrows = cap = nplanes = nlines = skipped = 0; changed = 0; fname[0] = 0;
    data_refresh();
}
void data_give(const data_state *s)
{
    rows = s->rows; nrows = s->nrows; cap = s->cap; skipped = s->skipped;
    akind = s->akind; changed = s->changed;
    memcpy(fname, s->fname, sizeof fname);
    data_refresh();                                      /* (the analysed set, nplanes/nlines; dirty, cdirty set) */
    if (s->counts && s->cvalid) { memcpy(counts, s->counts, sizeof counts); cdirty = 0; cnt_method = s->cmethod; cnt_proj = s->cproj; }
}
void data_keep_counts(data_state *s, int method, int pj)
{
    if (!s->counts) s->counts = (long *)malloc(sizeof counts);
    if (!s->counts) return;
    memcpy(s->counts, counts, sizeof counts);
    s->cmethod = method; s->cproj = pj; s->cvalid = 1;
}

static int grow(long want)
{
    row *r;
    if (want <= cap) return 1;
    r = (row *)realloc(rows, (size_t)(want + want / 2 + 64) * sizeof *rows);
    if (!r) return 0;
    rows = r; cap = want + want / 2 + 64;
    return 1;
}
void data_set(long r, s32 a1, s32 a2)
{
    row *w = &rows[r];
    w->a1 = a1 == NOVAL ? NOVAL : deg_norm(a1);
    w->a2 = a2;
    if (data_valid(w)) { if (w->kind) st_line(w->a1, w->a2, &w->d); else st_pole(w->a1, w->a2, &w->d); }
}
long data_insert(long at, int kind)
{
    long r = at + 1;
    if (!grow(nrows + 1)) return -1;
    memmove(rows + r + 1, rows + r, (size_t)(nrows - r) * sizeof *rows);
    nrows++;
    rows[r].kind = (char)kind; rows[r].a1 = rows[r].a2 = NOVAL; rows[r].label[0] = 0;
    changed = 1;
    return r;
}
void data_delete(long r)
{
    if (r < 0 || r >= nrows) return;
    memmove(rows + r, rows + r + 1, (size_t)(nrows - r - 1) * sizeof *rows);
    nrows--;
    changed = 1;
}
void data_new(void) { nrows = 0; fname[0] = 0; changed = 0; skipped = 0; data_refresh(); }

/* the analysed set: the valid rows of akind, their directions side by side */
void data_refresh(void)
{
    long i;
    dvec *d;
    nplanes = nlines = 0;
    for (i = 0; i < nrows; i++) if (data_valid(&rows[i])) { if (rows[i].kind) nlines++; else nplanes++; }
    if (akind == 0 && !nplanes && nlines) akind = 1;
    if (akind == 1 && !nlines && nplanes) akind = 0;
    d = (dvec *)realloc(dv, (size_t)(akind ? nlines : nplanes) * sizeof *dv + sizeof *dv);
    if (!d) { n = 0; return; }
    dv = d; n = 0;
    for (i = 0; i < nrows; i++) if (data_valid(&rows[i]) && rows[i].kind == akind) dv[n++] = rows[i].d;
    dirty = cdirty = 1;
}

/* ---- reading ---- */
static int is_end(int c) { return c == 0 || c == '\r' || c == '\n'; }
/* the fields of a line: if it has commas, semicolons or tabs, only those separate (a header's "dip direction"
   keeps its space); else blanks and / do ("045 30", "045/30") */
static int split(char *line, char **f, int max)
{
    int k = 0, csv = strpbrk(line, ",;\t") != 0;
    char *p = line, *e;
    while (*p && k < max) {
        while (*p == ' ' || (!csv && (*p == '/' || *p == '\t'))) p++;
        if (is_end(*p) || (*p == '#' && !csv)) break;
        f[k++] = p;
        while (!is_end(*p) && (csv ? (*p != ',' && *p != ';' && *p != '\t') : (*p != ' ' && *p != '/' && *p != '\t'))) p++;
        for (e = p; e > f[k - 1] && e[-1] == ' '; e--) ;
        if (is_end(*p)) { *e = 0; break; }
        p++;
        *e = 0;
    }
    return k;
}
static int has_letter(const char *s) { for (; *s; s++) if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')) return 1; return 0; }
static int is_any(const char *s, const char *const *names) { for (; *names; names++) if (lower_eq(s, *names)) return 1; return 0; }

int data_load(const char *path, int want, char *m)
{
    static const char *const DD[] = { "dip direction", "dipdir", "dip_dir", "dd", "dip dir", "dip_dir_or_trend", "azimuth", 0 };
    static const char *const DIP[] = { "dip", "dip_or_plunge", 0 };
    static const char *const LB[] = { "label", "name", "id", "station", "note", "comment", 0 };
    FILE *f = fopen(path, "r");
    char line[512], *fld[24];
    int c1 = 0, c2 = 1, ct = -1, cl = -1, nf, k, hdr = 0, deflt = want < 0 ? -1 : want, rhr = 0, kd;
    long skip = 0;
    s32 x, y;
    if (!f) { sprintf(m, "can't open %s", path); return 0; }
    nrows = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        if (!hdr && has_letter(line) && !(line[0] >= '0' && line[0] <= '9')) {      /* a header: which columns */
            nf = split(line, fld, 24);
            for (k = 0; k < nf; k++) {
                if (lower_eq(fld[k], "type") || lower_eq(fld[k], "kind")) ct = k;
                else if (is_any(fld[k], DD)) { c1 = k; if (deflt < 0) deflt = 0; }
                else if (lower_eq(fld[k], "strike")) { if (deflt < 0 || c1 == 0) { c1 = k; rhr = 1; deflt = 0; } }
                else if (lower_eq(fld[k], "trend")) { c1 = k; if (deflt < 0) deflt = 1; }
                else if (is_any(fld[k], DIP)) c2 = k;
                else if (lower_eq(fld[k], "plunge")) { c2 = k; if (deflt < 0) deflt = 1; }
                else if (cl < 0 && is_any(fld[k], LB)) cl = k;
            }
            hdr = 1;
            continue;
        }
        hdr = 1;
        nf = split(line, fld, 24);
        if (!nf) continue;
        if (nf <= c1 || nf <= c2) { skip++; continue; }
        kd = deflt < 0 ? 0 : deflt;
        if (ct >= 0 && nf > ct) kd = (lower_eq(fld[ct], "line") || lower_eq(fld[ct], "l") || lower_eq(fld[ct], "lineation")) ? 1 : 0;
        if (!st_parse_deg(fld[c1], &x) || !st_parse_deg(fld[c2], &y) || y < 0 || y > (90L << 16)) { skip++; continue; }
        if (rhr && kd == 0) x += 90L << 16;
        if (!grow(nrows + 1)) { fclose(f); sprintf(m, "out of memory at %ld rows", nrows); return 0; }
        rows[nrows].kind = (char)kd;
        rows[nrows].label[0] = 0;
        if (cl >= 0 && nf > cl) { strncpy(rows[nrows].label, fld[cl], LBL - 1); rows[nrows].label[LBL - 1] = 0; }
        data_set(nrows, x, y);
        nrows++;
    }
    fclose(f);
    strncpy(fname, path, sizeof fname - 1); fname[sizeof fname - 1] = 0;
    skipped = skip; changed = 0;
    akind = 0;
    data_refresh();
    if (nplanes < nlines) { akind = 1; data_refresh(); }
    sprintf(m, "%s: %ld plane%s, %ld line%s%s", path, nplanes, nplanes == 1 ? "" : "s", nlines, nlines == 1 ? "" : "s", skip ? " (rows skipped)" : "");
    return 1;
}

/* ---- saving: wuffle's field-log columns, so a file edited here opens in wuffle ---- */
int data_save(const char *path, char *m)
{
    FILE *f = fopen(path, "w");
    long i, w = 0;
    char v1[16], v2[16];
    if (!f) { sprintf(m, "can't write %s", path); return 0; }
    fprintf(f, "type,dip_dir_or_trend,dip_or_plunge,label\n");
    for (i = 0; i < nrows; i++) {
        if (!data_valid(&rows[i])) continue;
        fval(v1, rows[i].a1); fval(v2, rows[i].a2);
        fprintf(f, "%s,%s,%s,%s\n", rows[i].kind ? "line" : "plane", v1, v2, rows[i].label);
        w++;
    }
    if (ferror(f)) { fclose(f); sprintf(m, "couldn't write %s", path); return 0; }
    fclose(f);
    strncpy(fname, path, sizeof fname - 1); fname[sizeof fname - 1] = 0;
    changed = 0;
    sprintf(m, "saved %s: %ld rows", path, w);
    return 1;
}
