/*
 * MDRTF.C -- Markdown to RTF (MDRTF.H says which Markdown). Line by line, one block open at a time: a paragraph or a
 * list item gathers its lines (a heading underlined below it is known only then), a code block writes its lines as
 * they come. Emphasis is switched with \b and \b0, \i and \i0 -- never braces -- so a stray mark can't unbalance the
 * document: at a block's end both are off again.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fileio.h"
#include "mdrtf.h"

#define LINE 1024
#define BUF  6000

static FILE *out;
static const char *picdir;
static char buf[BUF];                                    /* the open paragraph's or item's text: lines joined */
static int blen;
enum { B_NONE, B_PARA, B_ITEM, B_CODE };
static int state, code_blanks, ord_num, after_list;    /* after_list: the last block was a list's item (room above the next) */

static void raw(const char *s) { fputs(s, out); }

/* ---- characters ---- */
static void put_cp(long cp)                              /* one character, as RTF has it */
{
    static const long U[] = { 0x20AC, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152,
        0x017D, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x017E, 0x0178 };
    static const unsigned char A[] = { 0x80, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8A, 0x8B, 0x8C,
        0x8E, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0x9B, 0x9C, 0x9E, 0x9F };
    int k;
    if (cp == '\\' || cp == '{' || cp == '}') { fputc('\\', out); fputc((int)cp, out); return; }
    if (cp < 0x80) { fputc((int)cp, out); return; }
    if (cp <= 0xFF) { fprintf(out, "\\'%02x", (unsigned)cp); return; }
    for (k = 0; k < (int)(sizeof U / sizeof U[0]); k++) if (U[k] == cp) { fprintf(out, "\\'%02x", (unsigned)A[k]); return; }
    if (cp > 0xFFFF) {                                   /* (past the BMP, an emoji: its UTF-16 pair, each half a \u) */
        long hi = 0xD800L + ((cp - 0x10000L) >> 10), lo = 0xDC00L + ((cp - 0x10000L) & 0x3FF);
        fprintf(out, "\\u%ld?\\u%ld?", hi - 65536L, lo - 65536L);
        return;
    }
    fprintf(out, "\\u%ld?", cp > 32767 ? cp - 65536L : cp);   /* (\uc1: one byte of fallback, '?') */
}
/* the character at s (UTF-8 if it is, else a 1252 byte); how many bytes it took */
static int get_cp(const unsigned char *s, long *cp)
{
    int n, k;
    if (s[0] < 0x80) { *cp = s[0]; return 1; }
    n = s[0] >= 0xF0 && s[0] <= 0xF4 ? 4 : s[0] >= 0xE0 ? 3 : s[0] >= 0xC2 && s[0] < 0xE0 ? 2 : 0;
    if (n) {
        long v = s[0] & (n == 2 ? 0x1F : n == 3 ? 0x0F : 0x07);
        for (k = 1; k < n && (s[k] & 0xC0) == 0x80; k++) v = (v << 6) | (s[k] & 0x3F);
        if (k == n && !(n == 3 && v < 0x800) && !(n == 4 && (v < 0x10000L || v > 0x10FFFFL))) { *cp = v; return n; }
    }
    *cp = s[0];                                          /* (not UTF-8: the byte, as Windows' code page) */
    return 1;
}
static void put_text(const char *s, int n)               /* characters as they are */
{
    const unsigned char *p = (const unsigned char *)s, *e = p + n;
    long cp;
    while (p < e) p += get_cp(p, &cp), put_cp(cp);
}

