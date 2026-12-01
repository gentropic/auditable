/* GCS_VAL.C -- GCS's values (GCSI.H): numbers (DEC.H), text in UTF-8, true and false, planes and lines, lists, records,
   tables, nothing. Lists, records and tables are shared until changed (copy on write), counted, freed at none. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gcsi.h"

const gval G_NOTHING = { T_NOTHING, 0 };

static void *mem(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) gx_error(0, "out of memory");
    return p;
}
static void *remem(void *p, size_t n)
{
    void *q = realloc(p, n ? n : 1);
    if (!q) gx_error(0, "out of memory");
    return q;
}

/* ---- names ---- */
typedef struct iname { struct iname *next; char s[1]; } iname;
static iname *itab[128];
const char *intern(const char *s)
{
    unsigned h = 0;
    const char *p;
    iname *e;
    for (p = s; *p; p++) h = h * 31 + (unsigned char)*p;
    for (e = itab[h & 127]; e; e = e->next) if (!strcmp(e->s, s)) return e->s;
    e = (iname *)mem(sizeof *e + strlen(s));
    strcpy(e->s, s);
    e->next = itab[h & 127]; itab[h & 127] = e;
    return e->s;
}
static int lowc(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int name_eq(const char *a, const char *b)
{
    if (a == b) return 1;
    for (; *a && lowc((unsigned char)*a) == lowc((unsigned char)*b); a++, b++) ;
    return !*a && !*b;
}

/* ---- owners ---- */
static int boxed(int t) { return t == T_TEXT || t == T_LIST || t == T_REC || t == T_TABLE; }
void gv_ref(const gval *v) { if (boxed(v->t)) v->u.o->refs++; }
static void ofree(gobj *o)
{
    long i;
    if (o->kind == T_LIST) { glist *l = (glist *)o; for (i = 0; i < l->n; i++) gv_drop(&l->v[i]); free(l->v); }
    else if (o->kind == T_REC) { grec *r = (grec *)o; for (i = 0; i < r->n; i++) gv_drop(&r->v[i]); free(r->v); free((void *)r->k); }
    else if (o->kind == T_TABLE) { gtable *t = (gtable *)o; for (i = 0; i < t->nr * t->nc; i++) gv_drop(&t->c[i]); free(t->c); free((void *)t->names); }
    free(o);
}
void gv_drop(gval *v)
{
    if (boxed(v->t) && --v->u.o->refs <= 0) ofree(v->u.o);
    *v = G_NOTHING;
}

gval gv_num(const dec *d) { gval v; v.t = T_NUM; v.path = 0; v.u.n = *d; return v; }
gval gv_int(long n) { dec d; dec_int(&d, n); return gv_num(&d); }
gval gv_bool(int b) { gval v; v.t = T_BOOL; v.path = 0; v.u.b = b != 0; return v; }
gval gv_text(const char *s, long len)
{
    gval v;
    gtext *t;
    if (len < 0) len = (long)strlen(s);
    t = (gtext *)mem(sizeof *t + (size_t)len);
    t->refs = 1; t->kind = T_TEXT; t->len = len;
    memcpy(t->s, s, (size_t)len); t->s[len] = 0;
    v.t = T_TEXT; v.path = 0; v.u.o = (gobj *)t;
    return v;
}
gval gv_att(int line, const dec *a1, const dec *a2)
{
    gval v;
    dec d360;
    v.t = (unsigned char)(line ? T_LINE : T_PLANE); v.path = 0;
    dec_int(&d360, 360);
    dec_mod(a1, &d360, &v.u.att.a1);
    v.u.att.a2 = *a2;
    return v;
}
glist *gl_new(long cap)
{
    glist *l = (glist *)mem(sizeof *l);
    l->refs = 1; l->kind = T_LIST; l->n = 0; l->cap = cap > 4 ? cap : 4;
    l->v = (gval *)mem((size_t)l->cap * sizeof(gval));
    return l;
}
gval gv_list(glist *l) { gval v; v.t = T_LIST; v.path = 0; v.u.o = (gobj *)l; return v; }
void gl_push(glist *l, gval v)
{
    if (l->n == l->cap) { l->cap *= 2; l->v = (gval *)remem(l->v, (size_t)l->cap * sizeof(gval)); }
    l->v[l->n++] = v;
}
grec *gr_new(int cap)
{
    grec *r = (grec *)mem(sizeof *r);
    r->refs = 1; r->kind = T_REC; r->n = 0; r->cap = cap > 4 ? cap : 4;
    r->k = (const char **)mem((size_t)r->cap * sizeof(char *));
    r->v = (gval *)mem((size_t)r->cap * sizeof(gval));
    return r;
}
gval gv_rec(grec *r) { gval v; v.t = T_REC; v.path = 0; v.u.o = (gobj *)r; return v; }
gval *gr_get(grec *r, const char *name)
{
    int i;
    for (i = 0; i < r->n; i++) if (name_eq(r->k[i], name)) return &r->v[i];
    return 0;
}
void gr_set(grec *r, const char *name, gval v)
{
    gval *o = gr_get(r, name);
    if (o) { gv_drop(o); *o = v; return; }
    if (r->n == r->cap) {
        r->cap *= 2;
        r->k = (const char **)remem((void *)r->k, (size_t)r->cap * sizeof(char *));
        r->v = (gval *)remem(r->v, (size_t)r->cap * sizeof(gval));
    }
    r->k[r->n] = intern(name); r->v[r->n++] = v;
}
gtable *gt_new(int nc, long nr)
{
    gtable *t = (gtable *)mem(sizeof *t);
    long i;
    t->refs = 1; t->kind = T_TABLE; t->nc = nc; t->nr = nr;
    t->names = (const char **)mem((size_t)(nc ? nc : 1) * sizeof(char *));
    for (i = 0; i < nc; i++) t->names[i] = intern("");
    t->c = (gval *)mem((size_t)(nr * nc ? nr * nc : 1) * sizeof(gval));
    for (i = 0; i < nr * nc; i++) t->c[i] = G_NOTHING;
    return t;
}
gval gv_table(gtable *t) { gval v; v.t = T_TABLE; v.path = 0; v.u.o = (gobj *)t; return v; }
gval gt_row(gtable *t, long i)
{
    grec *r = gr_new(t->nc + 1);
    int c;
    gr_set(r, "row", gv_int(i + 1));
    for (c = 0; c < t->nc; c++) { gval v = t->c[i * t->nc + c]; gv_ref(&v); gr_set(r, t->names[c], v); }
    return gv_rec(r);
}
gval gt_col(gtable *t, int c)
{
    glist *l = gl_new(t->nr);
    long i;
    for (i = 0; i < t->nr; i++) { gval v = t->c[i * t->nc + c]; gv_ref(&v); gl_push(l, v); }
    return gv_list(l);
}
int gt_colof(gtable *t, const char *name)
{
    int c;
    for (c = 0; c < t->nc; c++) if (name_eq(t->names[c], name)) return c;
    return -1;
}
gobj *gv_unique(gval *v)
{
    gobj *o = v->u.o;
    long i;
    if (o->refs <= 1) return o;
    if (o->kind == T_LIST) {
        glist *a = (glist *)o, *b = gl_new(a->n);
        for (i = 0; i < a->n; i++) { gv_ref(&a->v[i]); gl_push(b, a->v[i]); }
        o->refs--; v->u.o = (gobj *)b;
    } else if (o->kind == T_REC) {
        grec *a = (grec *)o, *b = gr_new(a->n);
        for (i = 0; i < a->n; i++) { gv_ref(&a->v[i]); gr_set(b, a->k[i], a->v[i]); }
        o->refs--; v->u.o = (gobj *)b;
    } else if (o->kind == T_TABLE) {
        gtable *a = (gtable *)o, *b = gt_new(a->nc, a->nr);
        for (i = 0; i < a->nc; i++) b->names[i] = a->names[i];
        for (i = 0; i < a->nr * a->nc; i++) { gv_ref(&a->c[i]); b->c[i] = a->c[i]; }
        o->refs--; v->u.o = (gobj *)b;
    }
    return v->u.o;
}
const char *gv_s(const gval *v) { return ((gtext *)v->u.o)->s; }
long gv_len(const gval *v) { return ((gtext *)v->u.o)->len; }
const char *gv_type(const gval *v)
{
    static const char *const T[] = { "nothing", "a number", "a text", "true or false", "a plane", "a line", "a list", "a record", "a table" };
    return T[v->t];
}

/* ---- UTF-8 ---- */
int u8_next(const char *s0, long len, long *i)
{
    const unsigned char *s = (const unsigned char *)s0;
    long k = *i;
    int c, n, j;
    if (k >= len) return -1;
    c = s[k];
    n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
    if (n < 0 || k + n >= len + (n ? 0 : 1)) { *i = k + 1; return c; }   /* (a stray byte: itself) */
    if (!n) { *i = k + 1; return c; }
    c &= 0x3F >> n;
    for (j = 1; j <= n; j++) { if ((s[k + j] & 0xC0) != 0x80) { *i = k + 1; return s[k]; } c = (c << 6) | (s[k + j] & 0x3F); }
    *i = k + n + 1;
    return c;
}
long u8_count(const char *s, long len) { long i = 0, n = 0; while (u8_next(s, len, &i) >= 0) n++; return n; }
long u8_offset(const char *s, long len, long ch) { long i = 0; while (ch-- > 0) if (u8_next(s, len, &i) < 0) break; return i; }
int u8_put(char *o, long c)
{
    if (c < 0x80) { o[0] = (char)c; return 1; }
    if (c < 0x800) { o[0] = (char)(0xC0 | (c >> 6)); o[1] = (char)(0x80 | (c & 0x3F)); return 2; }
    if (c < 0x10000) { o[0] = (char)(0xE0 | (c >> 12)); o[1] = (char)(0x80 | ((c >> 6) & 0x3F)); o[2] = (char)(0x80 | (c & 0x3F)); return 3; }
    o[0] = (char)(0xF0 | (c >> 18)); o[1] = (char)(0x80 | ((c >> 12) & 0x3F)); o[2] = (char)(0x80 | ((c >> 6) & 0x3F)); o[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}
int u8_valid(const char *s0, long len)
{
    const unsigned char *s = (const unsigned char *)s0;
    long i = 0;
    while (i < len) {
        int c = s[i], n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1, j;
        if (n < 0 || i + n >= len + (n ? 0 : 1)) return 0;
        for (j = 1; j <= n; j++) if ((s[i + j] & 0xC0) != 0x80) return 0;
        i += n + 1;
    }
    return 1;
}
char *cp1252_to_u8(const char *s, long len, long *outlen)
{
    static const unsigned short W[32] = { 0x20AC, 0x81, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0x8D, 0x17D, 0x8F,
        0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x9D, 0x17E, 0x178 };
    char *o = (char *)mem((size_t)len * 3 + 1);
    long i, k = 0;
    for (i = 0; i < len; i++) {
        int c = (unsigned char)s[i];
        k += u8_put(o + k, c >= 0x80 && c < 0xA0 ? W[c - 0x80] : c);
    }
    o[k] = 0;
    *outlen = k;
    return o;
}

/* ---- composition: a Latin letter and its mark, as one (Unicode's own decompositions, of U+00C0 to U+024F, generated) ---- */
static const unsigned short NFC[][3] = {
    {0x41,0x300,0x0C0}, {0x41,0x301,0x0C1}, {0x41,0x302,0x0C2}, {0x41,0x303,0x0C3}, {0x41,0x304,0x100}, {0x41,0x306,0x102}, {0x41,0x307,0x226}, {0x41,0x308,0x0C4},
    {0x41,0x30A,0x0C5}, {0x41,0x30C,0x1CD}, {0x41,0x30F,0x200}, {0x41,0x311,0x202}, {0x41,0x328,0x104}, {0x43,0x301,0x106}, {0x43,0x302,0x108}, {0x43,0x307,0x10A},
    {0x43,0x30C,0x10C}, {0x43,0x327,0x0C7}, {0x44,0x30C,0x10E}, {0x45,0x300,0x0C8}, {0x45,0x301,0x0C9}, {0x45,0x302,0x0CA}, {0x45,0x304,0x112}, {0x45,0x306,0x114},
    {0x45,0x307,0x116}, {0x45,0x308,0x0CB}, {0x45,0x30C,0x11A}, {0x45,0x30F,0x204}, {0x45,0x311,0x206}, {0x45,0x327,0x228}, {0x45,0x328,0x118}, {0x47,0x301,0x1F4},
    {0x47,0x302,0x11C}, {0x47,0x306,0x11E}, {0x47,0x307,0x120}, {0x47,0x30C,0x1E6}, {0x47,0x327,0x122}, {0x48,0x302,0x124}, {0x48,0x30C,0x21E}, {0x49,0x300,0x0CC},
    {0x49,0x301,0x0CD}, {0x49,0x302,0x0CE}, {0x49,0x303,0x128}, {0x49,0x304,0x12A}, {0x49,0x306,0x12C}, {0x49,0x307,0x130}, {0x49,0x308,0x0CF}, {0x49,0x30C,0x1CF},
    {0x49,0x30F,0x208}, {0x49,0x311,0x20A}, {0x49,0x328,0x12E}, {0x4A,0x302,0x134}, {0x4B,0x30C,0x1E8}, {0x4B,0x327,0x136}, {0x4C,0x301,0x139}, {0x4C,0x30C,0x13D},
    {0x4C,0x327,0x13B}, {0x4E,0x300,0x1F8}, {0x4E,0x301,0x143}, {0x4E,0x303,0x0D1}, {0x4E,0x30C,0x147}, {0x4E,0x327,0x145}, {0x4F,0x300,0x0D2}, {0x4F,0x301,0x0D3},
    {0x4F,0x302,0x0D4}, {0x4F,0x303,0x0D5}, {0x4F,0x304,0x14C}, {0x4F,0x306,0x14E}, {0x4F,0x307,0x22E}, {0x4F,0x308,0x0D6}, {0x4F,0x30B,0x150}, {0x4F,0x30C,0x1D1},
    {0x4F,0x30F,0x20C}, {0x4F,0x311,0x20E}, {0x4F,0x31B,0x1A0}, {0x4F,0x328,0x1EA}, {0x52,0x301,0x154}, {0x52,0x30C,0x158}, {0x52,0x30F,0x210}, {0x52,0x311,0x212},
    {0x52,0x327,0x156}, {0x53,0x301,0x15A}, {0x53,0x302,0x15C}, {0x53,0x30C,0x160}, {0x53,0x326,0x218}, {0x53,0x327,0x15E}, {0x54,0x30C,0x164}, {0x54,0x326,0x21A},
    {0x54,0x327,0x162}, {0x55,0x300,0x0D9}, {0x55,0x301,0x0DA}, {0x55,0x302,0x0DB}, {0x55,0x303,0x168}, {0x55,0x304,0x16A}, {0x55,0x306,0x16C}, {0x55,0x308,0x0DC},
    {0x55,0x30A,0x16E}, {0x55,0x30B,0x170}, {0x55,0x30C,0x1D3}, {0x55,0x30F,0x214}, {0x55,0x311,0x216}, {0x55,0x31B,0x1AF}, {0x55,0x328,0x172}, {0x57,0x302,0x174},
    {0x59,0x301,0x0DD}, {0x59,0x302,0x176}, {0x59,0x304,0x232}, {0x59,0x308,0x178}, {0x5A,0x301,0x179}, {0x5A,0x307,0x17B}, {0x5A,0x30C,0x17D}, {0x61,0x300,0x0E0},
    {0x61,0x301,0x0E1}, {0x61,0x302,0x0E2}, {0x61,0x303,0x0E3}, {0x61,0x304,0x101}, {0x61,0x306,0x103}, {0x61,0x307,0x227}, {0x61,0x308,0x0E4}, {0x61,0x30A,0x0E5},
    {0x61,0x30C,0x1CE}, {0x61,0x30F,0x201}, {0x61,0x311,0x203}, {0x61,0x328,0x105}, {0x63,0x301,0x107}, {0x63,0x302,0x109}, {0x63,0x307,0x10B}, {0x63,0x30C,0x10D},
    {0x63,0x327,0x0E7}, {0x64,0x30C,0x10F}, {0x65,0x300,0x0E8}, {0x65,0x301,0x0E9}, {0x65,0x302,0x0EA}, {0x65,0x304,0x113}, {0x65,0x306,0x115}, {0x65,0x307,0x117},
    {0x65,0x308,0x0EB}, {0x65,0x30C,0x11B}, {0x65,0x30F,0x205}, {0x65,0x311,0x207}, {0x65,0x327,0x229}, {0x65,0x328,0x119}, {0x67,0x301,0x1F5}, {0x67,0x302,0x11D},
    {0x67,0x306,0x11F}, {0x67,0x307,0x121}, {0x67,0x30C,0x1E7}, {0x67,0x327,0x123}, {0x68,0x302,0x125}, {0x68,0x30C,0x21F}, {0x69,0x300,0x0EC}, {0x69,0x301,0x0ED},
    {0x69,0x302,0x0EE}, {0x69,0x303,0x129}, {0x69,0x304,0x12B}, {0x69,0x306,0x12D}, {0x69,0x308,0x0EF}, {0x69,0x30C,0x1D0}, {0x69,0x30F,0x209}, {0x69,0x311,0x20B},
    {0x69,0x328,0x12F}, {0x6A,0x302,0x135}, {0x6A,0x30C,0x1F0}, {0x6B,0x30C,0x1E9}, {0x6B,0x327,0x137}, {0x6C,0x301,0x13A}, {0x6C,0x30C,0x13E}, {0x6C,0x327,0x13C},
    {0x6E,0x300,0x1F9}, {0x6E,0x301,0x144}, {0x6E,0x303,0x0F1}, {0x6E,0x30C,0x148}, {0x6E,0x327,0x146}, {0x6F,0x300,0x0F2}, {0x6F,0x301,0x0F3}, {0x6F,0x302,0x0F4},
    {0x6F,0x303,0x0F5}, {0x6F,0x304,0x14D}, {0x6F,0x306,0x14F}, {0x6F,0x307,0x22F}, {0x6F,0x308,0x0F6}, {0x6F,0x30B,0x151}, {0x6F,0x30C,0x1D2}, {0x6F,0x30F,0x20D},
    {0x6F,0x311,0x20F}, {0x6F,0x31B,0x1A1}, {0x6F,0x328,0x1EB}, {0x72,0x301,0x155}, {0x72,0x30C,0x159}, {0x72,0x30F,0x211}, {0x72,0x311,0x213}, {0x72,0x327,0x157},
    {0x73,0x301,0x15B}, {0x73,0x302,0x15D}, {0x73,0x30C,0x161}, {0x73,0x326,0x219}, {0x73,0x327,0x15F}, {0x74,0x30C,0x165}, {0x74,0x326,0x21B}, {0x74,0x327,0x163},
    {0x75,0x300,0x0F9}, {0x75,0x301,0x0FA}, {0x75,0x302,0x0FB}, {0x75,0x303,0x169}, {0x75,0x304,0x16B}, {0x75,0x306,0x16D}, {0x75,0x308,0x0FC}, {0x75,0x30A,0x16F},
    {0x75,0x30B,0x171}, {0x75,0x30C,0x1D4}, {0x75,0x30F,0x215}, {0x75,0x311,0x217}, {0x75,0x31B,0x1B0}, {0x75,0x328,0x173}, {0x77,0x302,0x175}, {0x79,0x301,0x0FD},
    {0x79,0x302,0x177}, {0x79,0x304,0x233}, {0x79,0x308,0x0FF}, {0x7A,0x301,0x17A}, {0x7A,0x307,0x17C}, {0x7A,0x30C,0x17E},
};
#define NNFC ((int)(sizeof NFC / sizeof NFC[0]))
static long compose(long base, long mark)
{
    int lo = 0, hi = NNFC - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        long b = NFC[m][0], k = NFC[m][1];
        if (b == base && k == mark) return NFC[m][2];
        if (b < base || (b == base && k < mark)) lo = m + 1; else hi = m - 1;
    }
    return -1;
}
static long base_of(long c, long *mark)          /* a composed letter's letter (and mark); itself if it isn't one */
{
    int i;
    for (i = 0; i < NNFC; i++) if (NFC[i][2] == c) { if (mark) *mark = NFC[i][1]; return NFC[i][0]; }
    return c;
}
static int ascii_only(const char *s, long n) { long i; for (i = 0; i < n; i++) if ((unsigned char)s[i] >= 0x80) return 0; return 1; }
gval tx_nfc(const char *s, long len)
{
    char *o;
    long i = 0, k = 0, c, nx, j;
    gval v;
    if (ascii_only(s, len)) return gv_text(s, len);
    o = (char *)mem((size_t)len + 1);
    c = u8_next(s, len, &i);
    while (c >= 0) {
        j = i;
        nx = u8_next(s, len, &j);
        if (nx >= 0x300 && nx < 0x370) { long z = compose(c, nx); if (z >= 0) { c = z; i = j; continue; } }
        k += u8_put(o + k, c);
        c = nx; i = j;
    }
    v = gv_text(o, k);
    free(o);
    return v;
}
int tx_equal(const gval *a, const gval *b)
{
    gval x, y;
    int r;
    if (gv_len(a) == gv_len(b) && !memcmp(gv_s(a), gv_s(b), (size_t)gv_len(a))) return 1;
    if (ascii_only(gv_s(a), gv_len(a)) && ascii_only(gv_s(b), gv_len(b))) return 0;
    x = tx_nfc(gv_s(a), gv_len(a)); y = tx_nfc(gv_s(b), gv_len(b));
    r = gv_len(&x) == gv_len(&y) && !memcmp(gv_s(&x), gv_s(&y), (size_t)gv_len(&x));
    gv_drop(&x); gv_drop(&y);
    return r;
}
/* the written-down order (Appendix B): letter by letter, a letter's accents and case set aside (e-acute with e, L-stroke with L,
   ae with a, sharp s with s); equal so, by the characters themselves -- capitals before small, the plain letter before its
   accented ones (by Unicode's number) */
static long primary(long c)
{
    static const unsigned short X[][2] = { { 0xC6, 'a' }, { 0xE6, 'a' }, { 0xD0, 'd' }, { 0xF0, 'd' }, { 0xD8, 'o' }, { 0xF8, 'o' },
        { 0xDE, 't' }, { 0xFE, 't' }, { 0xDF, 's' }, { 0x110, 'd' }, { 0x111, 'd' }, { 0x126, 'h' }, { 0x127, 'h' }, { 0x131, 'i' },
        { 0x141, 'l' }, { 0x142, 'l' }, { 0x152, 'o' }, { 0x153, 'o' } };
    int i;
    c = base_of(c, 0);
    for (i = 0; i < (int)(sizeof X / sizeof X[0]); i++) if (X[i][0] == c) return X[i][1];
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}
int tx_order(const gval *a, const gval *b)
{
    gval x = tx_nfc(gv_s(a), gv_len(a)), y = tx_nfc(gv_s(b), gv_len(b));
    long i = 0, j = 0, p, q;
    int r = 0, pass;
    for (pass = 0; pass < 2 && !r; pass++) {
        i = j = 0;
        for (;;) {
            p = u8_next(gv_s(&x), gv_len(&x), &i); q = u8_next(gv_s(&y), gv_len(&y), &j);
            if (p < 0 || q < 0) { r = p < 0 ? (q < 0 ? 0 : -1) : 1; break; }
            if (!pass) { p = primary(p); q = primary(q); }
            if (p != q) { r = p < q ? -1 : 1; break; }
        }
    }
    gv_drop(&x); gv_drop(&y);
    return r;
}
gval tx_upper(const gval *v, int up)
{
    static const unsigned short P[][2] = { { 0xC6, 0xE6 }, { 0xD0, 0xF0 }, { 0xD8, 0xF8 }, { 0xDE, 0xFE }, { 0x110, 0x111 },
        { 0x126, 0x127 }, { 0x141, 0x142 }, { 0x152, 0x153 } };
    gval n = tx_nfc(gv_s(v), gv_len(v)), r;
    char *o = (char *)mem((size_t)gv_len(&n) + 1);
    long i = 0, k = 0, c;
    while ((c = u8_next(gv_s(&n), gv_len(&n), &i)) >= 0) {
        long m = 0, b = base_of(c, &m), t;
        int j;
        if (up && b >= 'a' && b <= 'z') { t = m ? compose(b - 32, m) : b - 32; if (t >= 0) c = t; }
        else if (!up && b >= 'A' && b <= 'Z') { t = m ? compose(b + 32, m) : b + 32; if (t >= 0) c = t; }
        else for (j = 0; j < (int)(sizeof P / sizeof P[0]); j++) { if (up && c == P[j][1]) { c = P[j][0]; break; } if (!up && c == P[j][0]) { c = P[j][1]; break; } }
        k += u8_put(o + k, c);
    }
    r = gv_text(o, k);
    free(o); gv_drop(&n);
    return r;
}

/* ---- as text ---- */
void sb_add(sbuf *b, const char *s, long len)
{
    if (len < 0) len = (long)strlen(s);
    if (b->n + len + 1 > b->cap) { b->cap = (b->n + len + 1) * 2; b->s = (char *)remem(b->s, (size_t)b->cap); }
    memcpy(b->s + b->n, s, (size_t)len);
    b->n += len; b->s[b->n] = 0;
}
void sb_free(sbuf *b) { free(b->s); b->s = 0; b->n = b->cap = 0; }
/* an azimuth as StarStereo writes it: three figures before the point (047, 120.5) */
/* an angle in an attitude: exactly (text()), or as StarStereo shows one -- as few decimals as it needs, two at most */
static void angle_text(const dec *d, char *t, int exact)
{
    dec r;
    if (exact) { dec_text(d, t); return; }
    dec_round(d, 2, &r);
    dec_text(&r, t);
}
static void azi(char *o, const dec *d, int exact)
{
    char t[DEC_TEXT];
    int ip;
    angle_text(d, t, exact);
    ip = (int)strcspn(t, ".");
    if (strchr(t, 'e')) { strcpy(o, t); return; }
    while (ip++ < 3) *o++ = '0';
    strcpy(o, t);
}
void att_text(char *s, const gval *v, int exact)
{
    char a[DEC_TEXT + 4], b[DEC_TEXT];
    angle_text(&v->u.att.a2, b, exact);
    azi(a, &v->u.att.a1, exact);
    if (v->t == T_PLANE) sprintf(s, "%s/%s", a, b); else sprintf(s, "%s->%s", b, a);
}
void gv_show(sbuf *b, const gval *v, int exact, int quoted)
{
    char t[2 * DEC_TEXT + 8];
    long i;
    switch (v->t) {
    case T_NOTHING: sb_add(b, "nothing", -1); break;
    case T_NUM: if (exact) dec_text(&v->u.n, t); else dec_print(&v->u.n, t); sb_add(b, t, -1); break;
    case T_BOOL: sb_add(b, v->u.b ? "true" : "false", -1); break;
    case T_PLANE: case T_LINE: att_text(t, v, exact); sb_add(b, t, -1); break;
    case T_TEXT:
        if (!quoted) { sb_add(b, gv_s(v), gv_len(v)); break; }
        sb_add(b, "\"", 1);
        for (i = 0; i < gv_len(v); i++) { if (gv_s(v)[i] == '"') sb_add(b, "\"", 1); sb_add(b, gv_s(v) + i, 1); }
        sb_add(b, "\"", 1);
        break;
    case T_LIST: {
        glist *l = (glist *)v->u.o;
        sb_add(b, "[", 1);
        for (i = 0; i < l->n; i++) { if (i) sb_add(b, ", ", 2); gv_show(b, &l->v[i], exact, 1); }
        sb_add(b, "]", 1);
        break; }
    case T_REC: {
        grec *r = (grec *)v->u.o;
        sb_add(b, "{", 1);
        for (i = 0; i < r->n; i++) { if (i) sb_add(b, ", ", 2); sb_add(b, r->k[i], -1); sb_add(b, ": ", 2); gv_show(b, &r->v[i], exact, 1); }
        sb_add(b, "}", 1);
        break; }
    case T_TABLE: {
        gtable *tb = (gtable *)v->u.o;
        sprintf(t, "a table of %ld rows: ", tb->nr);
        sb_add(b, t, -1);
        for (i = 0; i < tb->nc; i++) { if (i) sb_add(b, ", ", 2); sb_add(b, tb->names[i], -1); }
        break; }
    }
}

/* ---- = ---- */
static void orient(const gval *v, dec *a1, dec *a2)   /* the azimuth that matters: none when it doesn't */
{
    dec z, k90, k180;
    dec_int(&z, 0); dec_int(&k90, 90); dec_int(&k180, 180);
    *a1 = v->u.att.a1; *a2 = v->u.att.a2;
    if (v->t == T_PLANE) {
        if (dec_is_zero(a2)) *a1 = z;                    /* (a level plane: any dip direction) */
        else if (!dec_cmp(a2, &k90)) dec_mod(a1, &k180, a1);   /* (a vertical one: either way) */
    } else {
        if (!dec_cmp(a2, &k90)) *a1 = z;
        else if (dec_is_zero(a2)) dec_mod(a1, &k180, a1);
    }
}
int gv_equal(const gval *a, const gval *b)
{
    long i;
    if (a->t != b->t) return 0;
    switch (a->t) {
    case T_NOTHING: return 1;
    case T_NUM: return !dec_unordered(&a->u.n, &b->u.n) && !dec_cmp(&a->u.n, &b->u.n);   /* (nan = nan: false, as IEEE) */
    case T_BOOL: return a->u.b == b->u.b;
    case T_TEXT: return tx_equal(a, b);
    case T_PLANE: case T_LINE: {
        dec x1, x2, y1, y2;
        orient(a, &x1, &x2); orient(b, &y1, &y2);
        return !dec_cmp(&x1, &y1) && !dec_cmp(&x2, &y2); }
    case T_LIST: {
        glist *x = (glist *)a->u.o, *y = (glist *)b->u.o;
        if (x->n != y->n) return 0;
        for (i = 0; i < x->n; i++) if (!gv_equal(&x->v[i], &y->v[i])) return 0;
        return 1; }
    case T_REC: {
        grec *x = (grec *)a->u.o, *y = (grec *)b->u.o;
        if (x->n != y->n) return 0;
        for (i = 0; i < x->n; i++) { gval *o = gr_get(y, x->k[i]); if (!o || !gv_equal(&x->v[i], o)) return 0; }
        return 1; }
    case T_TABLE: {
        gtable *x = (gtable *)a->u.o, *y = (gtable *)b->u.o;
        if (x->nc != y->nc || x->nr != y->nr) return 0;
        for (i = 0; i < x->nc; i++) if (!name_eq(x->names[i], y->names[i])) return 0;
        for (i = 0; i < x->nr * x->nc; i++) if (!gv_equal(&x->c[i], &y->c[i])) return 0;
        return 1; }
    }
    return 0;
}
