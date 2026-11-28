/*
 * MORE.C -- MORE.COM, a screen at a time, as DOS 6's:
 *
 *   MORE < README.TXT        TYPE README.TXT | MORE        MORE README.TXT
 *
 * DOSBox's shell has none, and TYPE alone scrolls a long file past. A 16-bit
 * .COM (tiny model): a pager needs no extender. Keys come from the BIOS (INT
 * 16h), not standard input -- that may be the file being shown.
 *   Space   the next screen      Enter  the next line      Q, Esc  stop
 */
#include <stdio.h>
#include <i86.h>

static int key(void) { union REGS r; r.h.ah = 0; int86(0x16, &r, &r); return r.h.al; }
static int rows(void)                                    /* the BIOS knows the screen's height (EGA and up) */
{
    unsigned char __far *p = (unsigned char __far *)MK_FP(0x40, 0x84);
    return *p >= 24 && *p < 60 ? *p + 1 : 25;
}
static int cols(void)
{
    unsigned short __far *p = (unsigned short __far *)MK_FP(0x40, 0x4A);
    return *p >= 40 && *p <= 132 ? *p : 80;
}

int main(int argc, char **argv)
{
    FILE *f = stdin;
    int c, col = 0, line = 0, page = rows() - 1, width = cols(), k;
    if (argc > 1) {
        if (argv[1][0] == '/' && argv[1][1] == '?') { puts("MORE [file]   or   command | MORE   or   MORE < file\nSpace: a screen  Enter: a line  Q: stop"); return 0; }
        f = fopen(argv[1], "r");
        if (!f) { printf("MORE: can't open %s\n", argv[1]); return 1; }
    }
    while ((c = getc(f)) != EOF) {
        if (c == '\r') continue;
        if (c == '\t') { do { putchar(' '); col++; } while (col % 8 && col < width); }
        else if (c != '\n') { putchar(c); col++; }
        if (c == '\n' || col >= width) {
            if (c == '\n' && col < width) putchar('\n');
            col = 0;
            if (++line >= page) {
                fputs("-- More --", stdout);
                fflush(stdout);
                k = key();
                fputs("\r          \r", stdout);
                if (k == 'q' || k == 'Q' || k == 27 || k == 3) return 0;
                line = k == '\r' ? page - 1 : 0;           /* Enter: one more line; anything else: a screen */
            }
        }
    }
    if (col) putchar('\n');
    return 0;
}