/* ---- inline: escapes, code spans, emphasis; a '\n' in the text is a line break ---- */
static int is_punct(int c) { return c > 32 && c < 127 && !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')); }
static int is_space(int c) { return c == 0 || c == ' ' || c == '\n' || c == '\t'; }
static int is_alnum(int c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (unsigned char)c >= 0x80; }
/* a closing run of n c's later in s..e: one that follows a non-blank */
static int closes_later(const char *s, const char *e, char c, int n)
{
    for (; s < e; s++) {
        if (*s == '\\' && s + 1 < e) { s++; continue; }
        if (*s == c && !is_space(s[-1])) {
            int r = 0;
            while (s + r < e && s[r] == c) r++;
            if (r >= n && (c != '_' || s + r >= e || !is_alnum(s[r]))) return 1;
            s += r - 1;
        }
    }
    return 0;
}
static void put_inline(const char *s, int n)
{
    const char *e = s + n, *p = s;
    int bold = 0, ital = 0;
    while (p < e) {
        char c = *p;
        if (c == '\\' && p + 1 < e && is_punct((unsigned char)p[1])) { put_cp((unsigned char)p[1]); p += 2; continue; }
        if (c == '\n') { raw("\\line "); p++; continue; }
        if (c == '`') {
            int r = 0;
            const char *q;
            while (p + r < e && p[r] == '`') r++;
            for (q = p + r; q < e; q++) {                /* the closing run of as many backticks */
                int k = 0;
                while (q + k < e && q[k] == '`') k++;
                if (k == r) break;
                if (k) q += k - 1;
            }
            if (q < e) {
                const char *a = p + r, *b = q;
                if (b - a >= 2 && *a == ' ' && b[-1] == ' ') a++, b--;
                raw("{\\f2 "); put_text(a, (int)(b - a)); raw("}");
                p = q + r; continue;
            }
            put_text(p, r); p += r; continue;
        }
        if (c == '*' || c == '_') {
            int r = 0, left, right;
            while (p + r < e && p[r] == c) r++;
            left = p + r < e && !is_space((unsigned char)p[r]);
            right = p > s && !is_space((unsigned char)p[-1]);
            if (c == '_') { left = left && !(p > s && is_alnum((unsigned char)p[-1])); right = right && !(p + r < e && is_alnum((unsigned char)p[r])); }
            while (r > 0) {                              /* (a run of three: bold, then italic) */
                int take = r >= 2 ? 2 : 1;
                int *on = take == 2 ? &bold : &ital;
                if (*on && right) { raw(take == 2 ? "\\b0 " : "\\i0 "); *on = 0; }
                else if (!*on && left && closes_later(p + r, e, c, take)) { raw(take == 2 ? "\\b " : "\\i "); *on = 1; }
                else { put_text(p, take); }
                p += take; r -= take;
            }
            continue;
        }
        {   long cp; int k = get_cp((const unsigned char *)p, &cp);
            if (p + k > e) k = (int)(e - p);
            put_cp(cp); p += k; }
    }
    if (bold || ital) raw("\\b0\\i0 ");
}

/* ---- blocks ---- */
static void add_line(const char *s)                      /* a line to the open paragraph or item */
{
    int n = (int)strlen(s), hard = 0;
    while (n && s[n - 1] == ' ') { n--; hard++; }
    if (blen && buf[blen - 1] != '\n' && blen < BUF - 1) buf[blen++] = ' ';   /* (after a break: no space) */
    while (*s == ' ' && n) s++, n--;
    if (n && s[n - 1] == '\\') { n--; hard = 2; }      /* (a backslash at the end: a break, as two spaces are) */
    if (blen + n >= BUF - 2) n = BUF - 2 - blen;
    if (n > 0) { memcpy(buf + blen, s, (size_t)n); blen += n; }
    if (hard >= 2 && blen < BUF - 1) buf[blen++] = '\n';
    buf[blen] = 0;
}
static void trim_break(void) { while (blen && (buf[blen - 1] == '\n' || buf[blen - 1] == ' ')) blen--; buf[blen] = 0; }
static void heading(int level, const char *s, int n)
{
    static const char *const SZ[] = { "\\fs36", "\\fs30", "\\fs26", "\\fs24", "\\fs22", "\\fs22" };
    after_list = 0;
    raw("\\pard\\plain\\f1\\b"); raw(SZ[level - 1]); raw(level == 1 ? "\\sb120\\sa240\\keepn " : "\\sb240\\sa120\\keepn ");
    put_inline(s, n); raw("\\par\n");
}
static void close_block(void)
{
    if (state == B_PARA) {
        trim_break();
        raw(after_list ? "\\pard\\plain\\f0\\fs22\\sb120\\sa120 " : "\\pard\\plain\\f0\\fs22\\sa120 "); put_inline(buf, blen); raw("\\par\n");
    } else if (state == B_ITEM) {
        trim_break();
        raw("\\pard\\plain\\f0\\fs22\\fi-300\\li600\\tx600\\sa60 ");
        if (ord_num) fprintf(out, "%d.", ord_num); else raw("\\'95");
        raw("\\tab "); put_inline(buf, blen); raw("\\par\n");
    } else if (state == B_CODE) raw("\\par\n");
    if (state != B_NONE) after_list = state == B_ITEM;
    state = B_NONE; blen = 0; buf[0] = 0; code_blanks = 0;
}
static void rule(void) { after_list = 0; raw("\\pard\\plain\\brdrb\\brdrs\\brdrw10\\brsp40\\sa120\\fs8\\par\n"); }

/* a picture: a Windows metafile (placeable: its size in its header) put in as \wmetafile8 */
static void picture(const char *alt, int altn, const char *name, int namen)
{
    char path[300];
    FILE *f;
    unsigned char h[22];
    long w = 0, hgt = 0, inch = 0, c;
    int k = 0;
    if ((int)strlen(picdir) + namen >= (int)sizeof path) namen = 0;
    sprintf(path, "%s%.*s", picdir, namen, name);
    if (!namen || !(f = file_open(path, "rb"))) {            /* (no picture: the caption and the name, as text) */
        raw("\\pard\\plain\\f0\\fs22\\sa120\\i [picture not found: "); put_text(name, namen); raw("]\\i0\\par\n");
        return;
    }
    if (fread(h, 1, 22, f) == 22 && h[0] == 0xD7 && h[1] == 0xCD && h[2] == 0xC6 && h[3] == 0x9A) {   /* the placeable header: the box, units per inch */
        long l = (short)(h[6] | h[7] << 8), t = (short)(h[8] | h[9] << 8), r = (short)(h[10] | h[11] << 8), b = (short)(h[12] | h[13] << 8);
        inch = h[14] | h[15] << 8;
        w = r - l; hgt = b - t;
    } else fseek(f, 0L, SEEK_SET);
    if (inch <= 0 || w <= 0 || hgt <= 0) { inch = 1440; w = 5760; hgt = 5760; }   /* (no header: four inches square) */
    raw("\\pard\\plain\\qc\\sb120\\sa60\\keepn ");
    fprintf(out, "{\\pict\\wmetafile8\\picw%ld\\pich%ld\\picwgoal%ld\\pichgoal%ld\n", w * 2540L / inch, hgt * 2540L / inch, w * 1440L / inch, hgt * 1440L / inch);
    while ((c = fgetc(f)) != EOF) { fprintf(out, "%02x", (unsigned)c); if (++k == 39) { fputc('\n', out); k = 0; } }
    fclose(f);
    raw("}\\par\n");
    if (altn) { raw("\\pard\\plain\\qc\\f0\\fs20\\i\\sa200 "); put_inline(alt, altn); raw("\\i0\\par\n"); }
}

static int count_indent(const char *s, const char **rest)
{
    int n = 0;
    for (; *s == ' ' || *s == '\t'; s++) n += *s == '\t' ? 4 - n % 4 : 1;
    *rest = s;
    return n;
}
static int is_rule(const char *s)                        /* three or more of one of - * _, spaces between */
{
    char c = *s;
    int k = 0;
    if (c != '-' && c != '*' && c != '_') return 0;
    for (; *s; s++) { if (*s == c) k++; else if (*s != ' ' && *s != '\t') return 0; }
    return k >= 3;
}
static int setext(const char *s)                         /* an underline: 1 for =, 2 for -, else 0 */
{
    char c = *s;
    if (c != '=' && c != '-') return 0;
    while (*s == c) s++;
    while (*s == ' ' || *s == '\t') s++;
    return *s ? 0 : c == '=' ? 1 : 2;
}
/* a list item's marker: what follows it (0: not one); *num its number (0 a bullet) */
static const char *item(const char *s, int *num)
{
    if ((*s == '-' || *s == '*' || *s == '+') && (s[1] == ' ' || s[1] == '\t' || !s[1])) { *num = 0; return s[1] ? s + 2 : s + 1; }
    if (*s >= '0' && *s <= '9') {
        long v = 0;
        int d = 0;
        for (; *s >= '0' && *s <= '9' && d < 9; s++, d++) v = v * 10 + (*s - '0');
        if ((*s == '.' || *s == ')') && (s[1] == ' ' || s[1] == '\t' || !s[1])) { *num = v ? (int)v : 1; return s[1] ? s + 2 : s + 1; }
    }
    return 0;
}
/* a picture line: ![alt](name), nothing else on it */
static int pic_line(const char *s, const char **alt, int *altn, const char **name, int *namen)
{
    const char *a, *b;
    if (s[0] != '!' || s[1] != '[' || !(a = strchr(s + 2, ']')) || a[1] != '(' || !(b = strchr(a + 2, ')'))) return 0;
    { const char *t = b + 1; while (*t == ' ' || *t == '\t') t++; if (*t) return 0; }
    *alt = s + 2; *altn = (int)(a - s - 2);
    *name = a + 2; *namen = (int)(b - a - 2);
    while (*namen && **name == ' ') (*name)++, (*namen)--;
    while (*namen && (*name)[*namen - 1] == ' ') (*namen)--;
    return 1;
}

static void line(char *l)
{
    const char *s, *t, *alt, *name;
    int ind, lvl, num, altn, namen;
    { size_t n = strlen(l); while (n && (l[n - 1] == '\n' || l[n - 1] == '\r')) l[--n] = 0; }
    ind = count_indent(l, &s);
    if (!*s) {                                           /* a blank line */
        if (state == B_CODE) { code_blanks++; return; }
        close_block();
        return;
    }
    if (state == B_CODE) {
        if (ind >= 4) {
            const char *c = l;
            int col = 0;
            for (; col < 4 && (*c == ' ' || *c == '\t'); c++) col += *c == '\t' ? 4 - col % 4 : 1;
            for (; code_blanks; code_blanks--) raw("\\line\n");
            raw("\\line\n"); put_text(c, (int)strlen(c));
            return;
        }
        close_block();
    }
    if (state == B_PARA && ind < 4 && (lvl = setext(s)) != 0) {   /* the paragraph was a heading */
        trim_break();
        heading(lvl, buf, blen);
        state = B_NONE; blen = 0;
        return;
    }
    if (ind >= 4 && state != B_PARA && state != B_ITEM) {         /* code: as it is */
        const char *c = l;
        int col = 0;
        close_block();
        for (; col < 4 && (*c == ' ' || *c == '\t'); c++) col += *c == '\t' ? 4 - col % 4 : 1;
        raw(after_list ? "\\pard\\plain\\f2\\fs18\\li360\\sb120\\sa120\\keep " : "\\pard\\plain\\f2\\fs18\\li360\\sa120\\keep "); put_text(c, (int)strlen(c));
        state = B_CODE;
        return;
    }
    if (ind < 4 && *s == '#') {                          /* # .. ###### */
        for (t = s, lvl = 0; *t == '#'; t++) lvl++;
        if (lvl <= 6 && (!*t || *t == ' ' || *t == '\t')) {
            const char *e;
            close_block();
            while (*t == ' ' || *t == '\t') t++;
            e = t + strlen(t);
            while (e > t && (e[-1] == ' ' || e[-1] == '\t')) e--;
            { const char *h = e; while (h > t && h[-1] == '#') h--; if (h == t || h[-1] == ' ' || h[-1] == '\t') { e = h; while (e > t && (e[-1] == ' ' || e[-1] == '\t')) e--; } }
            heading(lvl, t, (int)(e - t));
            return;
        }
    }
    if (ind < 4 && is_rule(s)) { close_block(); rule(); return; }
    if (ind < 4 && state != B_PARA && pic_line(s, &alt, &altn, &name, &namen)) { close_block(); picture(alt, altn, name, namen); return; }
    if (ind < 4 && (t = item(s, &num)) != 0) {
        int prev = state == B_ITEM ? ord_num : -1;
        close_block();
        state = B_ITEM; ord_num = num && prev > 0 ? prev + 1 : num;
        add_line(t);
        return;
    }
    if (state == B_PARA || state == B_ITEM) { add_line(s); return; }   /* (a continuation; lazy, as Markdown allows) */
    state = B_PARA; blen = 0;
    add_line(s);
}

int md_to_rtf(FILE *in, FILE *o, const char *dir)
{
    static char l[LINE];
    out = o; picdir = dir ? dir : "";
    state = B_NONE; blen = 0; code_blanks = 0; ord_num = 0; after_list = 0;
    raw("{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1{\\fonttbl{\\f0\\froman Times New Roman;}{\\f1\\fswiss Arial;}{\\f2\\fmodern Courier New;}}\n");
    raw("\\margl1080\\margr1080\\margt1080\\margb1080\n");
    while (fgets(l, sizeof l, in)) {
        if (!strchr(l, '\n') && !feof(in)) {             /* (a line longer than the buffer: the rest, dropped) */
            int c;
            while ((c = fgetc(in)) != EOF && c != '\n') ;
        }
        line(l);
    }
    close_block();
    raw("}\n");
    return !ferror(out);
}

int md_file_to_rtf(const char *inpath, const char *outpath, char *msg)
{
    char op[300], dir[300];
    FILE *in, *o;
    const char *b = inpath, *p;
    int ok;
    for (p = inpath; *p; p++) if (*p == '/' || *p == '\\' || *p == ':') b = p + 1;
    sprintf(dir, "%.*s", (int)(b - inpath) < 290 ? (int)(b - inpath) : 290, inpath);
    if (!outpath || !*outpath) {
        const char *dot = strrchr(b, '.');
        sprintf(op, "%.*s.RTF", (int)((dot ? dot : b + strlen(b)) - inpath) < 290 ? (int)((dot ? dot : b + strlen(b)) - inpath) : 290, inpath);
        outpath = op;
    }
    if (!(in = file_open(inpath, "r"))) { sprintf(msg, "can't read %.100s", inpath); return 0; }   /* (msg: 120 bytes will do) */
    if (!(o = file_open(outpath, "wb"))) { fclose(in); sprintf(msg, "can't write %.100s", outpath); return 0; }
    ok = md_to_rtf(in, o, dir);
    fclose(in);
    if (fclose(o) || !ok) { sprintf(msg, "couldn't write %.100s", outpath); return 0; }
    sprintf(msg, "made %.50s from %.50s", outpath, inpath);
    return 1;
}
