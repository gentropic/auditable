/* TTFTEST.C -- core/ttf.c on its own: ttftest FONT TEXT OUT reads FONT (a .TTF, or a .TTC's first face), takes the
   characters of the file TEXT (UTF-8: a command line is the code page's) into a subset, says for each its glyph, its new number and advance, the font's embedding
   permission and each glyph's outline (moves, lines, curves), and writes the subset to OUT */
#include <stdio.h>
#include <stdlib.h>
#include "ttf.h"

static int nm, nl, nq, nc;
static void mv(void *c, long x, long y) { (void)c; (void)x; (void)y; nm++; }
static void ln(void *c, long x, long y) { (void)c; (void)x; (void)y; nl++; }
static void qd(void *c, long a, long b, long x, long y) { (void)c; (void)a; (void)b; (void)x; (void)y; nq++; }
static void cl(void *c) { (void)c; nc++; }

int main(int argc, char **argv)
{
    ttf_src src;
    ttf f;
    ttf_pen pen;
    const unsigned char *p;
    static unsigned char text[4096];
    size_t tn;
    unsigned char *sub;
    unsigned long len;
    FILE *o;
    if (argc < 4) { puts("ttftest FONT TEXT OUT"); return 2; }
    if (!(o = fopen(argv[2], "rb"))) { puts("no text"); return 1; }
    tn = fread(text, 1, sizeof text - 1, o); fclose(o); text[tn] = 0;
    if (!ttf_file_src(&src, argv[1])) { puts("no font"); return 1; }
    if (!ttf_open(&f, &src)) { puts("not a TrueType font we read"); return 1; }
    printf("font %s em %u glyphs %u embed %d fstype %04X\n", src.name, f.em, f.nglyphs, ttf_embed(&f), f.fstype);
    pen.ctx = 0; pen.move = mv; pen.line = ln; pen.quad = qd; pen.close = cl;
    for (p = text; *p; ) {
        unsigned long cp = *p;
        int k = cp < 0x80 ? 1 : cp >= 0xF0 ? 4 : cp >= 0xE0 ? 3 : 2, j;
        if (k > 1) cp &= k == 2 ? 0x1F : k == 3 ? 0x0F : 0x07;
        for (j = 1; j < k && p[j]; j++) cp = cp << 6 | (p[j] & 0x3F);
        p += k;
        nm = nl = nq = nc = 0;
        ttf_outline(&f, ttf_glyph(&f, cp), &pen);
        printf("char %lX glyph %u new %u advance %u outline %d %d %d %d\n", cp, ttf_glyph(&f, cp), ttf_use(&f, cp),
               ttf_advance(&f, ttf_glyph(&f, cp)), nm, nl, nq, nc);
    }
    if (!(sub = ttf_subset(&f, &len))) { puts("no subset"); return 1; }
    printf("subset %u glyphs %lu bytes\n", f.nsub, len);
    { unsigned k; for (k = 0; k < f.nsub; k++) printf("map %u %u %lX\n", k, f.sub_old[k], f.sub_cp[k]); }
    if (!(o = fopen(argv[3], "wb"))) return 1;
    fwrite(sub, 1, (size_t)len, o);
    fclose(o);
    free(sub);
    ttf_close(&f);
    ttf_file_close(&src);
    return 0;
}
