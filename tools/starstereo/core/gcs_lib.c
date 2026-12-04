/* GCS_LIB.C -- GCS 1's library (GCS.H, section 7 of the spec): numbers, text, lists, the geometry of planes and lines,
   files, random numbers by PCG32 -- and the help for all of it, one table (the console's `help NAME`, Appendix B).
   A function never changes its arguments: append(xs, 5) gives a new list (the statement `append xs, 5` changes xs). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gcsi.h"
#include "fileio.h"

int ss_has(const char *name);

/* ---- the help: every function, its signature, what it does, an example that runs ---- */
const ghelp gcs_helps[] = {
    { "abs", "abs(x)", "x without its sign (a list: each)", "abs(-2.5)  -> 2.5" },
    { "sqrt", "sqrt(x)", "the square root, correctly rounded", "sqrt(2)  -> 1.414213562" },
    { "exp", "exp(x)", "e to the x", "exp(1)  -> 2.718281828" },
    { "ln", "ln(x)", "the natural logarithm (x above 0)", "ln(10)  -> 2.302585093" },
    { "log10", "log10(x)", "the logarithm to base 10", "log10(1000)  -> 3" },
    { "round", "round(x[, n])", "to n decimals (0 if left out), half to even; n below 0 to tens, hundreds; a plane or a line: both its angles; a list: each", "round(2.675, 2)  -> 2.68" },
    { "floor", "floor(x)", "the whole number at or below x", "floor(-2.5)  -> -3" },
    { "ceil", "ceil(x)", "the whole number at or above x", "ceil(-2.5)  -> -2" },
    { "min", "min(list) | min(a, b, ...)", "the least", "min([3, 1, 2])  -> 1" },
    { "max", "max(list) | max(a, b, ...)", "the greatest", "max(3, 7)  -> 7" },
    { "sum", "sum(list)", "the numbers added (0 for an empty list)", "sum([0.1, 0.2])  -> 0.3" },
    { "mean", "mean(list)", "their mean", "mean(t.dip)" },
    { "median", "median(list)", "the middle one (the mean of the two middle ones)", "median([1, 5, 2])  -> 2" },
    { "sd", "sd(list)", "the standard deviation (n - 1)", "sd([2, 4, 4, 4, 5, 5, 7, 9])  -> 2.138089935" },
    { "sin", "sin(x)", "the sine of x degrees (cos, tan the same)", "sin(30)  -> 0.5" },
    { "cos", "cos(x)", "the cosine of x degrees", "cos(60)  -> 0.5" },
    { "tan", "tan(x)", "the tangent of x degrees", "tan(45)  -> 1" },
    { "asin", "asin(x)", "the angle, in degrees, whose sine is x (acos the same)", "asin(0.5)  -> 30" },
    { "acos", "acos(x)", "the angle, in degrees, whose cosine is x", "acos(0)  -> 90" },
    { "atan2", "atan2(y, x)", "the angle of the point (x, y), in degrees, -180 to 180", "atan2(1, 1)  -> 45" },
    { "random", "random()", "a number from 0 up to 1 (PCG32: `seed n` makes the same ones every time)", "random()" },
    { "random.fisher", "random.fisher(mean, kappa)", "a plane or line drawn at random from Fisher's distribution about mean (a plane: about its pole)", "random.fisher(plane\"120/50\", 30)" },
    { "random.int", "random.int(n) | random.int(a, b)", "a whole number at random: 0 to n - 1, or a to b", "random.int(1, 6)" },
    { "random.choice", "random.choice(list)", "an item of the list at random (a bootstrap: n of them, each put back)", "random.choice(ps)" },
    { "random.direction", "random.direction()", "an axis uniform over the sphere, as a line (plane_of it for a plane): no preferred direction", "plane_of(random.direction())" },
    { "random.normal", "random.normal([mean[, sd]])", "a number from the normal distribution (0 and 1 if left out): Box & Muller", "random.normal(0, 2)" },
    { "seed", "seed n", "a statement: random() starts over from n (a script starts from seed 0)", "seed 1993" },
    { "len", "len(x)", "a text's characters, a list's items, a table's rows, a record's fields", "len(\"Lodz\")  -> 4" },
    { "upper", "upper(text)", "in capitals (lower: in small letters)", "upper(\"n30e\")  -> \"N30E\"" },
    { "lower", "lower(text)", "in small letters", "lower(\"SE\")  -> \"se\"" },
    { "trim", "trim(text)", "without spaces at either end", "trim(\"  J1 \")  -> \"J1\"" },
    { "left", "left(text, n)", "its first n characters (right: its last)", "left(\"joint\", 2)  -> \"jo\"" },
    { "right", "right(text, n)", "its last n characters", "right(\"J12\", 2)  -> \"12\"" },
    { "mid", "mid(text, start, n)", "n characters from start (0 the first)", "mid(\"station 4\", 8, 1)  -> \"4\"" },
    { "find", "find(text, part)", "where part starts (0 the first character), -1 if it isn't there", "find(\"fault 3\", \"3\")  -> 6" },
    { "replace", "replace(text, old, new)", "every old made new", "replace(\"a-b-c\", \"-\", \"/\")  -> \"a/b/c\"" },
    { "split", "split(text[, sep])", "the pieces between each sep (left out: between runs of spaces)", "split(\"a;b\", \";\")  -> [\"a\", \"b\"]" },
    { "join", "join(list, sep)", "the items as text, sep between", "join([1, 2], \", \")  -> \"1, 2\"" },
    { "lines", "lines(text)", "its lines, as a list (at any line end: CR LF, LF or CR)", "for each l in lines(file.read(\"notes.txt\"))" },
    { "newline", "newline", "a line's end, as text (CR LF): \"a\" & newline & \"b\" is two lines", "file.write(\"x.txt\", \"one\" & newline & \"two\")" },
    { "fmt", "fmt(x, n)", "x with exactly n decimals, as text; a plane or a line: both its angles (fmt(p, 0): 120/35); a list: each", "fmt(2.5, 2)  -> \"2.50\"" },
    { "num", "num(text)", "the number written in it (nan if it isn't one: a missing number)", "num(\"35.5\")  -> 35.5" },
    { "text", "text(x)", "x as text, exactly (a number: the shortest form that reads back)", "text(0.1 + 0.2)  -> \"0.3\"" },
    { "append", "append(list, x)", "a new list, x at the end. As a statement, append xs, x changes xs itself", "append xs, 5" },
    { "insert", "insert(list, i, x)", "a new list, x before item i (insert xs, i, x: xs itself)", "insert([1, 3], 1, 2)  -> [1, 2, 3]" },
    { "remove", "remove(list, i)", "a new list without item i (remove xs, i: xs itself)", "remove([1, 2, 3], 0)  -> [2, 3]" },
    { "sort", "sort(list[, field])", "in order, stable: numbers, or texts in the written-down order (Appendix B); records by a field", "sort(sets(), \"kappa\")" },
    { "reverse", "reverse(list)", "last first", "reverse([1, 2])  -> [2, 1]" },
    { "unique", "unique(list)", "each item once, in the order first met", "unique([1, 1, 2])  -> [1, 2]" },
    { "count", "count(list) | count(list, x)", "how many items have a value (not nan or \"\"); how many are x", "count(t.depth)" },
    { "isnan", "isnan(x)", "true if x is nan: not a number, or a number missing", "isnan(0 / 0)  -> true" },
    { "isinf", "isinf(x)", "true if x is inf or -inf", "isinf(1 / 0)  -> true" },
    { "isfinite", "isfinite(x)", "true if x is a number, not inf or nan", "isfinite(35)  -> true" },
    { "ismissing", "ismissing(x)", "true if x has no value: nan, or the empty text \"\"", "ismissing(r.depth)" },
    { "nanmin", "nanmin(list)", "the least, its nans left out (nanmax: the greatest)", "nanmin([3, nan, 1])  -> 1" },
    { "nanmax", "nanmax(list)", "the greatest, its nans left out", "nanmax([3, nan, 1])  -> 3" },
    { "nansum", "nansum(list)", "the sum, its nans left out (0 if none is left)", "nansum([1, nan, 2])  -> 3" },
    { "nanmean", "nanmean(list)", "the mean, its nans left out", "nanmean([1, nan, 2])  -> 1.5" },
    { "nanmedian", "nanmedian(list)", "the median, its nans left out", "nanmedian([5, nan, 1, 3])  -> 3" },
    { "nansd", "nansd(list)", "the standard deviation (n - 1), its nans left out", "nansd([2, nan, 4, 4, 4, 5, 5, 7, 9])" },
    { "flags", "flags() | flags(\"clear\")", "how many results so far were nan, divisions by zero, too large: {invalid, divzero, overflow}", "flags().invalid" },
    { "plane", "plane(dd, dip)", "a plane from two numbers (plane\"120/35\" writes one)", "plane(120, 35)" },
    { "line", "line(plunge, trend)", "a line from two numbers (line\"35->120\" writes one)", "line(35, 120)" },
    { "angle", "angle(a, b)", "the angle between two planes, two lines, or a line and a plane (0 to 90)", "angle(plane\"120/35\", plane\"300/40\")" },
    { "pole", "pole(plane)", "the plane's pole, a line", "pole(plane\"120/35\")  -> 55->300" },
    { "plane_of", "plane_of(line)", "the plane whose pole the line is", "plane_of(line\"55->300\")  -> 120/35" },
    { "meet", "meet(p1, p2)", "the line where two planes meet", "meet(plane\"045/30\", plane\"120/60\")" },
    { "plane_through", "plane_through(l1, l2)", "the plane that holds two lines", "plane_through(line\"10->090\", line\"20->180\")" },
    { "rake", "rake(plane, line)", "the line's rake in the plane, from the strike (right-hand rule) toward the dip, 0 to 180", "rake(plane\"090/40\", line\"40->090\")  -> 90" },
    { "apparent", "apparent(plane, azimuth)", "the plane's line in a vertical section of that azimuth (its plunge the apparent dip)", "apparent(plane\"090/40\", 45)" },
    { "rotate", "rotate(x, axis, angle)", "a plane or line turned about an axis (a line), right-handed", "rotate(plane\"090/30\", line\"0->000\", 30)" },
    { "dd", "dd(plane)", "the dip direction (dip: the dip)", "dd(plane\"120/35\")  -> 120" },
    { "dip", "dip(plane)", "the dip", "dip(plane\"120/35\")  -> 35" },
    { "trend", "trend(line)", "the trend (plunge: the plunge)", "trend(line\"35->120\")  -> 120" },
    { "plunge", "plunge(line)", "the plunge", "plunge(line\"35->120\")  -> 35" },
    { "strike", "strike(plane)", "the strike and dip by the right-hand rule, as text", "strike(plane\"120/35\")  -> \"030/35\"" },
    { "quadrant", "quadrant(x)", "a plane or line in quadrant bearings, as text", "quadrant(plane\"120/35\")  -> \"N30E 35SE\"" },
    { "csv.read", "csv.read(path[, encoding])", "a table from a CSV file: the header's names, a number where a cell is one (; separators: decimal commas)", "t = csv.read(\"joints.csv\")" },
    { "csv.write", "csv.write(path, table[, excel = true])", "a table (or a list of records) to a CSV file; excel = true writes ; and decimal commas", "csv.write(\"out.csv\", t)" },
    { "file.read", "file.read(path)", "a file's text", "s = file.read(\"notes.txt\")" },
    { "file.write", "file.write(path, text | list)", "text into a file (made, or written over); a list: its items, a line each", "file.write(\"x.txt\", [\"one\", \"two\"])" },
    { "file.exists", "file.exists(path)", "is there such a file?", "if file.exists(\"x.csv\") then ..." },
    { "stats", "stats()", "the active layer's statistics: s1 s2 s3 (value, axis), k, shape (uniform where Bingham's test can't rule it out), mean, r; uniform: s, p, rejected", "stats().uniform.p" },
    { "fisher", "fisher()", "Fisher's: n, mean, r, kappa, a95, t63", "fisher().kappa" },
    { "kent", "kent()", "Kent's (FB5): mean, major, minor, kappa, beta, e2, e3", "kent().beta" },
    { "bingham", "bingham()", "Bingham's: k2, k3, axes e1 e2 e3, values s1 s2 s3", "bingham().k3" },
    { "sets", "sets()", "the sets found last (sets auto): number, pole, count, kappa, share", "for each s in sets()" },
    { "kinematic", "kinematic(face, phi[, limits[, tlimits]])", "a slope's analysis, counted: planar, topple, wedge (and their percentages), planes, pairs; limits 20, toppling's 30", "kinematic(plane\"135/60\", 30, 20).planar" },
    { "rose", "rose(width)", "the active layer's strikes in bins of width: from, to, count", "rose(10)" },
    { "stress", "stress()", "the stress held (stress, on faults): s1 s2 s3 (lines), phi, misfit", "stress().phi" },
    { "layers", "layers", "the layers: name, planes, lines, shown", "for each L in layers" },
    { "new_layer", "new_layer(name, list)", "a layer of a list of planes and lines -- or of records {attitude, label, columns...}, or a table (rows()) -- on top and active (no file): its record", "new_layer(\"drawn\", ps)" },
    { "rows", "rows()", "the active layer's data as a table: kind, dipdir, dip, label, and its own columns", "t = rows()" },
    { "figures", "figures()", "the figures, numbered: number, name", "figures()" },
    { 0, 0, 0, 0 }
};
int gcs_help(const char *name, char *out, int size)
{
    int i;
    for (i = 0; gcs_helps[i].name; i++)
        if (name_eq(gcs_helps[i].name, name)) {
            char t[600];
            sprintf(t, "%s\n  %s\n  %s", gcs_helps[i].sig, gcs_helps[i].what, gcs_helps[i].example);
            strncpy(out, t, (size_t)size - 1); out[size - 1] = 0;
            return 1;
        }
    return 0;
}
void gcs_help_all(void (*each)(const char *, const char *, const char *, const char *))
{
    int i;
    for (i = 0; gcs_helps[i].name; i++) each(gcs_helps[i].name, gcs_helps[i].sig, gcs_helps[i].what, gcs_helps[i].example);
}
char *gcs_help_text(void)
{
    size_t k = 1;
    int i;
    char *t, *o;
    for (i = 0; gcs_helps[i].name; i++) k += strlen(gcs_helps[i].sig) + strlen(gcs_helps[i].what) + strlen(gcs_helps[i].example) + 12;
    if (!(t = o = (char *)malloc(k))) return 0;
    for (i = 0; gcs_helps[i].name; i++) o += sprintf(o, "%s\n  %s\n  %s\n", gcs_helps[i].sig, gcs_helps[i].what, gcs_helps[i].example);
    *o = 0;
    return t;
}

