/* FONTDIRTEST.C -- core/fontdir.c on its own: fontdirtest EXE says, for each face StarStereo 3.0 looks for, whether
   it was found (from the folders fontdir_init(EXE) sets: EXE's own, FONTS there, WINDIR's FONTS and SYSTEM), its name,
   its glyphs, and which of a few letters it has -- A, Ł, 节, 🌋 -- then lets each go (exp_font(-1 - k)) */
#include <stdio.h>
#include <string.h>
#include "export.h"

int (*exp_font)(int k, ttf_src *src);        /* (EXPORT.C's: here alone) */
long (*exp_icc)(unsigned char **icc);

int main(int argc, char **argv)
{
    static const unsigned long CP[] = { 0x41, 0x141, 0x8282, 0x1F30B };
    int k, j;
    fontdir_init(argc > 1 ? argv[1] : argv[0]);
    for (k = 0; k < EXP_NFONT; k++) {
        ttf_src src;
        ttf f;
        if (!exp_font(k, &src)) { printf("%d end\n", k); break; }
        if (!src.ctx || !ttf_open(&f, &src)) { printf("%d missing\n", k); continue; }
        printf("%d %s glyphs %u has", k, src.name, f.nglyphs);
        for (j = 0; j < 4; j++) printf(" %lX:%d", CP[j], ttf_glyph(&f, CP[j]) != 0);
        printf("\n");
        ttf_close(&f);
        exp_font(-1 - k, &src);
    }
    return 0;
}
