/* GCS_PARSE.C -- reading a GCS script into its tree (GCSI.H). Line by line: a physical line ending in " _" goes on in
   the next; ":" puts two statements on one line; a line that starts with a command's verb is a command, the rest of
   its line its words (a ":" in it a drive's, not a separator), its {braces} read as expressions now and filled in when
   it runs. Every error found here is found before anything runs: the line, the column, what's wrong. */
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include "gcsi.h"
#include "entry.h"

/* ---- the lines ---- */
typedef struct { int off, line, col; } piece;     /* from logical offset off: physical line, column */
typedef struct { char *s; int len; piece *pc; int npc; int text; } lline;   /* text: a template's text line (.GCT) */
static int TPL, RAWQ;                              /* reading a template; a text line's quotes as themselves */
static lline *LL; static int NLL;
static char **PL; static int NPL;                  /* the physical lines */
static int li;                                     /* the logical line being read */
static const char *P0, *P;                         /* its text, and where the reader is */
static const char *FILE_; static char *ERR; static int ERRSZ;
static jmp_buf PJ;
static gnode *NODES;                               /* every node made (freed with the script) */

static void where(int off, int *line, int *col)
{
    int k;
    piece *p = LL[li].pc;
    for (k = LL[li].npc - 1; k > 0 && p[k].off > off; k--) ;
    *line = p[k].line; *col = p[k].col + (off - p[k].off);
}
int gx_col(const char *line, int bytes, int *cells)
{
#ifdef STAR_WIDE
    const unsigned char *s = (const unsigned char *)line;
    int i, c = 0;
    *cells = 0;
    for (i = 0; i < bytes && s[i]; i++) {
        unsigned long v;
        if ((s[i] & 0xC0) == 0x80) continue;            /* (a character's later bytes) */
        c++; (*cells)++;
        if (s[i] < 0xE0 || !s[i + 1] || !s[i + 2]) continue;   /* (ASCII, and two-byte ones: Latin, Greek, Cyrillic -- one cell) */
        v = s[i] >= 0xF0 ? 0x20000UL : ((unsigned long)(s[i] & 0x0F) << 12) | ((unsigned long)(s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
        if ((v >= 0x1100 && v < 0x1160) || (v >= 0x2E80 && v < 0xA4D0) || (v >= 0xAC00 && v < 0xD7A4) || (v >= 0xF900 && v < 0xFB00) ||
            (v >= 0xFE30 && v < 0xFE50) || (v >= 0xFF00 && v < 0xFF61) || (v >= 0xFFE0 && v < 0xFFE7) || v >= 0x20000UL) (*cells)++;
    }
    return c;
#else
    (void)line; *cells = bytes; return bytes;
#endif
}
/* an error: "file line L, col C: what", the line, a point under the place -- then nothing more is read */
static void err_lc(int line, int col, const char *m)
{
    int cells, k;
    if (line < NPL) col = gx_col(PL[line], col, &cells); else cells = col;
    k = sprintf(ERR, "%.60s line %d, col %d: %.200s\n", FILE_, line + 1, col + 1, m);
    if (line < NPL && (int)strlen(PL[line]) < ERRSZ - k - cells - 8) {
        k += sprintf(ERR + k, "  %s\n  ", PL[line]);
        while (cells-- > 0 && k < ERRSZ - 4) ERR[k++] = ' ';
        ERR[k++] = '^'; ERR[k] = 0;
    }
    longjmp(PJ, 1);
}
static void perr_at(int off, const char *fmt, ...)
{
    char m[300];
    int line, col;
    va_list ap;
    va_start(ap, fmt); vsprintf(m, fmt, ap); va_end(ap);
    where(off, &line, &col);
    err_lc(line, col, m);
}
static void perr(const char *fmt, ...)            /* at the reader's place */
{
    char m[300];
    int line, col;
    va_list ap;
    va_start(ap, fmt); vsprintf(m, fmt, ap); va_end(ap);
    where((int)(P - P0), &line, &col);
    err_lc(line, col, m);
}

static gnode *mk(int k, const char *at)
{
    gnode *n = (gnode *)calloc(1, sizeof *n);
    if (!n) perr_at(0, "out of memory");
    n->k = (short)k; n->v = G_NOTHING; n->file = FILE_;
    where((int)(at - P0), &n->line, &n->col);
    n->all = NODES; NODES = n;
    return n;
}

/* split into physical lines, then logical ones (" _" at a line's end goes on) */
static int comment_at(const char *s)               /* where a # comment starts (outside quotes and braces), or strlen */
{
    int q = 0, b = 0, i;
    for (i = 0; s[i]; i++) {
        if (s[i] == '"') q = !q;
        else if (!q && s[i] == '{') b++;
        else if (!q && s[i] == '}' && b) b--;
        else if (!q && !b && s[i] == '#') return i;
    }
    return i;
}
static void lines_of(const char *t)
{
    const char *p = t;
    int i, cap = 64;
    PL = (char **)malloc(sizeof(char *) * cap); NPL = 0;
    while (*p) {
        const char *e = p;
        while (*e && *e != '\n' && *e != '\r') e++;
        if (NPL == cap) { cap *= 2; PL = (char **)realloc(PL, sizeof(char *) * cap); }
        PL[NPL] = (char *)malloc((size_t)(e - p) + 1);
        memcpy(PL[NPL], p, (size_t)(e - p)); PL[NPL][e - p] = 0;
        for (i = 0; PL[NPL][i]; i++) if (PL[NPL][i] == '\t') PL[NPL][i] = ' ';
        NPL++;
        if (*e == '\r' && e[1] == '\n') e++;
        p = *e ? e + 1 : e;
    }
    LL = (lline *)calloc((size_t)(NPL ? NPL : 1), sizeof(lline)); NLL = 0;
    for (i = 0; i < NPL; ) {
        lline *L = &LL[NLL++];
        int cap2 = 256, more;
        L->s = (char *)malloc(cap2); L->len = 0; L->pc = (piece *)malloc(sizeof(piece) * 8); L->npc = 0;
        if (TPL && !(PL[i][0] == '.' && PL[i][1] != '.')) {   /* a template's text line: as it is (\. and .. a dot) */
            const char *s = PL[i];
            int st = (s[0] == '\\' && s[1] == '.') || (s[0] == '.' && s[1] == '.') ? 1 : 0, n = (int)strlen(s + st);
            if (n + 2 > cap2) L->s = (char *)realloc(L->s, (size_t)n + 2);
            memcpy(L->s, s + st, (size_t)n + 1); L->len = n; L->text = 1;
            L->pc[0].off = 0; L->pc[0].line = i; L->pc[0].col = st; L->npc = 1;
            i++;
            continue;
        }
        do {
            char *dot = TPL && PL[i][0] == '.' ? PL[i] : 0;   /* (a statement line: its dot made a space, the columns kept) */
            const char *s = PL[i];
            int semi, n, c, e, st = 0;
            if (dot) dot[0] = ' ';
            semi = s[strspn(s, " ")] == ';';               /* (; first: the line a comment, as in old scripts) */
            n = semi ? 0 : (int)strlen(s); c = semi ? 0 : comment_at(s); e = c;
            while (e > 0 && s[e - 1] == ' ') e--;
            more = e >= 1 && s[e - 1] == '_' && (e == 1 || s[e - 2] == ' ') && i + 1 < NPL;
            if (L->npc) while (s[st] == ' ') st++;           /* (a continued line's indent: one space stands for it) */
            if (more) n = e - 1;
            if (L->len + n + 2 > cap2) { cap2 = (L->len + n + 2) * 2; L->s = (char *)realloc(L->s, cap2); }
            if (L->npc % 8 == 0 && L->npc) L->pc = (piece *)realloc(L->pc, sizeof(piece) * (L->npc + 8));
            L->pc[L->npc].off = L->len; L->pc[L->npc].line = i; L->pc[L->npc].col = st; L->npc++;
            memcpy(L->s + L->len, s + st, (size_t)(n - st > 0 ? n - st : 0)); L->len += n - st > 0 ? n - st : 0;
            if (more) L->s[L->len++] = ' ';
            L->s[L->len] = 0;
            if (dot) dot[0] = '.';
            i++;
            if (more && TPL && PL[i][0] != '.') more = 0;   /* (a template's statement goes on only into another dot line) */
        } while (more);
    }
}

/* ---- words ---- */
static void sp(void) { while (*P == ' ') P++; }
static int at_eol(void) { sp(); return !*P || *P == '#'; }
static int isw(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (c & 0x80); }
static int isd(int c) { return c >= '0' && c <= '9'; }
static int word_len(const char *s) { int k = 0; if (!isw((unsigned char)s[0])) return 0; while (isw((unsigned char)s[k]) || isd((unsigned char)s[k])) k++; return k; }
static int kw(const char *w)                       /* the next word is w (any case): read past it */
{
    int k, n = (int)strlen(w);
    sp();
    k = word_len(P);
    if (k != n) return 0;
    for (k = 0; k < n; k++) if ((P[k] | 32) != w[k]) return 0;
    P += n;
    return 1;
}
static int peek_kw(const char *w) { const char *s = P; int r = kw(w); P = s; return r; }
static int op(const char *o)                       /* the next is the operator o: read past it */
{
    size_t n = strlen(o);
    sp();
    if (strncmp(P, o, n)) return 0;
    if (n == 1 && (o[0] == '<' || o[0] == '>') && (P[1] == '=' || P[1] == '>')) return 0;   /* (< isn't <=, <>) */
    P += n;
    return 1;
}
static void need(const char *o, const char *what) { if (!op(o)) perr("%s expected here", what); }
static const char *name(const char *what)
{
    char t[64];
    int k;
    sp();
    k = word_len(P);
    if (!k) perr("%s expected here", what);
    if (k > 63) perr("a name is 63 letters at most");
    memcpy(t, P, (size_t)k); t[k] = 0;
    P += k;
    return intern(t);
}
static const char *const KEYWORDS[] = { "if", "then", "elseif", "else", "end", "for", "each", "in", "to", "step", "next", "while",
    "break", "continue", "with", "layer", "sub", "function", "return", "param", "print", "assert", "use", "as", "stop", "and",
    "or", "not", "mod", "div", "true", "false", "nothing", "seed", "inf", "nan", "strict", 0 };
static int is_keyword(const char *s, int k)
{
    int i, j;
    for (i = 0; KEYWORDS[i]; i++) {
        if ((int)strlen(KEYWORDS[i]) != k) continue;
        for (j = 0; j < k && (s[j] | 32) == KEYWORDS[i][j]; j++) ;
        if (j == k) return 1;
    }
    return 0;
}

/* ---- expressions ---- */
static gnode *expr(void);
static gnode *interp(const char *s, const char *e, const char *at);
/* a quoted text's end (from its opening quote): braces skipped whole, strings in them too */
static const char *str_end(const char *s)
{
    const char *p = s + 1;
    for (;;) {
        if (!*p) { P = s; perr("this text has no closing quote"); }
        if (*p == '\\' && p[1] == '{') { p += 2; continue; }
        if (*p == '{') {
            int depth = 1;
            p++;
            while (*p && depth) {
                if (*p == '"') { const char *q = str_end(p); p = q; continue; }
                if (*p == '{') depth++; else if (*p == '}') depth--;
                p++;
            }
            continue;
        }
        if (*p == '"') { if (p[1] == '"') { p += 2; continue; } return p + 1; }
        p++;
    }
}
static gnode *lit(gval v, const char *at) { gnode *n = mk(N_LIT, at); n->v = v; return n; }
/* plane"..." line"..." -- by entry.c's rules (any way StarStereo reads one), the digits kept as typed when they are
   plain numbers (120/35.5 is 120 and 35.5 exactly, not their Q16.16 rounding) */
static int two_nums(const char *t, const char *sep, dec *x, dec *y)
{
    const char *b = strstr(t, sep);
    int u1, u2;
    if (!b || dec_parse(t, &u1, x) != DEC_OK || u1 != (int)(b - t)) return 0;
    b += strlen(sep);
    return dec_parse(b, &u2, y) == DEC_OK && u2 && !b[u2];
}
static gnode *attlit(int line, const char *at)
{
    const char *e = str_end(P);
    char t[64], u[72];
    int kind, len = (int)(e - P) - 2, ok, rhr = 0;
    s32 a1, a2;
    dec d1, d2;
    if (len < 1 || len > 60) perr_at((int)(at - P0), "a %s between the quotes: %s", line ? "line" : "plane", line ? "line\"35->120\"" : "plane\"120/35\"");
    memcpy(t, P + 1, (size_t)len); t[len] = 0;
    strcpy(u, t);
    if (!line && len > 4 && !strcmp(t + len - 4, " rhr")) { u[len - 4] = 0; rhr = 1; }
    if (line && !strstr(u, "->") && strchr(u, '/')) { char *sl = strchr(u, '/'); char w[72]; sprintf(w, "%.*s->%s", (int)(sl - u), u, sl + 1); strcpy(u, w); }
    ok = att_parse(u, rhr ? CONV_RHR : CONV_DIPDIR, line, &kind, &a1, &a2);
    if (!ok) perr_at((int)(at - P0), "\"%s\" isn't a %s: %s", t, line ? "line" : "plane", line ? "plunge->trend, plunge 0 to 90 (35->120)" : "dip direction/dip, dip 0 to 90 (120/35, N30E 35SE)");
    if (kind != line) perr_at((int)(at - P0), "\"%s\" is a %s, not a %s", t, kind ? "line" : "plane", line ? "line" : "plane");
    if (line && two_nums(u, "->", &d2, &d1)) ;
    else if (!line && !rhr && two_nums(u, "/", &d1, &d2)) ;
    else if (!line && rhr && two_nums(u, "/", &d1, &d2)) { dec k90; dec_int(&k90, 90); dec_add(&d1, &k90, &d1); }
    else { dec_from_fix(&d1, a1, 16, 4); dec_from_fix(&d2, a2, 16, 4); }
    P = e;
    return lit(gv_att(line, &d1, &d2), at);
}
/* one value given to a call: x, name = x (a named one: N_ARG, its name), or x... (a list spread into values in order,
   a record into named ones: N_ARG with no name, op 1) */
static gnode *one_arg(int parens)
{
    gnode *a;
    const char *s;
    sp(); s = P;
    if (word_len(P)) {
        const char *nm = name("a name");
        sp();
        if (*P == '=' && P[1] != '=') { P++; a = mk(N_ARG, s); a->name = nm; a->a = expr(); return a; }
        if (parens && *P == ':') perr("name = value names a value (a : is a record's, {dip: 40})");
        P = s;
    }
    a = expr();
    if (op("...")) { gnode *x = mk(N_ARG, s); x->op = 1; x->a = a; return x; }
    return a;
}
static gnode *args(gnode *call)                    /* ( was read: arguments to ) */
{
    gnode **tail = &call->b;
    if (op(")")) return call;
    do { *tail = one_arg(1); tail = &(*tail)->next; } while (op(","));
    need(")", "a , or a )");
    return call;
}
static gnode *primary(void)
{
    const char *s;
    gnode *n;
    sp(); s = P;
    if (isd((unsigned char)*P) || (*P == '.' && isd((unsigned char)P[1]))) {
        dec d; int u, st = dec_parse(P, &u, &d);
        if (st == DEC_OVERFLOW) perr("this number is too large (9.999999999999999e384 at most)");
        P += u;
        if (isw((unsigned char)*P)) perr("a number and a name run together here");
        return lit(gv_num(&d), s);
    }
    if (*P == '"') { const char *e = str_end(P); n = interp(P + 1, e - 1, s); P = e; return n; }
    if (*P == '(') { P++; n = expr(); need(")", "a )"); return n; }
    if (*P == '[') {
        P++;
        n = mk(N_LIST, s);
        if (!op("]")) {
            gnode **t = &n->a, *first = expr();
            if (kw("for")) {                          /* a comprehension: [item for each x in list if test], [item for i = a to b] */
                n->k = N_COMP; n->c = first;
                if (kw("each")) {
                    n->op = 0; n->name = name("the loop's name ([x for each x in xs])");
                    if (!kw("in")) perr("in expected here ([x for each x in xs])");
                    n->a = expr();
                } else {
                    n->op = 1; n->name = name("the loop's name ([i for i = 1 to 10])");
                    need("=", "= ([i for i = 1 to 10])");
                    n->a = expr();
                    if (!kw("to")) perr("to expected here ([i for i = 1 to 10])");
                    n->b = expr();
                    if (kw("step")) n->els = expr();
                }
                if (kw("if")) n->body = expr();
                need("]", "a ] (or an if, before it)");
                return n;
            }
            *t = first; t = &first->next;
            while (op(",")) { *t = expr(); t = &(*t)->next; }
            need("]", "a , or a ]");
        }
        return n;
    }
    if (*P == '{') {
        P++;
        n = mk(N_REC, s);
        if (!op("}")) {
            gnode **t = &n->a;
            do { gnode *f = mk(N_ARG, P); f->name = name("a field's name"); need(":", "a : after the field's name"); f->a = expr(); *t = f; t = &f->next; } while (op(","));
            need("}", "a , or a }");
        }
        return n;
    }
    if (word_len(P)) {
        int k = word_len(P);
        const char *nm;
        if ((k == 5 && !strncmp(P, "plane", 5) && P[5] == '"') || (k == 4 && !strncmp(P, "line", 4) && P[4] == '"')) { int ln = k == 4; P += k; return attlit(ln, s); }
        if (kw("true")) return lit(gv_bool(1), s);
        if (kw("false")) return lit(gv_bool(0), s);
        if (kw("nothing")) return lit(G_NOTHING, s);
        if (kw("inf")) { dec d; dec_inf(&d, 0); return lit(gv_num(&d), s); }   /* (-inf: minus inf) */
        if (kw("nan")) { dec d; dec_nan(&d); return lit(gv_num(&d), s); }
        if (is_keyword(P, k)) perr("\"%.*s\" is a keyword: a value expected here", k, P);
        nm = name("a name");
        if (*P == '.' && word_len(P + 1)) {        /* a.b( -- a qualified call: csv.read(), st.name() */
            const char *q = P + 1 + word_len(P + 1), *r = q;
            while (*r == ' ') r++;
            if (*r == '(') {
                char t[130];
                sprintf(t, "%s.%.*s", nm, (int)(q - P - 1), P + 1);
                P = r + 1;
                n = mk(N_CALL, s); n->name = intern(t);
                return args(n);
            }
        }
        if (*P == '(') { P++; n = mk(N_CALL, s); n->name = nm; return args(n); }
        n = mk(N_VAR, s); n->name = nm;
        return n;
    }
    if (!*P || *P == '#') perr("the line ends where a value was expected");
    perr("a value expected here, not \"%c\"", *P);
    return 0;
}
static gnode *postfix(void)
{
    gnode *n = primary(), *m;
    for (;;) {
        const char *s = P;
        if (*P == '.' && word_len(P + 1)) { P++; m = mk(N_FIELD, s); m->a = n; m->name = name("a field's name"); n = m; continue; }
        if (*P == '[') {
            P++;
            m = mk(N_INDEX, s); m->a = n; m->b = expr();
            if (kw("to")) { m->k = N_SLICE; m->c = expr(); }
            need("]", "a ]");
            n = m; continue;
        }
        return n;
    }
}
static gnode *bin(int o, gnode *a, gnode *b, const char *at) { gnode *n = mk(N_BIN, at); n->op = (short)o; n->a = a; n->b = b; return n; }
static gnode *power(void)
{
    gnode *n = postfix();
    const char *s;
    sp(); s = P;
    if (op("^")) { gnode *r; sp(); if (*P == '-') { P++; r = mk(N_UNARY, P - 1); r->op = O_NEG; r->a = power(); } else r = power(); return bin(O_POW, n, r, s); }
    return n;
}
static gnode *unary(void)
{
    const char *s;
    sp(); s = P;
    if (*P == '-') { gnode *n; P++; n = mk(N_UNARY, s); n->op = O_NEG; n->a = unary(); return n; }
    return power();
}
static gnode *mul(void)
{
    gnode *n = unary();
    for (;;) {
        const char *s; sp(); s = P;
        if (op("*")) n = bin(O_MUL, n, unary(), s);
        else if (op("/")) n = bin(O_DIV, n, unary(), s);
        else if (kw("mod")) n = bin(O_MOD, n, unary(), s);
        else if (kw("div")) n = bin(O_IDIV, n, unary(), s);
        else return n;
    }
}
static gnode *add(void)
{
    gnode *n = mul();
    for (;;) {
        const char *s; sp(); s = P;
        if (op("+")) n = bin(O_ADD, n, mul(), s);
        else if (*P == '-') { P++; n = bin(O_SUB, n, mul(), s); }
        else return n;
    }
}
static gnode *cat(void)
{
    gnode *n = add();
    for (;;) { const char *s; sp(); s = P; if (op("&")) n = bin(O_CAT, n, add(), s); else return n; }
}
static gnode *cmp(void)
{
    gnode *n = cat();
    const char *s; sp(); s = P;
    if (op("<=")) return bin(O_LE, n, cat(), s);
    if (op(">=")) return bin(O_GE, n, cat(), s);
    if (op("<>") || op("!=")) return bin(O_NE, n, cat(), s);
    if (op("<")) return bin(O_LT, n, cat(), s);
    if (op(">")) return bin(O_GT, n, cat(), s);
    if (op("==")) return bin(O_EQ, n, cat(), s);
    if (*P == '=') perr("== compares (two, not one): a single = gives a name a value, x = 1");
    return n;
}
static gnode *nots(void)
{
    const char *s; sp(); s = P;
    if (kw("not")) { gnode *n = mk(N_UNARY, s); n->op = O_NOT; n->a = nots(); return n; }
    return cmp();
}
static gnode *ands(void) { gnode *n = nots(); for (;;) { const char *s; sp(); s = P; if (kw("and")) n = bin(O_AND, n, nots(), s); else return n; } }
static gnode *expr(void) { gnode *n = ands(); for (;;) { const char *s; sp(); s = P; if (kw("or")) n = bin(O_OR, n, ands(), s); else return n; } }

/* a text's pieces: plain text, and {expressions} (\{ a brace as itself) -- the text between s and e */
static gnode *interp(const char *s, const char *e, const char *at)
{
    gnode *n = 0, **t = &n;
    sbuf b;
    const char *p = s;
    int parts = 0;
    b.s = 0; b.n = b.cap = 0;
    sb_add(&b, "", 0);
    while (p < e) {
        if (*p == '\\' && p[1] == '{') { sb_add(&b, "{", 1); p += 2; continue; }
        if (!RAWQ && *p == '"' && p[1] == '"') { sb_add(&b, "\"", 1); p += 2; continue; }
        if (*p == '{') {
            const char *save = P;
            gnode *x;
            if (b.n) { *t = lit(gv_text(b.s, b.n), p); t = &(*t)->next; b.n = 0; parts++; }
            P = p + 1;
            x = expr();
            sp();
            if (*P != '}') perr("a } to close the { at col %d", (int)(p - P0) + 1);
            p = P + 1; P = save;
            *t = x; t = &x->next; parts++;
            continue;
        }
        sb_add(&b, p, 1); p++;
    }
    if (!parts || b.n) { *t = lit(gv_text(b.s ? b.s : "", b.n), p); parts++; }
    sb_free(&b);
    if (parts == 1 && n->k == N_LIT) return n;
    {   gnode *r = mk(N_INTERP, at); r->a = n; return r; }
}

/* ---- statements ---- */
static int in_func, in_loop, top_level = 1;
static gnode *GROUP;                               /* the group the params read now are under (group "...") */
static const char **SUBS; static int NSUBS;       /* the subs and functions, found before reading (a sub called before it's defined) */
static const char *ALIAS[8]; static int NALIAS;   /* the used scripts' names here */
static int is_alias(const char *w, int k) { int i; char t[64]; if (k > 63) return 0; memcpy(t, w, (size_t)k); t[k] = 0; for (i = 0; i < NALIAS; i++) if (name_eq(ALIAS[i], t)) return 1; return 0; }
static int is_sub(const char *w, int k)          /* a sub of the script's, or append / insert / remove (a list changed) */
{
    static const char *const L[] = { "append", "insert", "remove", "figure", "account", 0 };   /* (the last two: a template's, in its document) */
    int i, j;
    for (i = 0; i < NSUBS; i++) if ((int)strlen(SUBS[i]) == k) { char t[64]; memcpy(t, w, (size_t)k); t[k] = 0; if (name_eq(SUBS[i], t)) return 1; }
    for (i = 0; L[i]; i++) if ((int)strlen(L[i]) == k) { j = 0; while (j < k && (w[j] | 32) == L[i][j]) j++; if (j == k) return 1; }
    return 0;
}
static gnode *statement(void);
static int next_line(void) { if (++li >= NLL) return 0; P0 = P = LL[li].s; return 1; }
static gnode *emit_line(void)                      /* a template's text line: emitted, its {braces} filled */
{
    gnode *n = mk(S_EMIT, P0);
    RAWQ = 1;
    n->a = interp(P0, P0 + LL[li].len, P0);
    RAWQ = 0;
    P = P0 + LL[li].len;
    return n;
}

/* the statements up to a line starting with one of the enders (left unread: the caller reads it) */
static gnode *block(const char *const *enders, const char *what, const char *opened, int oline)
{
    gnode *h = 0, **t = &h;
    for (;;) {
        int i;
        if (!next_line()) {
            li = NLL - 1; P0 = P = LL[li].s + LL[li].len;
            {   char m[100]; sprintf(m, "the script ends inside the %s opened at line %d: %s missing", opened, oline + 1, what); perr("%s", m); }
        }
        if (LL[li].text) { *t = emit_line(); t = &(*t)->next; continue; }
        sp();
        if (at_eol()) continue;
        for (i = 0; enders[i]; i++) {
            const char *s = P;
            int ok = 1;
            char e[40];
            /* an ender may be two words: "end if" */
            strcpy(e, enders[i]);
            {   char *w = strtok(e, " ");
                while (w && ok) { if (!kw(w)) ok = 0; w = strtok(0, " "); } }
            P = s;
            if (ok) return h;
        }
        /* a stray closer: what it is, and what's open */
        {   static const char *const C[] = { "end", "next", "else", "elseif", 0 };
            for (i = 0; C[i]; i++) if (peek_kw(C[i])) {
                char wd[48];
                const char *q = P;
                int k;
                kw(C[i]); sp(); k = word_len(P);
                if (!strcmp(C[i], "end") && k < 20) sprintf(wd, "end %.*s", k, P); else strcpy(wd, C[i]);
                P = q;
                perr("this %s doesn't close the %s opened at line %d (%s does)", wd, opened, oline + 1, what);
            } }
        for (;;) {
            *t = statement();
            while (*t) t = &(*t)->next;
            sp();
            if (op(":")) continue;
            if (!at_eol()) perr("the statement ends here: another on the same line goes after a :");
            break;
        }
    }
}
static int cmdword(const char *s)                  /* the line is a command: its first word a verb, not assigned or called */
{
    int k = word_len(s);
    char w[40];
    const char *r;
    if (!k || k > 39) return 0;
    memcpy(w, s, (size_t)k); w[k] = 0;
    if (!gcs_is_command(w)) return 0;
    r = s + k;
    while (*r == ' ') r++;
    if (*r == '=' && r[1] != '=') return 0;
    if (*r == '(' || *r == '[' || (*r == '.' && word_len(r + 1))) return 0;
    return 1;
}
static gnode *raw(const char *s, long n, const char *at) { gnode *l = lit(gv_text(s, n), at); l->op = 1; return l; }   /* (a command's own words) */
static gnode *command(void)
{
    gnode *n = mk(S_CMD, P), **t = &n->a;
    const char *p = P, *seg = P, *e = P + comment_at(P);
    int q = 0;
    while (e > P && e[-1] == ' ') e--;
    while (p < e) {
        if (*p == '"') { q = !q; p++; continue; }
        if (*p == '\\' && p[1] == '{') { gnode *l; if (p > seg) { l = raw(seg, p - seg, seg); *t = l; t = &l->next; } l = raw("{", 1, p); *t = l; t = &l->next; p += 2; seg = p; continue; }
        if (*p == '{') {
            gnode *x;
            if (p > seg) { gnode *l = raw(seg, p - seg, seg); *t = l; t = &l->next; }
            P = p + 1;
            x = expr();
            sp();
            if (*P != '}') perr("a } to close the { at col %d", (int)(p - P0) + 1);
            x->quoted = q;
            *t = x; t = &x->next;
            p = seg = P + 1;
            continue;
        }
        p++;
    }
    if (p > seg) { gnode *l = raw(seg, p - seg, seg); *t = l; }
    P = P0 + LL[li].len;
    return n;
}
/* (a, b) of a sub's or function's: b = 2 a default (worked out at each call, after the ones before it, so it may
   use them), rest... the values left over as a list (the last only). A default's a, the rest's op 1 */
static gnode *names_list(int parens)
{
    gnode *h = 0, **t = &h, *rest = 0;
    int dflt = 0, k = 0;
    if (parens && op(")")) return 0;
    do {
        gnode *v = mk(N_VAR, P);
        if (++k > 24) perr("24 parameters at most");
        if (rest) perr("%s... gathers the values left over: it is the last", rest->name);
        v->name = name("a parameter's name");
        if (op("...")) { v->op = 1; rest = v; if (op("=")) perr("%s... has no default: it is a list, empty if nothing is left over", v->name); }
        else if (op("=")) { v->a = expr(); dflt = 1; }
        else if (dflt) perr("%s needs a default: the ones after a default have one too (or go before it)", v->name);
        *t = v; t = &v->next;
    } while (op(","));
    if (parens) need(")", "a , or a )");
    return h;
}
static gnode *statement(void)
{
    const char *s;
    gnode *n;
    int line0 = li;
    sp(); s = P;
    if (*P == '?') perr("? is the console's (print shows a value in a script)");
    if (kw("if")) {
        static const char *const E[] = { "elseif", "else", "end if", 0 };
        gnode *top = mk(S_IF, s), *cur = top;
        cur->a = expr();
        if (!kw("then")) perr("then expected here (if ... then)");
        if (!at_eol()) {                           /* if c then statement: on the one line */
            cur->body = statement();
            if (kw("else")) cur->els = statement();
            return top;
        }
        for (;;) {
            cur->body = block(E, "end if", "if", line0);
            if (kw("elseif")) { gnode *n2 = mk(S_IF, P); n2->a = expr(); if (!kw("then")) perr("then expected here (elseif ... then)"); if (!at_eol()) perr("elseif ... then ends its line"); cur->els = n2; cur = n2; continue; }
            if (kw("else")) {
                static const char *const E2[] = { "end if", 0 };
                if (!at_eol()) perr("else ends its line (its statements on the lines below)");
                cur->els = block(E2, "end if", "if", line0);
                kw("end"); kw("if");
                return top;
            }
            kw("end"); kw("if");
            return top;
        }
    }
    if (kw("for")) {
        static const char *const E[] = { "next", 0 };
        n = mk(S_FOR, s);
        if (kw("each")) { n->k = S_EACH; n->name = name("the loop's name"); if (!kw("in")) perr("in expected here (for each x in ...)"); n->a = expr(); }
        else {
            n->name = name("the loop's name (for i = 1 to 10)");
            need("=", "= (for i = 1 to 10)");
            n->a = expr();
            if (!kw("to")) perr("to expected here (for i = 1 to 10)");
            n->b = expr();
            if (kw("step")) n->c = expr();
        }
        if (!at_eol()) perr("the for line ends here");
        in_loop++;
        n->body = block(E, "next", n->k == S_EACH ? "for each" : "for", line0);
        in_loop--;
        kw("next");
        if (!at_eol()) { const char *nm = name("the loop's name, or nothing, after next"); if (!name_eq(nm, n->name)) perr("this next closes the loop of %s, not %s", n->name, nm); }
        return n;
    }
    if (kw("while")) {
        static const char *const E[] = { "end while", 0 };
        n = mk(S_WHILE, s); n->a = expr();
        if (!at_eol()) perr("the while line ends here");
        in_loop++; n->body = block(E, "end while", "while", line0); in_loop--;
        kw("end"); kw("while");
        return n;
    }
    if (kw("break")) { if (!in_loop) perr("break is for leaving a loop: there's none here"); return mk(S_BREAK, s); }
    if (kw("continue")) { if (!in_loop) perr("continue is for a loop's next turn: there's none here"); return mk(S_CONTINUE, s); }
    if (kw("with")) {
        static const char *const E[] = { "end with", 0 };
        if (!kw("layer")) perr("layer expected here (with layer \"name\")");
        n = mk(S_WITH, s); n->a = expr();
        if (!at_eol()) perr("the with line ends here");
        n->body = block(E, "end with", "with", line0);
        kw("end"); kw("with");
        return n;
    }
    if (kw("sub") || kw("function")) {
        int fn = s[0] == 'f' || s[0] == 'F';
        static const char *const ES[] = { "end sub", 0 }, *const EF[] = { "end function", 0 };
        int old = in_loop;
        if (!top_level || in_func) perr("a %s is defined at the script's top, not inside a block", fn ? "function" : "sub");
        n = mk(fn ? S_FUNC : S_SUB, s);
        n->name = name(fn ? "the function's name" : "the sub's name");
        if (op("(")) n->a = names_list(1); else if (fn) perr("( expected here: function name(a, b)");
        if (!at_eol()) perr("the %s line ends here", fn ? "function" : "sub");
        in_func = fn ? 2 : 1; in_loop = 0; top_level = 0;
        n->body = block(fn ? EF : ES, fn ? "end function" : "end sub", fn ? "function" : "sub", line0);
        in_func = 0; in_loop = old; top_level = 1;
        kw("end"); kw(fn ? "function" : "sub");
        return n;
    }
    if (kw("return")) {
        if (!in_func) perr("return is for a sub or a function: there's none here");
        n = mk(S_RETURN, s);
        if (!at_eol() && *P != ':') { if (in_func == 1) perr("a sub returns no value (a function does)"); n->a = expr(); }
        else if (in_func == 2) perr("a function returns a value: return EXPRESSION");
        return n;
    }
    if (kw("param")) {
        /* param name [= default] [label "text"] [range LO to HI] [choose A, B, ...] [file]: what the form shows */
        if (!top_level || in_func) perr("param is for the script's top");
        n = mk(S_PARAM, s); n->name = name("the parameter's name");
        if (op("=")) n->a = expr();
        n->els = GROUP;
        for (;;) {
            const char *c;
            sp(); c = P;
            if (kw("label")) {
                sp();
                if (*P != '"') perr("label \"what the form calls it\"");
                {   const char *e = str_end(P); gv_drop(&n->v); n->v = gv_text(P + 1, (long)(e - P - 2)); P = e; }
            } else if (kw("range")) {
                if (n->b) perr("one range a parameter");
                n->b = expr();
                if (!kw("to")) perr("to expected here: range 0 to 60");
                n->c = expr();
            } else if (kw("choose")) {
                gnode **t = &n->body;
                if (n->body) perr("one choose a parameter");
                do { *t = expr(); t = &(*t)->next; } while (op(","));
            } else if (kw("file")) n->quoted = 1;
            else { if (!at_eol() && *P != ':') perr("label, range, choose or file expected here (or the line's end)"); break; }
            (void)c;
        }
        if (n->quoted && n->a && n->a->k == N_LIT && n->a->v.t != T_TEXT) perr("a file parameter's default is a text: its name");
        return n;
    }
    if (word_len(P) == 5 && peek_kw("group")) {        /* group "The slope": a heading for the params under it */
        const char *q = P + 5;
        while (*q == ' ') q++;
        if (*q == '"') {
            const char *e;
            if (!top_level || in_func) perr("group is for the script's top, over its params");
            kw("group"); sp();
            e = str_end(P);
            GROUP = lit(gv_text(P + 1, (long)(e - P - 2)), P);
            P = e;
            return mk(S_NOP, s);
        }
    }
    if (kw("print")) {
        gnode **t;
        n = mk(S_PRINT, s); t = &n->a;
        if (!at_eol() && *P != ':') do { *t = expr(); t = &(*t)->next; } while (op(","));
        return n;
    }
    if (kw("assert")) { n = mk(S_ASSERT, s); n->a = expr(); need(",", "a , and the message (assert cond, \"message\")"); n->b = expr(); return n; }
    if (kw("use")) {
        n = mk(S_USE, s);
        sp();
        if (*P != '"') perr("a script's name in quotes: use \"stereo.gcs\" as st");
        {   const char *e = str_end(P); n->v = gv_text(P + 1, (long)(e - P - 2)); P = e; }
        if (!kw("as")) perr("as expected here: use \"stereo.gcs\" as st");
        n->name = name("a name for it");
        if (!top_level || in_func) perr("use is for the script's top");
        return n;
    }
    {   const char *at0 = P;                     /* menu "label": its line in STAR93's Scripts menu ("Group/label": in a
                                                    submenu) -- read from the file by the menu, nothing here; a name
                                                    menu (menu = 3) is still a name */
        if (kw("menu")) {
            sp();
            if (*P == '"') {
                if (!top_level || in_func) perr("menu \"label\" is for the script's top");
                P = str_end(P);
                return mk(S_NOP, s);
            }
            P = at0;
        }
    }
    if (kw("stop")) return mk(S_STOP, s);
    if (kw("seed")) { n = mk(S_SEED, s); n->a = expr(); return n; }
    if (kw("strict")) {                            /* strict | strict off: an inf or nan made from numbers an error */
        n = mk(S_STRICT, s); n->op = 1;
        sp();
        if (!at_eol() && *P != ':') { if (kw("off")) n->op = 0; else perr("strict, or strict off"); }
        return n;
    }
    if (kw("gcs")) {                                /* (the version line; once more is harmless) */
        sp();
        if (!(P[0] == '1' && (P[1] == 0 || P[1] == ' ' || P[1] == '#'))) perr("this program speaks GCS 1");
        P++;
        return mk(S_NOP, s);
    }
    {   int k = word_len(P);
        if (k && is_keyword(P, k)) {
            if (peek_kw("end") || peek_kw("next") || peek_kw("else") || peek_kw("elseif")) perr("this %.*s closes nothing that's open", k, P);
            perr("\"%.*s\" can't start a statement", k, P);
        }
        if (cmdword(P)) return command();
        if (k && is_alias(P, k) && P[k] == '.' && word_len(P + k + 1)) {   /* st.name 1, 2 -- a used script's sub */
            const char *r = P + k + 1 + word_len(P + k + 1);
            while (*r == ' ') r++;
            if (*r != '(' && *r != '=') {
                char q[130];
                gnode **t;
                sprintf(q, "%.*s.%.*s", k, P, word_len(P + k + 1), P + k + 1);
                P += k + 1 + word_len(P + k + 1);
                n = mk(S_CALL, s); n->name = intern(q);
                t = &n->b;
                if (!at_eol() && *P != ':') do { *t = one_arg(0); t = &(*t)->next; } while (op(","));
                return n;
            }
        }
        if (k && is_sub(P, k)) {                    /* name 1, 2 -- a sub called as a statement */
            const char *r = P + k;
            while (*r == ' ') r++;
            if (*r != '=' && *r != '(' && *r != '[' && *r != '.') {
                gnode **t;
                n = mk(S_CALL, s); n->name = name("a sub's name");
                t = &n->b;
                if (!at_eol() && *P != ':') do { *t = one_arg(0); t = &(*t)->next; } while (op(","));
                return n;
            }
        }
    }
    {   gnode *target = postfix();
        sp();
        if (*P == '=' && P[1] != '=') {
            if (target->k != N_VAR && target->k != N_INDEX && target->k != N_FIELD) perr("this can't be given a value");
            P++;
            n = mk(S_ASSIGN, s); n->a = target; n->b = expr();
            return n;
        }
        if (*P == '=' && P[1] == '=') perr("== compares, and a comparison alone does nothing: x = 1 gives a value (if x == 1 then ... tests one)");
        if (target->k == N_CALL) { target->k = S_CALL; return target; }
        if (target->k == N_VAR) {
            char m[200];
            sprintf(m, "\"%.40s\" isn't a command (whole words in a GCS script: help lists them), nor a sub; x = ... gives a value", target->name);
            err_lc(target->line, target->col, m);
        }
        err_lc(target->line, target->col, "a statement expected here: an assignment, a call, a command");
    }
    return 0;
}

/* ---- the unknown-name check: every name read is given a value somewhere, or is a function ---- */
typedef struct { const char **v; int n, cap; } nset;
static void ns_add(nset *s, const char *nm) { int i; for (i = 0; i < s->n; i++) if (name_eq(s->v[i], nm)) return; if (s->n == s->cap) { s->cap = s->cap ? s->cap * 2 : 32; s->v = (const char **)realloc((void *)s->v, sizeof(char *) * s->cap); } s->v[s->n++] = nm; }
static int ns_has(nset *s, const char *nm) { int i; for (i = 0; i < s->n; i++) if (name_eq(s->v[i], nm)) return 1; return 0; }
static void defined(gnode *n, nset *s)
{
    for (; n; n = n->next) {
        if (n->k == S_ASSIGN) { gnode *t = n->a; while (t->k != N_VAR) t = t->a; ns_add(s, t->name); }
        if (n->k == S_FOR || n->k == S_EACH || n->k == S_PARAM || n->k == S_USE) ns_add(s, n->name);
        if (n->k == S_SUB || n->k == S_FUNC) { gnode *p; ns_add(s, n->name); for (p = n->a; p; p = p->next) ns_add(s, p->name); }
        if (n->body) defined(n->body, s);
        if (n->els) defined(n->els, s);
    }
}
static void unknown(const gnode *n, const char *m) { char t[160]; sprintf(t, m, n->name); err_lc(n->line, n->col, t); }
static void chk(const gnode *n, nset *s);
static void chks(const gnode *n, nset *s) { for (; n; n = n->next) chk(n, s); }
static void chk_target(const gnode *t, nset *s)
{
    if (t->k == N_INDEX) { chk_target(t->a, s); chk(t->b, s); }
    else if (t->k == N_FIELD) chk_target(t->a, s);
}
static void chk(const gnode *n, nset *s)          /* one node (its own chain left to the caller) */
{
    if (!n) return;
    switch (n->k) {
    case N_VAR: if (!ns_has(s, n->name) && !lib_has(n->name)) unknown(n, "\"%s\" has no value: nothing gives it one (x = ...), and it isn't a function"); break;
    case N_CALL: case S_CALL:
        if (!strchr(n->name, '.') && !ns_has(s, n->name) && !lib_has(n->name)) unknown(n, "no function or sub is called \"%s\"");
        { const gnode *a; for (a = n->b; a; a = a->next) chk(a->k == N_ARG ? a->a : a, s); }
        break;
    case N_LIST: case N_INTERP: case S_PRINT: case S_CMD: chks(n->a, s); break;
    case N_COMP: chk(n->a, s); chk(n->b, s); chk(n->els, s); ns_add(s, n->name); chk(n->c, s); chk(n->body, s); break;   /* (its loop's name given a value) */
    case N_REC: { const gnode *a; for (a = n->a; a; a = a->next) chk(a->a, s); } break;
    case N_UNARY: case N_FIELD: case S_RETURN: case S_SEED: chk(n->a, s); break;
    case S_PARAM: chk(n->a, s); chk(n->b, s); chk(n->c, s); chks(n->body, s); break;
    case N_BIN: case N_INDEX: case S_ASSERT: chk(n->a, s); chk(n->b, s); break;
    case N_SLICE: chk(n->a, s); chk(n->b, s); chk(n->c, s); break;
    case S_ASSIGN: chk_target(n->a, s); chk(n->b, s); break;
    case S_IF: chk(n->a, s); chks(n->body, s); chks(n->els, s); break;
    case S_FOR: chk(n->a, s); chk(n->b, s); chk(n->c, s); chks(n->body, s); break;
    case S_EACH: case S_WHILE: case S_WITH: chk(n->a, s); chks(n->body, s); break;
    case S_SUB: case S_FUNC: { const gnode *p; for (p = n->a; p; p = p->next) chk(p->a, s); } chks(n->body, s); break;   /* (defaults) */
    case S_EMIT: chk(n->a, s); break;
    default: break;
    }
}

static void free_ll(void)
{
    int i;
    for (i = 0; i < NLL; i++) { free(LL[i].s); free(LL[i].pc); }
    free(LL); LL = 0; NLL = 0;
    free((void *)SUBS); SUBS = 0; NSUBS = 0;
}
static gnode *statements(void)                     /* the script's top: every line to the end */
{
    gnode *h = 0, **t = &h;
    li = -1;
    while (next_line()) {
        if (LL[li].text) { *t = emit_line(); t = &(*t)->next; continue; }
        sp();
        if (at_eol()) continue;
        if (peek_kw("end") || peek_kw("next") || peek_kw("else") || peek_kw("elseif")) { int k = word_len(P); perr("this %.*s closes nothing that's open", k, P); }
        for (;;) {
            *t = statement();
            while (*t) t = &(*t)->next;
            if (op(":")) continue;
            if (!at_eol()) perr("the statement ends here: another on the same line goes after a :");
            break;
        }
    }
    return h;
}
gscript *gcs_read(const char *text, const char *file, int expr_only, char *err, int errsz)
{
    gscript *g = (gscript *)calloc(1, sizeof *g);
    int i;
    FILE_ = file; ERR = err; ERRSZ = errsz; err[0] = 0;
    TPL = expr_only == 2; RAWQ = 0;                  /* (2: a template, .GCT) */
    NODES = 0; in_func = in_loop = 0; top_level = 1; GROUP = 0;
    lines_of(text);
    SUBS = (const char **)malloc(sizeof(char *) * (NLL + 1)); NSUBS = 0; NALIAS = 0;
    g->file = file; g->lines = PL; g->nlines = NPL;
    if (setjmp(PJ)) { g->nodes = NODES; free_ll(); gcs_free(g); return 0; }
    if (!NLL) { NLL = 1; LL = (lline *)realloc(LL, sizeof(lline)); LL[0].s = (char *)calloc(1, 1); LL[0].len = 0; LL[0].pc = (piece *)calloc(1, sizeof(piece)); LL[0].npc = 1; }
    if (expr_only == 1) {
        li = 0; P0 = P = LL[0].s;
        g->body = expr();
        if (!at_eol()) perr("the expression ends here");
    } else {
        for (i = 0; i < NLL; i++) {                /* the subs and functions by name first: one may be called above it */
            if (LL[i].text) continue;
            li = i; P0 = P = LL[i].s; sp();
            if (kw("sub") || kw("function")) { sp(); if (word_len(P)) SUBS[NSUBS++] = name("a name"); }
            else if (kw("use")) {                  /* (and what a used script is called here: alias.sub 1, 2) */
                const char *a = strstr(P, " as ");
                if (!a) { const char *b = P; while (*b) { if ((b[0] | 32) == 'a' && (b[1] | 32) == 's' && b[2] == ' ' && b > P && b[-1] == ' ') { a = b - 1; break; } b++; } }
                if (a) { P = a + 4; sp(); if (word_len(P) && NALIAS < 8) ALIAS[NALIAS++] = name("a name"); }
            }
        }
        g->body = statements();
        {   nset s; s.v = 0; s.n = s.cap = 0; defined(g->body, &s); chks(g->body, &s); free((void *)s.v); }
    }
    g->nodes = NODES; NODES = 0;
    free_ll();
    return g;
}
void gcs_free(gscript *g)
{
    gnode *n, *x;
    int i;
    gdef *d, *e;
    if (!g) return;
    for (n = g->nodes; n; n = x) { x = n->all; gv_drop(&n->v); free(n); }
    for (i = 0; i < g->nlines; i++) free(g->lines[i]);
    free(g->lines);
    for (d = g->defs; d; d = e) { e = d->next; free(d); }
    free(g);
}