/* ---- PCG32 (O'Neill 2014): 64-bit state, here in two 32-bit halves (C89 has no 64-bit type) ---- */
typedef struct { u32 hi, lo; } u64;
static u64 st, inc;
static u64 mul64(u64 a, u64 b)                    /* a * b mod 2^64, by 16-bit pieces */
{
    u32 x[4], y[4], r[5] = { 0, 0, 0, 0, 0 };
    int i, j, k;
    u64 o;
    x[0] = a.lo & 0xFFFF; x[1] = a.lo >> 16; x[2] = a.hi & 0xFFFF; x[3] = a.hi >> 16;
    y[0] = b.lo & 0xFFFF; y[1] = b.lo >> 16; y[2] = b.hi & 0xFFFF; y[3] = b.hi >> 16;
    for (i = 0; i < 4; i++) for (j = 0; i + j < 4; j++) { u32 p = x[i] * y[j]; r[i + j] += p & 0xFFFF; r[i + j + 1] += p >> 16; }
    for (k = 0; k < 4; k++) { r[k + 1] += r[k] >> 16; r[k] &= 0xFFFF; }
    o.lo = r[0] | (r[1] << 16); o.hi = r[2] | (r[3] << 16);
    return o;
}
static u64 add64(u64 a, u64 b) { u64 o; o.lo = a.lo + b.lo; o.hi = a.hi + b.hi + (o.lo < a.lo); return o; }
static u32 pcg_next(void)
{
    static const u64 M = { 0x5851F42DUL, 0x4C957F2DUL };
    u64 old = st;
    u32 xs, rot, sh_lo, sh_hi;
    st = add64(mul64(old, M), inc);
    /* ((old >> 18) ^ old) >> 27, its low 32 bits */
    sh_lo = (old.lo >> 18) | (old.hi << 14); sh_hi = old.hi >> 18;
    sh_lo ^= old.lo; sh_hi ^= old.hi;
    xs = (sh_lo >> 27) | (sh_hi << 5);
    rot = old.hi >> 27;
    return (xs >> rot) | (xs << ((32 - rot) & 31));
}
void lib_seed(unsigned long n)                    /* pcg32_srandom(n, 54) */
{
    u64 s;
    st.hi = st.lo = 0;
    inc.hi = 0; inc.lo = 54UL * 2 + 1;
    pcg_next();
    s.hi = 0; s.lo = (u32)n;
    st = add64(st, s);
    pcg_next();
}

/* ---- helpers ---- */
static void nargs(const gnode *at, const char *name, int n, int lo, int hi)
{
    char sig[80];
    int i;
    if (n >= lo && n <= hi) return;
    strcpy(sig, name);
    for (i = 0; gcs_helps[i].name; i++) if (name_eq(gcs_helps[i].name, name)) { strcpy(sig, gcs_helps[i].sig); break; }
    gx_error(at, "%s takes %s%d value%s, not %d: %s", name, lo == hi ? "" : n < lo ? "at least " : "at most ", n < lo ? lo : hi, (n < lo ? lo : hi) == 1 ? "" : "s", n, sig);
}
static const dec *num_of(const gnode *at, const gval *v, const char *fn)
{
    if (v->t != T_NUM) { char t[80]; sprintf(t, "%s takes a number (or a list of them)", fn); gx_need(at, v, T_NUM, t); }
    return &v->u.n;
}
static void ck(const gnode *at, int s, const char *fn)
{
    char w[80];
    if (s == DEC_OK) return;
    if (s == DEC_DOMAIN) sprintf(w, "%.40s", fn);
    else if (s == DEC_DIVZERO) sprintf(w, "%.40s: division by zero", fn);
    else sprintf(w, "%.40s: a number past 9.999999999999999e384", fn);
    gx_dec(at, s, w);                              /* (a flag, the value the standard's: or, strict, an error) */
}
static int is_nan_v(const gval *v) { return v->t == T_NUM && dec_isnan(&v->u.n); }
static int missing_v(const gval *v) { return is_nan_v(v) || (v->t == T_TEXT && !gv_len(v)); }
static gval num(const dec *d) { return gv_num(d); }
static gval mkint(long n) { return gv_int(n); }
static gval mktext(const char *s, long n) { return gv_text(s, n); }
static const char *text_of(const gnode *at, const gval *v, const char *fn) { if (v->t != T_TEXT) { char t[80]; sprintf(t, "%s takes a text", fn); gx_need(at, v, T_TEXT, t); } return gv_s(v); }
static glist *list_of(const gnode *at, const gval *v, const char *fn) { if (v->t != T_LIST) { char t[80]; sprintf(t, "%s takes a list", fn); gx_need(at, v, T_LIST, t); } return (glist *)v->u.o; }

