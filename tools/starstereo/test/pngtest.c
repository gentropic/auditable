/* PNGTEST.C -- core/deflate.c and core/png.c run on files node makes (test/pngtest.mjs checks what comes out):
     pngtest z IN OUT                     IN deflated (zlib) into OUT
     pngtest p8 RAW PAL W H OUT           W x H one-byte pixels, a palette of PAL's size / 3 colours
     pngtest rgb RAW W H BGR UP OUT [STRIDE]  W x H three-byte pixels (rows of W * 3 bytes, or STRIDE), blue first /
                                          bottom row first */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "deflate.h"
#include "png.h"

static unsigned char *slurp(const char *p, long *n)
{
    FILE *f = fopen(p, "rb");
    unsigned char *b;
    if (!f) { fprintf(stderr, "can't read %s\n", p); exit(2); }
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    b = (unsigned char *)malloc((size_t)*n + 1);
    if (*n && fread(b, 1, (size_t)*n, f) != (size_t)*n) exit(2);
    fclose(f);
    return b;
}
static void to_file(void *ctx, const unsigned char *p, unsigned n) { fwrite(p, 1, n, (FILE *)ctx); }
int main(int argc, char **argv)
{
    long n, np;
    unsigned char *b;
    FILE *f;
    if (argc == 4 && !strcmp(argv[1], "z")) {        /* in pieces of varied sizes, as a picture's rows come */
        defl *z;
        long i = 0, step = 1;
        b = slurp(argv[2], &n);
        f = fopen(argv[3], "wb");
        if (!f || !(z = defl_new(to_file, f))) return 2;
        while (i < n) { long k = n - i < step ? n - i : step; defl_write(z, b + i, (unsigned long)k); i += k; step = step * 7 % 70001 + 1; }
        defl_end(z);
        return fclose(f) != 0;
    }
    if (argc == 7 && !strcmp(argv[1], "p8")) {
        unsigned char *pal = slurp(argv[3], &np);
        int w = atoi(argv[4]), h = atoi(argv[5]), ok;
        b = slurp(argv[2], &n);
        if (!(f = fopen(argv[6], "wb"))) return 2;
        ok = png_write8(f, w, h, b, w, pal, (int)(np / 3));
        return fclose(f) != 0 || !ok;
    }
    if ((argc == 8 || argc == 9) && !strcmp(argv[1], "rgb")) {    /* (a 9th: the stride, a DIB's rows padded to 4) */
        int w = atoi(argv[3]), h = atoi(argv[4]), ok;
        b = slurp(argv[2], &n);
        if (!(f = fopen(argv[7], "wb"))) return 2;
        ok = png_write_rgb(f, w, h, b, argc == 9 ? atol(argv[8]) : (long)w * 3, atoi(argv[5]), atoi(argv[6]));
        return fclose(f) != 0 || !ok;
    }
    fprintf(stderr, "pngtest z IN OUT | p8 RAW PAL W H OUT | rgb RAW W H BGR UP OUT\n");
    return 2;
}
