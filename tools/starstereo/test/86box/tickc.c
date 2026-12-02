/* TICK.COM -- the BIOS clock (18.2 ticks a second, INT 1Ah) appended to A:\TIMES.TXT with a label:
 *   TICK label        writes "label <ticks>"
 * so a batch file can time what runs between two TICKs on the emulated machine's own clock. */
#include <stdio.h>
#include <dos.h>

int main(int argc, char **argv)
{
    union REGS r;
    unsigned long t;
    FILE *f;
    r.h.ah = 0;
    int86(0x1A, &r, &r);
    t = ((unsigned long)r.x.cx << 16) | r.x.dx;
    f = fopen("C:\\BENCH\\TIMES.TXT", "a");
    if (!f) return 1;
    fprintf(f, "%s %lu\n", argc > 1 ? argv[1] : "-", t);
    fclose(f);
    return 0;
}