/* ---- numbers, one at a time or a list's each ---- */
typedef int (*dfun)(const dec *, dec *);
static gval map1(const gnode *at, const char *fn, dfun f, const gval *v)
{
    if (v->t == T_LIST) {
        glist *l = (glist *)v->u.o, *r = gl_new(l->n);
        long i;
        for (i = 0; i < l->n; i++) { dec d; ck(at, f(num_of(at, &l->v[i], fn), &d), fn); gl_push(r, num(&d)); }
        return gv_list(r);
    }
    {   dec d; ck(at, f(num_of(at, v, fn), &d), fn); return num(&d); }
}
static int f_abs(const dec *a, dec *r) { dec_abs(a, r); return DEC_OK; }
static dec D(long n) { dec d; dec_int(&d, n); return d; }
/* round and fmt: a number, or a plane or a line (both its angles); a list, item by item (a list in it too) */
typedef gval (*onefun)(const gnode *at, const gval *v, int d);
static const dec *num_or_att(const gnode *at, const gval *v, const char *fn)
{
    if (v->t != T_NUM) { char t[80]; sprintf(t, "%s takes a number, a plane or a line (or a list of them)", fn); gx_need(at, v, T_NUM, t); }
    return &v->u.n;
}
static gval each(const gnode *at, const gval *v, onefun f, int d)
{
    if (v->t == T_LIST) {
        glist *l = (glist *)v->u.o, *r = gl_new(l->n);
        long i;
        for (i = 0; i < l->n; i++) gl_push(r, each(at, &l->v[i], f, d));
        return gv_list(r);
    }
    return f(at, v, d);
}
static gval round_one(const gnode *at, const gval *v, int d)
{
    dec x, y;
    if (v->t == T_PLANE || v->t == T_LINE) {    /* (an azimuth of 359.96 to one decimal: 000.0, not 360) */
        ck(at, dec_round(&v->u.att.a1, d, &x), "round"); ck(at, dec_round(&v->u.att.a2, d, &y), "round");
        return gv_att(v->t == T_LINE, &x, &y);
    }
    ck(at, dec_round(num_or_att(at, v, "round"), d, &x), "round");
    return num(&x);
}
static gval fmt_one(const gnode *at, const gval *v, int d)
{
    char t[480];
    if (v->t == T_PLANE || v->t == T_LINE) {    /* an attitude: both its angles to d decimals, 120/35 or 35->120 */
        dec az, an, k360 = D(360);
        char sa[DEC_TEXT + 4], sb[DEC_TEXT], *o = sa;
        int ip;
        dec_round(&v->u.att.a1, d, &az); dec_round(&v->u.att.a2, d, &an);
        if (dec_cmp(&az, &k360) >= 0) dec_sub(&az, &k360, &az);   /* (359.6 to no decimals: 000, not 360) */
        dec_fmt(&an, d, sb, sizeof sb); dec_fmt(&az, d, t, sizeof sa - 4);
        ip = (int)strcspn(t, ".");
        while (ip++ < 3) *o++ = '0';                /* (the azimuth in three figures: 045) */
        strcpy(o, t);
        if (v->t == T_PLANE) sprintf(t, "%s/%s", sa, sb); else sprintf(t, "%s->%s", sb, sa);
        return mktext(t, -1);
    }
    if (!dec_fmt(num_or_att(at, v, "fmt"), d, t, sizeof t)) gx_error(at, "fmt: too long to write out (try text(x))");
    return mktext(t, -1);
}
static int cmp_items(const gnode *at, const gval *a, const gval *b)
{
    if (a->t == T_NUM && b->t == T_NUM) return dec_cmp(&a->u.n, &b->u.n);
    if (a->t == T_TEXT && b->t == T_TEXT) return tx_order(a, b);
    gx_error(at, "these can't be put in order: %s and %s (numbers with numbers, texts with texts)", gv_type(a), gv_type(b));
    return 0;
}
/* a stable merge sort of a list's items (by a record's field, when key) */
static const gnode *SAT; static const char *SKEY;
static const gval *keyof(const gval *v)
{
    gval *f;
    if (!SKEY) return v;
    if (v->t != T_REC) gx_error(SAT, "sort by \"%s\": a list of records, and this item is %s", SKEY, gv_type(v));
    if (!(f = gr_get((grec *)v->u.o, SKEY))) gx_error(SAT, "sort by \"%s\": a record has no such field", SKEY);
    return f;
}
static void msort(gval *a, gval *tmp, long n)
{
    long m = n / 2, i = 0, j = m, k = 0;
    if (n < 2) return;
    msort(a, tmp, m); msort(a + m, tmp, n - m);
    while (i < m && j < n) tmp[k++] = cmp_items(SAT, keyof(&a[j]), keyof(&a[i])) < 0 ? a[j++] : a[i++];
    while (i < m) tmp[k++] = a[i++];
    while (j < n) tmp[k++] = a[j++];
    memcpy(a, tmp, (size_t)n * sizeof(gval));
}
static gval sorted(const gnode *at, const gval *v, const char *key)
{
    glist *l = list_of(at, v, "sort"), *r = gl_new(l->n);
    gval *tmp;
    long i;
    for (i = 0; i < l->n; i++) { gv_ref(&l->v[i]); gl_push(r, l->v[i]); }
    tmp = (gval *)malloc((size_t)(r->n ? r->n : 1) * sizeof(gval));
    SAT = at; SKEY = key;
    msort(r->v, tmp, r->n);
    free(tmp);
    return gv_list(r);
}
static void sum_of(const gnode *at, glist *l, dec *s, const char *fn)
{
    long i;
    *s = D(0);
    for (i = 0; i < l->n; i++) ck(at, dec_add(s, num_of(at, &l->v[i], fn), s), fn);
}

/* ---- the geometry: directions as three decimals (x east, y north, z up, as GEOM.H); angles to 1e-10 degree ---- */
typedef struct { dec x, y, z; } dv3;
static void dsin(const dec *a, dec *r) { dec_sin(a, r); }
static void dcos(const dec *a, dec *r) { dec_cos(a, r); }
static void mul(const dec *a, const dec *b, dec *r) { dec_mul(a, b, r); }
static dv3 vline(const dec *trend, const dec *plunge)
{
    dv3 v;
    dec st_, ct, sp_, cp;
    dsin(trend, &st_); dcos(trend, &ct); dsin(plunge, &sp_); dcos(plunge, &cp);
    mul(&st_, &cp, &v.x); mul(&ct, &cp, &v.y); dec_neg(&sp_, &v.z);
    return v;
}
static dv3 vec_of(const gnode *at, const gval *g)  /* a line's direction; a plane's pole */
{
    if (g->t == T_LINE) return vline(&g->u.att.a1, &g->u.att.a2);
    if (g->t == T_PLANE) {
        dec t, p, k180 = D(180), k90 = D(90);
        dec_add(&g->u.att.a1, &k180, &t); dec_sub(&k90, &g->u.att.a2, &p);
        return vline(&t, &p);
    }
    gx_error(at, "a plane or a line is needed here, not %s", gv_type(g));
    {   dec z = D(0); return vline(&z, &z); }
}
static void r10(dec *d) { dec_round(d, 10, d); }
static gval line_of(const gnode *at, dv3 v, int asplane)   /* (lower hemisphere) */
{
    dec len, t, x2, y2, z2, one = D(1), m1 = D(-1), p, tr, k360 = D(360);
    mul(&v.x, &v.x, &x2); mul(&v.y, &v.y, &y2); mul(&v.z, &v.z, &z2);
    dec_add(&x2, &y2, &t); dec_add(&t, &z2, &t);
    if (dec_is_zero(&t)) gx_error(at, "no direction: the two are the same (or parallel)");
    dec_sqrt(&t, &len);
    dec_div(&v.x, &len, &v.x); dec_div(&v.y, &len, &v.y); dec_div(&v.z, &len, &v.z);
    if (dec_sign(&v.z) > 0) { dec_neg(&v.x, &v.x); dec_neg(&v.y, &v.y); dec_neg(&v.z, &v.z); }
    dec_neg(&v.z, &t);
    if (dec_cmp(&t, &one) > 0) t = one;
    if (dec_cmp(&t, &m1) < 0) t = m1;
    dec_asin(&t, &p);
    if (dec_is_zero(&v.x) && dec_is_zero(&v.y)) tr = D(0);
    else { dec_atan2(&v.x, &v.y, &tr); if (dec_sign(&tr) < 0) dec_add(&tr, &k360, &tr); }
    r10(&p); r10(&tr);
    if (!dec_cmp(&tr, &k360)) tr = D(0);
    if (asplane) {                                 /* the plane whose pole this is */
        dec dd, dp, k180 = D(180), k90 = D(90);
        dec_add(&tr, &k180, &dd); dec_sub(&k90, &p, &dp);
        if (dec_is_zero(&dp)) dd = D(0);           /* (a level plane: no dip direction, 000 by convention) */
        return gv_att(0, &dd, &dp);
    }
    return gv_att(1, &tr, &p);
}
static dv3 cross(dv3 a, dv3 b)
{
    dv3 c;
    dec t1, t2;
    mul(&a.y, &b.z, &t1); mul(&a.z, &b.y, &t2); dec_sub(&t1, &t2, &c.x);
    mul(&a.z, &b.x, &t1); mul(&a.x, &b.z, &t2); dec_sub(&t1, &t2, &c.y);
    mul(&a.x, &b.y, &t1); mul(&a.y, &b.x, &t2); dec_sub(&t1, &t2, &c.z);
    return c;
}
static void dot(dv3 a, dv3 b, dec *r)
{
    dec t;
    mul(&a.x, &b.x, r); mul(&a.y, &b.y, &t); dec_add(r, &t, r); mul(&a.z, &b.z, &t); dec_add(r, &t, r);
}
static int small_len(dv3 v)                        /* (two directions the same: their cross product nothing) */
{
    dec s, lim;
    int u;
    dot(v, v, &s); dec_parse("1e-24", &u, &lim);
    return dec_cmp(&s, &lim) < 0;
}
static const gval *need_att(const gnode *at, const gval *v, int t, const char *fn)
{
    if (v->t != t) { char m[80]; sprintf(m, "%s takes a %s", fn, t == T_LINE ? "line" : "plane"); gx_need(at, v, t, m); }
    return v;
}
static const char *quad(char *o, const dec *az)    /* N30E */
{
    dec a = *az, b, k90 = D(90), k180 = D(180), k270 = D(270), k360 = D(360);
    char t[DEC_TEXT];
    const char *ns, *ew;
    if (dec_cmp(&a, &k90) <= 0) { ns = "N"; ew = "E"; b = a; }
    else if (dec_cmp(&a, &k180) <= 0) { ns = "S"; ew = "E"; dec_sub(&k180, &a, &b); }
    else if (dec_cmp(&a, &k270) <= 0) { ns = "S"; ew = "W"; dec_sub(&a, &k180, &b); }
    else { ns = "N"; ew = "W"; dec_sub(&k360, &a, &b); }
    dec_print(&b, t);
    sprintf(o, "%s%s%s", ns, t, ew);
    return o;
}

