/*
 * RUNIN.C -- a small machine, made on a big one: RUNIN.COM holds memory until
 * exactly the amount asked for is free, then runs a program in what is left.
 * So "does StarStereo 1.9 fit a 128 KB PCjr?" is a test DOSBox and the QEMU box
 * can run, not a hope.
 *
 *   RUNIN                      how much is free (the largest block), in KB
 *   RUNIN 85 STAR19 ...        85 KB free, then STAR19 ... in it
 *
 * A 128 KB PCjr running PC DOS 2.10 has about 85 KB left for a program in text
 * or 4-colour modes (DOS and COMMAND.COM about 25 KB; the PCjr's video memory,
 * 16 KB, comes out of the same RAM), about 70 KB in its 16-colour modes (32 KB
 * of video). Those are estimates: there is no PC DOS 2.10 here to measure.
 */
#include <stdio.h>
#include <stdlib.h>
#include <process.h>
#include <dos.h>

static unsigned largest(void)                           /* the largest free block, in paragraphs */
{
    unsigned seg, max = 0;
    if (_dos_allocmem(0xFFFF, &seg)) max = seg; else { _dos_freemem(seg); max = 0xFFFF; }
    return max;
}

int main(int argc, char **argv)
{
    unsigned have = largest(), want, seg, hold;
    int r;
    if (argc < 2) { printf("%u KB free (the largest block)\n", have / 64); return 0; }
    want = (unsigned)atoi(argv[1]) * 64;
    if (argc < 3 || !want) { printf("RUNIN KB PROGRAM [ARGUMENTS]\n"); return 1; }
    /* the program's environment copy and its memory block's header come out of what is free too: hold back just
       enough that `want` is what DOS can still give it */
    hold = have > want + 16 ? have - want - 16 : 0;
    if (hold && _dos_allocmem(hold, &seg)) { printf("RUNIN: can't hold %u KB\n", hold / 64); return 1; }
    printf("RUNIN: %u KB free for %s\n", largest() / 64, argv[2]);
    r = spawnvp(P_WAIT, argv[2], (const char * const *)(argv + 2));
    if (r == -1) printf("RUNIN: %s didn't start (not enough memory?)\n", argv[2]);
    if (hold) _dos_freemem(seg);
    return r == -1 ? 1 : r;
}