/* ---- files: the box decides where (GCS_SS.C) ---- */
static void boxpath(const gnode *at, const gval *p, char *out, int size, const char *fn)
{
    text_of(at, p, fn);
    if (!gcs_box_path(gv_s(p), out, size)) gx_error(at, "\"%s\": a script reads and writes in its own folder (a path that came in as a parameter may go anywhere)", gv_s(p));
    strncpy(out, gv_s(p), (size_t)size - 1); out[size - 1] = 0;   /* (file_open maps it: the box, once) */
}
static char *slurp(const gnode *at, const char *path, const char *shown, long *len)
{
    FILE *f = file_open(path, "rb");
    char *t;
    if (!f) gx_error(at, "can't open \"%s\"", shown);
    fseek(f, 0, SEEK_END); *len = ftell(f); fseek(f, 0, SEEK_SET);
    if (!(t = (char *)malloc((size_t)*len + 1))) { fclose(f); gx_error(at, "out of memory"); }
    *len = (long)fread(t, 1, (size_t)*len, f); t[*len] = 0;
    fclose(f);
    return t;
}
static char *as_utf8(char *t, long *len, int enc)  /* enc: 0 by itself (UTF-8 if it is), 1 UTF-8, 2 Windows' 1252 */
{
    char *u, *s = t;
    if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) { memmove(s, s + 3, (size_t)(*len - 2)); *len -= 3; }
    if (enc == 1 || (enc == 0 && u8_valid(s, *len))) return t;
    u = cp1252_to_u8(s, *len, len);
    free(t);
    return u;
}
static gval csv_read(const gnode *at, gval *a, int n)
{
    char path[300], *t, *p;
    long len, nr = 0, cap = 64;
    int enc = 0, nc = 0, c, sepc = ',';
    gtable *tb;
    gval *cells = 0;
    const char *names[64];
    if (n > 1) {
        const char *e = text_of(at, &a[1], "csv.read");
        if (name_eq(e, "utf-8") || name_eq(e, "utf8")) enc = 1;
        else if (name_eq(e, "windows-1252") || name_eq(e, "1252") || name_eq(e, "latin1") || name_eq(e, "ansi")) enc = 2;
        else gx_error(at, "csv.read's encoding: \"utf-8\" or \"1252\" (left out: as the file is)");
    }
    boxpath(at, &a[0], path, sizeof path, "csv.read");
    t = as_utf8(slurp(at, path, gv_s(&a[0]), &len), &len, enc);
    {   /* the separator: the header's commonest of ; , tab (outside quotes) */
        int k[3] = { 0, 0, 0 }, q = 0;
        for (p = t; *p && *p != '\n' && *p != '\r'; p++) { if (*p == '"') q = !q; else if (!q) { if (*p == ';') k[0]++; else if (*p == ',') k[1]++; else if (*p == '\t') k[2]++; } }
        sepc = k[0] > k[1] && k[0] >= k[2] ? ';' : k[2] > k[1] ? '\t' : ',';
    }
    cells = (gval *)malloc(sizeof(gval) * (size_t)cap);
    p = t;
    for (;;) {                                     /* a record at a time (a quoted field may hold a line's end) */
        gval row[64];
        int k = 0;
        sbuf f;
        if (!*p) break;
        if (*p == '\n' || *p == '\r') { p++; continue; }
        f.s = 0; f.n = f.cap = 0;
        for (;;) {
            int quoted = 0;
            f.n = 0; sb_add(&f, "", 0);
            while (*p == ' ') p++;
            if (*p == '"') {
                quoted = 1; p++;
                while (*p && !(*p == '"' && p[1] != '"')) { if (*p == '"') p++; sb_add(&f, p, 1); p++; }
                if (*p == '"') p++;
                while (*p == ' ') p++;
            } else {
                while (*p && *p != sepc && *p != '\n' && *p != '\r') { sb_add(&f, p, 1); p++; }
                while (f.n && f.s[f.n - 1] == ' ') f.s[--f.n] = 0;
            }
            if (k == 64) gx_error(at, "csv.read: 64 columns at most");
            if (nc == 0 && !nr) row[k++] = gv_text(f.s, f.n);   /* (the header: names) */
            else if (!quoted && !f.n) row[k++] = G_NOTHING;
            else {
                dec d; int u;
                char num_[80];
                /* a number if the whole cell is one -- with ; between cells, a decimal comma too (35,5) */
                strncpy(num_, f.s, sizeof num_ - 1); num_[sizeof num_ - 1] = 0;
                if (sepc == ';') { char *cm = strchr(num_, ','); if (cm && !strchr(cm + 1, ',') && !strchr(num_, '.')) *cm = '.'; }
                if (!quoted && f.n < 80 && dec_parse(num_, &u, &d) != DEC_BIG && u == f.n) row[k++] = gv_num(&d);   /* (1e999: inf) */
                else row[k++] = gv_text(f.s, f.n);
            }
            if (*p == sepc) { p++; continue; }
            break;
        }
        sb_free(&f);
        if (nc == 0 && !nr) {                      /* the header: the names */
            nc = k;
            for (c = 0; c < nc; c++) {
                char nm[64];
                if (!gv_len(&row[c])) sprintf(nm, "column%d", c + 1); else sprintf(nm, "%.60s", gv_s(&row[c]));
                names[c] = intern(nm);
                gv_drop(&row[c]);
            }
            nr = 0;
            continue;
        }
        if (k > nc) gx_error(at, "csv.read: record %ld has %d cells, the header %d", nr + 2, k, nc);
        while (k < nc) row[k++] = G_NOTHING;
        if ((nr + 1) * nc > cap) { cap = (nr + 1) * nc * 2; cells = (gval *)realloc(cells, sizeof(gval) * (size_t)cap); }
        for (c = 0; c < nc; c++) cells[nr * nc + c] = row[c];
        nr++;
    }
    free(t);
    /* an empty cell is a missing value: nan in a column of numbers, "" in one with text (a column of nothing but
       empty cells: numbers) -- never nothing (GCS 1, special values) */
    for (c = 0; c < nc; c++) {
        long rr;
        int text = 0;
        for (rr = 0; rr < nr && !text; rr++) if (cells[rr * nc + c].t == T_TEXT) text = 1;
        for (rr = 0; rr < nr; rr++) if (cells[rr * nc + c].t == T_NOTHING) {
            if (text) cells[rr * nc + c] = gv_text("", 0);
            else { dec d; dec_nan(&d); cells[rr * nc + c] = gv_num(&d); }
        }
    }
    tb = gt_new(nc, 0);
    for (c = 0; c < nc; c++) tb->names[c] = names[c];
    free(tb->c);
    tb->c = cells; tb->nr = nr;
    if (!cells) tb->c = (gval *)malloc(sizeof(gval));
    return gv_table(tb);
}
static void csv_cell(sbuf *b, const gval *v, int excel)
{
    sbuf t;
    long i;
    int q = 0;
    char sep = excel ? ';' : ',';
    if (v->t == T_NOTHING) return;
    if (v->t == T_NUM && dec_isnan(&v->u.n)) return;    /* (a missing number: an empty field) */
    t.s = 0; t.n = t.cap = 0; sb_add(&t, "", 0);
    gv_show(&t, v, 1, 0);
    if (excel && v->t == T_NUM) for (i = 0; i < t.n; i++) if (t.s[i] == '.') t.s[i] = ',';
    for (i = 0; i < t.n; i++) if (t.s[i] == sep || t.s[i] == '"' || t.s[i] == '\n' || t.s[i] == '\r') q = 1;
    if (v->t == T_TEXT && t.n && (t.s[0] == ' ' || t.s[t.n - 1] == ' ')) q = 1;
    if (q) sb_add(b, "\"", 1);
    for (i = 0; i < t.n; i++) { if (t.s[i] == '"') sb_add(b, "\"", 1); sb_add(b, t.s + i, 1); }
    if (q) sb_add(b, "\"", 1);
    sb_free(&t);
}
static gval csv_write(const gnode *at, gval *a, const gnamed *nm)
{
    char path[300];
    int excel = 0, i, c;
    long r;
    sbuf b;
    FILE *f;
    const char **names;
    int nc;
    long nr;
    gtable *tb = 0;
    glist *rl = 0;
    for (i = 0; nm && i < nm->nnamed; i++) {
        if (name_eq(nm->names[i], "excel")) { if (nm->named[i].t != T_BOOL) gx_error(at, "excel = true or false"); excel = nm->named[i].u.b; }
        else gx_error(at, "csv.write knows excel = true, not %s =", nm->names[i]);
    }
    boxpath(at, &a[0], path, sizeof path, "csv.write");
    if (a[1].t == T_TABLE) { tb = (gtable *)a[1].u.o; names = tb->names; nc = tb->nc; nr = tb->nr; }
    else if (a[1].t == T_LIST) {
        rl = (glist *)a[1].u.o;
        if (rl->n && rl->v[0].t != T_REC) gx_error(at, "csv.write takes a table, or a list of records (each a row)");
        nc = rl->n ? ((grec *)rl->v[0].u.o)->n : 0; names = rl->n ? ((grec *)rl->v[0].u.o)->k : 0; nr = rl->n;
    } else { gx_error(at, "csv.write takes a table, or a list of records, not %s", gv_type(&a[1])); return G_NOTHING; }
    b.s = 0; b.n = b.cap = 0; sb_add(&b, excel ? "\xEF\xBB\xBF" : "", -1);
    for (c = 0; c < nc; c++) { gval h = gv_text(names[c], -1); if (c) sb_add(&b, excel ? ";" : ",", 1); csv_cell(&b, &h, excel); gv_drop(&h); }
    sb_add(&b, "\r\n", 2);
    for (r = 0; r < nr; r++) {
        for (c = 0; c < nc; c++) {
            const gval *v;
            if (c) sb_add(&b, excel ? ";" : ",", 1);
            if (tb) v = &tb->c[r * nc + c];
            else { gval *x; if (rl->v[r].t != T_REC) gx_error(at, "csv.write: item %ld isn't a record", r); x = gr_get((grec *)rl->v[r].u.o, names[c]); if (!x) continue; v = x; }
            csv_cell(&b, v, excel);
        }
        sb_add(&b, "\r\n", 2);
    }
    if (!(f = file_open(path, "wb"))) { sb_free(&b); gx_error(at, "can't write \"%s\"", gv_s(&a[0])); }
    fwrite(b.s, 1, (size_t)b.n, f);
    fclose(f);
    sb_free(&b);
    return G_NOTHING;
}

/* ---- the table of functions ---- */
static const char *const NAMES[] = { "abs", "sqrt", "exp", "ln", "log10", "round", "floor", "ceil", "min", "max", "sum", "mean",
    "median", "sd", "sin", "cos", "tan", "asin", "acos", "atan2", "random", "random.fisher", "random.normal", "random.int", "random.choice", "random.direction", "len", "upper", "lower", "trim", "left", "right",
    "mid", "find", "replace", "split", "join", "fmt", "num", "text", "append", "insert", "remove", "sort", "reverse", "unique",
    "isnan", "isinf", "isfinite", "ismissing", "nanmin", "nanmax", "nansum", "nanmean", "nanmedian", "nansd", "flags",
    "count", "plane", "line", "angle", "pole", "plane_of", "meet", "plane_through", "rake", "apparent", "rotate", "dd", "dip",
    "trend", "plunge", "strike", "quadrant", "csv.read", "csv.write", "file.read", "file.write", "file.exists", "lines", "newline", 0 };
int lib_has(const char *name)
{
    int i;
    for (i = 0; NAMES[i]; i++) if (name_eq(NAMES[i], name)) return 1;
    return ss_has(name);
}
static int is(const char *a, const char *b) { return name_eq(a, b); }

/* random(): the next PCG32 number, 0 up to 1 (a 32-bit integer over 2^32, exactly) */
static void rnd(dec *r)
{
    u32 v = pcg_next();
    dec hi, lo, t, k;
    int u;
    dec_int(&hi, (long)(v >> 16)); dec_int(&lo, (long)(v & 0xFFFF)); dec_int(&k, 65536L);
    dec_mul(&hi, &k, &t); dec_add(&t, &lo, &t);
    dec_parse("4294967296", &u, &k);
    dec_div(&t, &k, r);
}
/* v turned about the unit axis k by ang degrees, right-handed: Rodrigues -- v cos + (k x v) sin + k (k.v)(1 - cos) */
static dv3 turn(dv3 v, dv3 k, const dec *ang)
{
    dv3 kv, o;
    dec c, s, kd, w, one = D(1), t;
    dcos(ang, &c); dsin(ang, &s);
    kv = cross(k, v); dot(k, v, &kd);
    dec_sub(&one, &c, &w); dec_mul(&kd, &w, &w);
    dec_mul(&v.x, &c, &o.x); dec_mul(&kv.x, &s, &t); dec_add(&o.x, &t, &o.x); dec_mul(&k.x, &w, &t); dec_add(&o.x, &t, &o.x);
    dec_mul(&v.y, &c, &o.y); dec_mul(&kv.y, &s, &t); dec_add(&o.y, &t, &o.y); dec_mul(&k.y, &w, &t); dec_add(&o.y, &t, &o.y);
    dec_mul(&v.z, &c, &o.z); dec_mul(&kv.z, &s, &t); dec_add(&o.z, &t, &o.z); dec_mul(&k.z, &w, &t); dec_add(&o.z, &t, &o.z);
    return o;
}
/* random.fisher(mean, kappa): an axis drawn from Fisher's distribution (1953) about mean -- a line, or a plane (about
   its pole, and a plane back). Its angle from the mean by the inverse of the distribution's cumulative,
   acos(1 + ln(u + (1 - u) e^-2k) / k) (Fisher, Lewis & Embleton 1987, 3.6), its way round at random; drawn about the
   vertical, then turned onto the mean -- a pole past the horizontal is the same axis, and taken so. Step for step the
   script the guide's KAPPA.GCS once carried, so it draws the same planes from the same seed */
static gval rand_fisher(const gnode *at, const char *fn, const gval *m, const dec *kappa)
{
    gval ml, v, ax, res;
    dec u, x, y, t, az, pl, ang, a1, a2, one = D(1), m2 = D(-2), k90 = D(90), k180 = D(180), k360 = D(360), zero = D(0);
    int plane = m->t == T_PLANE;
    if (m->t != T_PLANE && m->t != T_LINE) gx_error(at, "%s(mean, kappa): the mean a plane or a line, not %s", fn, gv_type(m));
    if (dec_sign(kappa) <= 0) gx_error(at, "%s(mean, kappa): kappa above 0 (the larger, the closer to the mean)", fn);
    if (plane) { dec_add(&m->u.att.a1, &k180, &a1); dec_sub(&k90, &m->u.att.a2, &a2); ml = gv_att(1, &a1, &a2); }
    else ml = *m;
    rnd(&u);
    ck(at, dec_mul(&m2, kappa, &x), fn); ck(at, dec_exp(&x, &x), fn);
    dec_sub(&one, &u, &y); ck(at, dec_mul(&y, &x, &y), fn); ck(at, dec_add(&u, &y, &y), fn);
    ck(at, dec_ln(&y, &y), fn); ck(at, dec_div(&y, kappa, &y), fn); ck(at, dec_add(&one, &y, &y), fn);
    ck(at, dec_acos(&y, &t), fn);
    rnd(&u); dec_mul(&k360, &u, &az);
    if (dec_cmp(&t, &k90) > 0) { dec_sub(&k180, &t, &t); dec_add(&az, &k180, &az); }   /* (the same axis, pointing down) */
    dec_sub(&k90, &t, &pl); dec_mod(&az, &k360, &az);
    v = gv_att(1, &az, &pl);
    dec_add(&ml.u.att.a1, &k90, &a1); ax = gv_att(1, &a1, &zero);
    dec_sub(&k90, &ml.u.att.a2, &ang);
    res = line_of(at, turn(vec_of(at, &v), vec_of(at, &ax), &ang), 0);
    if (plane) { dec_add(&res.u.att.a1, &k180, &a1); dec_sub(&k90, &res.u.att.a2, &a2); res = gv_att(0, &a1, &a2); }
    return res;
}

int lib_call(const gnode *at, const char *name, gval *a, int n, const gnamed *nm, gval *out)
{
    dec r;
    int i;
    if (!a && n == 0) {                            /* (called bare, as a name: only the ones that take nothing) */
        if (is(name, "random") || is(name, "newline")) ; else return 0;
    }
    if (is(name, "newline")) { nargs(at, name, n, 0, 0); *out = mktext("\r\n", 2); return 1; }
    if (is(name, "lines")) {                       /* a text's lines, at any line end (CR LF, LF, CR) */
        const char *s, *e;
        long len;
        glist *l = gl_new(8);
        nargs(at, name, n, 1, 1);
        s = text_of(at, &a[0], name); len = gv_len(&a[0]); e = s + len;
        while (s < e) {
            const char *q = s;
            while (q < e && *q != '\r' && *q != '\n') q++;
            gl_push(l, mktext(s, (long)(q - s)));
            if (q < e && *q == '\r' && q + 1 < e && q[1] == '\n') q++;
            s = q + 1;
        }
        *out = gv_list(l); return 1;
    }
    if (nm && nm->nnamed && !is(name, "csv.write")) gx_error(at, "%s takes no named values", name);
    /* numbers */
    if (is(name, "abs")) { nargs(at, name, n, 1, 1); *out = map1(at, name, f_abs, &a[0]); return 1; }
    if (is(name, "sqrt")) { nargs(at, name, n, 1, 1); *out = map1(at, name, dec_sqrt, &a[0]); return 1; }
    if (is(name, "exp")) { nargs(at, name, n, 1, 1); *out = map1(at, name, dec_exp, &a[0]); return 1; }
    if (is(name, "ln")) { nargs(at, name, n, 1, 1); *out = map1(at, name, dec_ln, &a[0]); return 1; }
    if (is(name, "log10")) { nargs(at, name, n, 1, 1); *out = map1(at, name, dec_log10, &a[0]); return 1; }
    if (is(name, "floor")) { nargs(at, name, n, 1, 1); *out = map1(at, name, dec_floor, &a[0]); return 1; }
    if (is(name, "ceil")) { nargs(at, name, n, 1, 1); *out = map1(at, name, dec_ceil, &a[0]); return 1; }
    if (is(name, "sin")) { nargs(at, name, n, 1, 1); *out = map1(at, name, dec_sin, &a[0]); return 1; }
    if (is(name, "cos")) { nargs(at, name, n, 1, 1); *out = map1(at, name, dec_cos, &a[0]); return 1; }
    if (is(name, "tan")) { nargs(at, name, n, 1, 1); *out = map1(at, name, dec_tan, &a[0]); return 1; }
    if (is(name, "asin")) { nargs(at, name, n, 1, 1); *out = map1(at, name, dec_asin, &a[0]); return 1; }
    if (is(name, "acos")) { nargs(at, name, n, 1, 1); *out = map1(at, name, dec_acos, &a[0]); return 1; }
    if (is(name, "round")) {
        long d = 0;
        nargs(at, name, n, 1, 2);
        if (n == 2) gx_whole(at, &a[1], &d);
        if (d < -400 || d > 400) gx_error(at, "round to %ld decimals?", d);
        *out = each(at, &a[0], round_one, (int)d); return 1;
    }
    if (is(name, "atan2")) { nargs(at, name, n, 2, 2); ck(at, dec_atan2(num_of(at, &a[0], name), num_of(at, &a[1], name), &r), name); *out = num(&r); return 1; }
    if (is(name, "random.fisher")) {
        nargs(at, name, n, 2, 2);
        *out = rand_fisher(at, name, &a[0], num_of(at, &a[1], name)); return 1;
    }
    if (is(name, "random.normal")) {             /* a normal deviate, Box & Muller (1958): sqrt(-2 ln u1) cos(360 u2) */
        dec u1, u2, z, c, one = D(1), m2 = D(-2), k360 = D(360);
        nargs(at, name, n, 0, 2);
        rnd(&u1); dec_sub(&one, &u1, &u1);       /* (0 up to 1 made above 0 up to 1: ln of it) */
        rnd(&u2);
        ck(at, dec_ln(&u1, &z), name); ck(at, dec_mul(&m2, &z, &z), name); ck(at, dec_sqrt(&z, &z), name);
        dec_mul(&k360, &u2, &u2); dcos(&u2, &c); dec_mul(&z, &c, &r);
        if (n >= 2) ck(at, dec_mul(&r, num_of(at, &a[1], name), &r), name);   /* (its sd) */
        if (n >= 1) ck(at, dec_add(&r, num_of(at, &a[0], name), &r), name);   /* (its mean) */
        *out = num(&r); return 1;
    }
    if (is(name, "random.int") || is(name, "random.choice")) {   /* a whole number 0 .. n-1 (or a .. b); an item of a list */
        dec lo = D(0), span, u, k;
        long m;
        glist *l = 0;
        if (is(name, "random.choice")) {
            nargs(at, name, n, 1, 1);
            l = list_of(at, &a[0], name);
            if (!l->n) gx_error(at, "random.choice: the list is empty");
            span = D(l->n);
        } else {
            nargs(at, name, n, 1, 2);
            if (n == 2) {
                long x, y;
                gx_whole(at, &a[0], &x); gx_whole(at, &a[1], &y);
                if (y < x) gx_error(at, "random.int(a, b): a no more than b");
                lo = D(x); span = D(y - x + 1);
            } else {
                gx_whole(at, &a[0], &m);
                if (m < 1) gx_error(at, "random.int(n): n 1 or more (0 .. n-1)");
                span = D(m);
            }
        }
        rnd(&u); dec_mul(&u, &span, &k); dec_floor(&k, &k);
        if (l) { long i; dec_whole(&k, &i); gv_ref(&l->v[i]); *out = l->v[i]; return 1; }   /* (one more owner of the item) */
        dec_add(&k, &lo, &r);
        *out = num(&r); return 1;
    }
    if (is(name, "random.direction")) {          /* an axis uniform over the sphere: its plunge asin(u) (an equal area,
                                                    an equal chance), its trend at random; a line of the lower half */
        dec u, p, t, k360 = D(360);
        nargs(at, name, n, 0, 0);
        rnd(&u); dec_asin(&u, &p);
        rnd(&u); dec_mul(&k360, &u, &t);
        *out = gv_att(1, &t, &p); return 1;
    }
    if (is(name, "random")) {
        nargs(at, name, n, 0, 0);
        rnd(&r);
        *out = num(&r); return 1;
    }
    if (is(name, "nanmin") || is(name, "nanmax") || is(name, "nansum") || is(name, "nanmean") || is(name, "nanmedian") || is(name, "nansd")) {
        const gval *items;
        long cnt, k;
        glist *f;
        gval fl;
        int ok;
        if (n == 1 && a[0].t == T_LIST) { glist *l = (glist *)a[0].u.o; items = l->v; cnt = l->n; }
        else { if (n < 1) nargs(at, name, n, 1, 24); items = a; cnt = n; }
        f = gl_new(cnt + 1);
        for (k = 0; k < cnt; k++) if (!is_nan_v(&items[k])) { gv_ref(&items[k]); gl_push(f, items[k]); }
        fl = gv_list(f);
        if (!f->n) { gv_drop(&fl); if (is(name, "nansum")) dec_int(&r, 0); else dec_nan(&r); *out = num(&r); return 1; }   /* (none left) */
        if (f->n < 2 && is(name, "nansd")) { gv_drop(&fl); dec_nan(&r); *out = num(&r); return 1; }
        ok = lib_call(at, name + 3, &fl, 1, 0, out);
        gv_drop(&fl);
        return ok;
    }
    if (is(name, "isnan") || is(name, "isinf") || is(name, "isfinite")) {
        nargs(at, name, n, 1, 1);
        if (a[0].t != T_NUM) { char t[60]; sprintf(t, "%s takes a number", name); gx_need(at, &a[0], T_NUM, t); }
        *out = gv_bool(is(name, "isnan") ? dec_isnan(&a[0].u.n) : is(name, "isinf") ? dec_isinf(&a[0].u.n) : dec_isfinite(&a[0].u.n));
        return 1;
    }
    if (is(name, "ismissing")) { nargs(at, name, n, 1, 1); *out = gv_bool(missing_v(&a[0])); return 1; }   /* nan, or "" */
    if (is(name, "flags")) {                       /* {invalid, divzero, overflow}: the counts so far; flags(clear) */
        grec *g = gr_new(3);
        if (n == 1 && a[0].t == T_TEXT && name_eq(gv_s(&a[0]), "clear")) { GR->fl[0] = GR->fl[1] = GR->fl[2] = 0; }
        else nargs(at, name, n, 0, 0);
        gr_set(g, "invalid", mkint(GR->fl[0])); gr_set(g, "divzero", mkint(GR->fl[1])); gr_set(g, "overflow", mkint(GR->fl[2]));
        *out = gv_rec(g); return 1;
    }
    if (is(name, "min") || is(name, "max")) {
        const gval *best = 0, *items;
        long cnt, k;
        int mx = is(name, "max");
        if (n == 1 && a[0].t == T_LIST) { glist *l = (glist *)a[0].u.o; items = l->v; cnt = l->n; if (!cnt) gx_error(at, "%s of an empty list", name); }
        else { if (n < 2) nargs(at, name, n, 2, 24); items = a; cnt = n; }
        for (k = 0; k < cnt; k++) if (is_nan_v(&items[k])) { *out = items[k]; return 1; }   /* (a nan: nan) */
        for (k = 0; k < cnt; k++) if (!best || (mx ? cmp_items(at, &items[k], best) > 0 : cmp_items(at, &items[k], best) < 0)) best = &items[k];
        *out = *best; gv_ref(out); return 1;
    }
    if (is(name, "sum") || is(name, "mean")) {
        glist *l;
        nargs(at, name, n, 1, 1);
        l = list_of(at, &a[0], name);
        sum_of(at, l, &r, name);
        if (is(name, "mean")) { dec c; if (!l->n) gx_error(at, "the mean of an empty list"); dec_int(&c, l->n); ck(at, dec_div(&r, &c, &r), name); }
        *out = num(&r); return 1;
    }
    if (is(name, "median")) {
        gval s;
        glist *l;
        nargs(at, name, n, 1, 1);
        l = list_of(at, &a[0], name);
        if (!l->n) gx_error(at, "the median of an empty list");
        for (i = 0; i < l->n; i++) num_of(at, &l->v[i], name);
        for (i = 0; i < l->n; i++) if (dec_isnan(&l->v[i].u.n)) { dec_nan(&r); *out = num(&r); return 1; }
        s = sorted(at, &a[0], 0); l = (glist *)s.u.o;
        if (l->n & 1) r = l->v[l->n / 2].u.n;
        else { dec two = D(2); ck(at, dec_add(&l->v[l->n / 2 - 1].u.n, &l->v[l->n / 2].u.n, &r), name); ck(at, dec_div(&r, &two, &r), name); }
        gv_drop(&s);
        *out = num(&r); return 1;
    }
    if (is(name, "sd")) {
        glist *l;
        dec m, s = D(0), d, c, k;
        nargs(at, name, n, 1, 1);
        l = list_of(at, &a[0], name);
        if (l->n < 2) gx_error(at, "sd needs two numbers or more");
        sum_of(at, l, &m, name); dec_int(&c, l->n); dec_div(&m, &c, &m);
        for (i = 0; i < l->n; i++) { dec_sub(&l->v[i].u.n, &m, &d); dec_mul(&d, &d, &d); ck(at, dec_add(&s, &d, &s), name); }
        dec_int(&k, l->n - 1); dec_div(&s, &k, &s); dec_sqrt(&s, &r);
        *out = num(&r); return 1;
    }
    /* text */
    if (is(name, "len")) {
        nargs(at, name, n, 1, 1);
        switch (a[0].t) {
        case T_TEXT: *out = mkint(u8_count(gv_s(&a[0]), gv_len(&a[0]))); return 1;
        case T_LIST: *out = mkint(((glist *)a[0].u.o)->n); return 1;
        case T_TABLE: *out = mkint(((gtable *)a[0].u.o)->nr); return 1;
        case T_REC: *out = mkint(((grec *)a[0].u.o)->n); return 1;
        }
        gx_error(at, "len: of a text, a list, a table or a record, not %s", gv_type(&a[0]));
    }
    if (is(name, "upper") || is(name, "lower")) { nargs(at, name, n, 1, 1); text_of(at, &a[0], name); *out = tx_upper(&a[0], is(name, "upper")); return 1; }
    if (is(name, "trim")) {
        const char *s; long b = 0, e;
        nargs(at, name, n, 1, 1); s = text_of(at, &a[0], name); e = gv_len(&a[0]);
        while (b < e && (s[b] == ' ' || s[b] == '\t')) b++;
        while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) e--;
        *out = mktext(s + b, e - b); return 1;
    }
    if (is(name, "left") || is(name, "right") || is(name, "mid")) {
        const char *s; long c, st = 0, k, len, b, e;
        nargs(at, name, n, is(name, "mid") ? 3 : 2, is(name, "mid") ? 3 : 2);
        s = text_of(at, &a[0], name); len = gv_len(&a[0]); c = u8_count(s, len);
        if (is(name, "mid")) { gx_whole(at, &a[1], &st); gx_whole(at, &a[2], &k); if (st < 0) gx_error(at, "mid: the start is 0 or more"); }
        else gx_whole(at, &a[1], &k);
        if (k < 0) gx_error(at, "%s: a count of %ld characters?", name, k);
        if (is(name, "right")) st = c - k < 0 ? 0 : c - k;
        if (st > c) st = c;
        b = u8_offset(s, len, st); e = u8_offset(s, len, st + k);
        *out = mktext(s + b, e - b); return 1;
    }
    if (is(name, "find")) {
        const char *s, *p, *f;
        nargs(at, name, n, 2, 2);
        s = text_of(at, &a[0], name); p = text_of(at, &a[1], name);
        f = strstr(s, p);
        *out = mkint(f ? u8_count(s, (long)(f - s)) : -1); return 1;
    }
    if (is(name, "replace")) {
        const char *s, *o, *w, *f;
        sbuf b;
        nargs(at, name, n, 3, 3);
        s = text_of(at, &a[0], name); o = text_of(at, &a[1], name); w = text_of(at, &a[2], name);
        if (!*o) gx_error(at, "replace: the text to replace is empty");
        b.s = 0; b.n = b.cap = 0; sb_add(&b, "", 0);
        while ((f = strstr(s, o)) != 0) { sb_add(&b, s, (long)(f - s)); sb_add(&b, w, -1); s = f + strlen(o); }
        sb_add(&b, s, -1);
        *out = mktext(b.s, b.n); sb_free(&b); return 1;
    }
    if (is(name, "split")) {
        const char *s, *sep = 0, *f;
        glist *l = gl_new(4);
        nargs(at, name, n, 1, 2);
        s = text_of(at, &a[0], name);
        if (n == 2) { sep = text_of(at, &a[1], name); if (!*sep) gx_error(at, "split: an empty separator"); }
        if (sep) { while ((f = strstr(s, sep)) != 0) { gl_push(l, mktext(s, (long)(f - s))); s = f + strlen(sep); } gl_push(l, mktext(s, -1)); }
        else for (;;) { while (*s == ' ' || *s == '\t') s++; if (!*s) break; f = s; while (*f && *f != ' ' && *f != '\t') f++; gl_push(l, mktext(s, (long)(f - s))); s = f; }
        *out = gv_list(l); return 1;
    }
    if (is(name, "join")) {
        glist *l; const char *sep; sbuf b; long k;
        nargs(at, name, n, 2, 2);
        l = list_of(at, &a[0], name); sep = text_of(at, &a[1], name);
        b.s = 0; b.n = b.cap = 0; sb_add(&b, "", 0);
        for (k = 0; k < l->n; k++) { if (k) sb_add(&b, sep, -1); gv_show(&b, &l->v[k], 1, 0); }
        *out = mktext(b.s, b.n); sb_free(&b); return 1;
    }
    if (is(name, "fmt")) {
        long d;
        nargs(at, name, n, 2, 2);
        gx_whole(at, &a[1], &d);
        if (d < 0 || d > 30) gx_error(at, "fmt: 0 to 30 decimals");
        *out = each(at, &a[0], fmt_one, (int)d); return 1;
    }
    if (is(name, "num")) {
        const char *s; int u; long k;
        nargs(at, name, n, 1, 1);
        if (a[0].t == T_NUM) { *out = a[0]; gv_ref(out); return 1; }
        s = text_of(at, &a[0], name);
        while (*s == ' ') s++;
        if (dec_parse(s, &u, &r) != DEC_BIG && u) { k = u; while (s[k] == ' ') k++; if (!s[k]) { *out = num(&r); return 1; } }
        dec_nan(&r); *out = num(&r); return 1;      /* (not a number: nan, a missing one) */
    }
    if (is(name, "text")) { sbuf b; nargs(at, name, n, 1, 1); b.s = 0; b.n = b.cap = 0; sb_add(&b, "", 0); gv_show(&b, &a[0], 1, 0); *out = mktext(b.s, b.n); sb_free(&b); return 1; }
    /* lists (a new one each time) */
    if (is(name, "append") || is(name, "insert") || is(name, "remove")) {
        glist *l, *r2; long k, at_ = 0;
        int ins = is(name, "insert"), rem = is(name, "remove");
        nargs(at, name, n, ins ? 3 : 2, ins ? 3 : 2);
        l = list_of(at, &a[0], name);
        if (ins || rem) { gx_whole(at, &a[1], &at_); if (at_ < 0 || at_ > l->n - rem) gx_error(at, "%s: %ld is past the end of a list of %ld", name, at_, l->n); }
        r2 = gl_new(l->n + 1);
        for (k = 0; k < l->n; k++) {
            if (ins && k == at_) { gv_ref(&a[2]); gl_push(r2, a[2]); }
            if (rem && k == at_) continue;
            gv_ref(&l->v[k]); gl_push(r2, l->v[k]);
        }
        if (ins && at_ == l->n) { gv_ref(&a[2]); gl_push(r2, a[2]); }
        if (!ins && !rem) { gv_ref(&a[1]); gl_push(r2, a[1]); }
        *out = gv_list(r2); return 1;
    }
    if (is(name, "sort")) { nargs(at, name, n, 1, 2); *out = sorted(at, &a[0], n == 2 ? text_of(at, &a[1], name) : 0); return 1; }
    if (is(name, "reverse")) {
        glist *l, *r2; long k;
        nargs(at, name, n, 1, 1); l = list_of(at, &a[0], name); r2 = gl_new(l->n);
        for (k = l->n - 1; k >= 0; k--) { gv_ref(&l->v[k]); gl_push(r2, l->v[k]); }
        *out = gv_list(r2); return 1;
    }
    if (is(name, "unique")) {
        glist *l, *r2; long k, j;
        nargs(at, name, n, 1, 1); l = list_of(at, &a[0], name); r2 = gl_new(l->n);
        for (k = 0; k < l->n; k++) {
            for (j = 0; j < r2->n; j++) if (r2->v[j].t == l->v[k].t && (gv_equal(&r2->v[j], &l->v[k]) || (is_nan_v(&r2->v[j]) && is_nan_v(&l->v[k])))) break;
            if (j == r2->n) { gv_ref(&l->v[k]); gl_push(r2, l->v[k]); }
        }
        *out = gv_list(r2); return 1;
    }
    if (is(name, "count")) {
        glist *l; long k, c = 0;
        nargs(at, name, n, 1, 2); l = list_of(at, &a[0], name);
        if (n == 1) { for (k = 0; k < l->n; k++) if (!missing_v(&l->v[k])) c++; *out = mkint(c); return 1; }   /* (with a value) */
        for (k = 0; k < l->n; k++) if (l->v[k].t == a[1].t && gv_equal(&l->v[k], &a[1])) c++;
        *out = mkint(c); return 1;
    }
    /* the geometry */
    if (is(name, "plane") || is(name, "line")) {
        int ln = is(name, "line");
        dec k90 = D(90);
        const dec *x, *y;
        nargs(at, name, n, 2, 2);
        x = num_of(at, &a[0], name); y = num_of(at, &a[1], name);
        if (ln) { if (dec_sign(x) < 0 || dec_cmp(x, &k90) > 0) gx_error(at, "line(plunge, trend): the plunge 0 to 90"); *out = gv_att(1, y, x); }
        else { if (dec_sign(y) < 0 || dec_cmp(y, &k90) > 0) gx_error(at, "plane(dd, dip): the dip 0 to 90"); *out = gv_att(0, x, y); }
        return 1;
    }
    if (is(name, "angle")) {
        dv3 u, v;
        dec d, one = D(1), k90 = D(90);
        nargs(at, name, n, 2, 2);
        u = vec_of(at, &a[0]); v = vec_of(at, &a[1]);
        dot(u, v, &d); dec_abs(&d, &d);
        if (dec_cmp(&d, &one) > 0) d = one;
        dec_acos(&d, &r);
        if (a[0].t != a[1].t) dec_sub(&k90, &r, &r);   /* (a line and a plane: from the plane, not its pole) */
        r10(&r);
        *out = num(&r); return 1;
    }
    if (is(name, "pole")) {
        dec t, p, k180 = D(180), k90 = D(90);
        nargs(at, name, n, 1, 1); need_att(at, &a[0], T_PLANE, name);
        dec_add(&a[0].u.att.a1, &k180, &t); dec_sub(&k90, &a[0].u.att.a2, &p);
        *out = gv_att(1, &t, &p); return 1;
    }
    if (is(name, "plane_of")) {
        dec t, p, k180 = D(180), k90 = D(90);
        nargs(at, name, n, 1, 1); need_att(at, &a[0], T_LINE, name);
        dec_add(&a[0].u.att.a1, &k180, &t); dec_sub(&k90, &a[0].u.att.a2, &p);
        *out = gv_att(0, &t, &p); return 1;
    }
    if (is(name, "meet") || is(name, "plane_through")) {
        int pl = is(name, "plane_through");
        dv3 c;
        nargs(at, name, n, 2, 2);
        need_att(at, &a[0], pl ? T_LINE : T_PLANE, name); need_att(at, &a[1], pl ? T_LINE : T_PLANE, name);
        c = cross(vec_of(at, &a[0]), vec_of(at, &a[1]));
        if (small_len(c)) gx_error(at, pl ? "plane_through: the lines are the same: any plane through it holds both" : "meet: the planes are parallel: they don't meet in a line");
        *out = line_of(at, c, pl); return 1;
    }
    if (is(name, "rake")) {
        dv3 l, s, d;
        dec sa, k90 = D(90), x, y, k180 = D(180);
        nargs(at, name, n, 2, 2);
        need_att(at, &a[0], T_PLANE, name); need_att(at, &a[1], T_LINE, name);
        dec_sub(&a[0].u.att.a1, &k90, &sa);
        s.z = D(0); dsin(&sa, &s.x); dcos(&sa, &s.y);
        d = vline(&a[0].u.att.a1, &a[0].u.att.a2);
        l = vec_of(at, &a[1]);
        dot(l, d, &y); dot(l, s, &x);
        dec_atan2(&y, &x, &r);
        if (dec_sign(&r) < 0) dec_add(&r, &k180, &r);
        r10(&r);
        *out = num(&r); return 1;
    }
    if (is(name, "apparent")) {
        dec az, diff, c, sd_, cd, p, tr, k180 = D(180);
        nargs(at, name, n, 2, 2); need_att(at, &a[0], T_PLANE, name);
        az = *num_of(at, &a[1], name);
        dec_sub(&az, &a[0].u.att.a1, &diff); dcos(&diff, &c);
        dsin(&a[0].u.att.a2, &sd_); dcos(&a[0].u.att.a2, &cd);
        dec_mul(&sd_, &c, &sd_);
        if (dec_is_zero(&sd_) && dec_is_zero(&cd)) gx_error(at, "apparent: the section runs along the vertical plane's strike: its line is level, either way");
        dec_atan2(&sd_, &cd, &p);
        tr = az;
        if (dec_sign(&p) < 0) { dec_neg(&p, &p); dec_add(&tr, &k180, &tr); }
        r10(&p);
        *out = gv_att(1, &tr, &p); return 1;
    }
    if (is(name, "rotate")) {
        dec ang;
        nargs(at, name, n, 3, 3);
        need_att(at, &a[1], T_LINE, name);
        ang = *num_of(at, &a[2], name);
        *out = line_of(at, turn(vec_of(at, &a[0]), vec_of(at, &a[1]), &ang), a[0].t == T_PLANE); return 1;
    }
    if (is(name, "dd") || is(name, "dip") || is(name, "trend") || is(name, "plunge")) {
        int pl = is(name, "dd") || is(name, "dip");
        nargs(at, name, n, 1, 1); need_att(at, &a[0], pl ? T_PLANE : T_LINE, name);
        *out = num(is(name, "dd") || is(name, "trend") ? &a[0].u.att.a1 : &a[0].u.att.a2); return 1;
    }
    if (is(name, "strike")) {
        dec s, k90 = D(90), k360 = D(360);
        char t[80], u[DEC_TEXT];
        gval g;
        nargs(at, name, n, 1, 1); need_att(at, &a[0], T_PLANE, name);
        dec_sub(&a[0].u.att.a1, &k90, &s); dec_mod(&s, &k360, &s);
        g = gv_att(0, &s, &a[0].u.att.a2);
        att_text(t, &g, 1);
        (void)u;
        *out = mktext(t, -1); return 1;
    }
    if (is(name, "quadrant")) {
        char t[120], q[40], d[DEC_TEXT];
        nargs(at, name, n, 1, 1);
        if (a[0].t == T_LINE) { dec_print(&a[0].u.att.a2, d); sprintf(t, "%s/%s", quad(q, &a[0].u.att.a1), d); }
        else {
            dec s, k90 = D(90), k360 = D(360), dd = a[0].u.att.a1;
            const char *side;
            need_att(at, &a[0], T_PLANE, name);
            dec_sub(&dd, &k90, &s); dec_mod(&s, &k360, &s);
            quad(q, &s);
            {   char dq[40]; quad(dq, &dd);
                /* the dip's side: its quadrant's letters (NE, SE ...), a single one when it points due N, E, S or W */
                {   static char sd[3];
                    dec k0 = D(0), k180 = D(180), k270 = D(270);
                    if (!dec_cmp(&dd, &k0)) strcpy(sd, "N"); else if (!dec_cmp(&dd, &k90)) strcpy(sd, "E");
                    else if (!dec_cmp(&dd, &k180)) strcpy(sd, "S"); else if (!dec_cmp(&dd, &k270)) strcpy(sd, "W");
                    else { sd[0] = dq[0]; sd[1] = dq[strlen(dq) - 1]; sd[2] = 0; }
                    side = sd; }
                dec_print(&a[0].u.att.a2, d);
                sprintf(t, "%s %s%s", q, d, side); }
        }
        *out = mktext(t, -1); return 1;
    }
    /* files */
    if (is(name, "csv.read")) { nargs(at, name, n, 1, 2); *out = csv_read(at, a, n); return 1; }
    if (is(name, "csv.write")) { nargs(at, name, n, 2, 2); *out = csv_write(at, a, nm); return 1; }
    if (is(name, "file.read")) {
        char path[300], *t; long len;
        nargs(at, name, n, 1, 1); boxpath(at, &a[0], path, sizeof path, name);
        t = as_utf8(slurp(at, path, gv_s(&a[0]), &len), &len, 0);
        *out = mktext(t, len); free(t); return 1;
    }
    if (is(name, "file.write")) {
        char path[300]; FILE *f;
        nargs(at, name, n, 2, 2); boxpath(at, &a[0], path, sizeof path, name);
        if (a[1].t == T_LIST) {                    /* a list: its items as lines, each ended CR LF */
            glist *l = (glist *)a[1].u.o; long k; sbuf b;
            b.s = 0; b.n = b.cap = 0; sb_add(&b, "", 0);
            for (k = 0; k < l->n; k++) { gv_show(&b, &l->v[k], 1, 0); sb_add(&b, "\r\n", 2); }
            if (!(f = file_open(path, "wb"))) { sb_free(&b); gx_error(at, "can't write \"%s\"", gv_s(&a[0])); }
            fwrite(b.s, 1, (size_t)b.n, f); fclose(f); sb_free(&b);
            *out = G_NOTHING; return 1;
        }
        text_of(at, &a[1], name);
        if (!(f = file_open(path, "wb"))) gx_error(at, "can't write \"%s\"", gv_s(&a[0]));
        fwrite(gv_s(&a[1]), 1, (size_t)gv_len(&a[1]), f); fclose(f);
        *out = G_NOTHING; return 1;
    }
    if (is(name, "file.exists")) {
        char path[300]; FILE *f;
        nargs(at, name, n, 1, 1); boxpath(at, &a[0], path, sizeof path, name);
        f = file_open(path, "rb");
        if (f) fclose(f);
        *out = gv_bool(f != 0); return 1;
    }
    return 0;
}
