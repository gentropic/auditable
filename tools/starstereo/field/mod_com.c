/*
 * MOD_COM.C -- STAR19's `com`, as a module (MODAPI.H): measurements down a
 * cable from a field computer (an HP-48, a Psion, a laptop), COM1 or COM2 at
 * 9600 8N1, one measurement a line as `add` takes them. Its 6 000-byte buffer
 * is the module's own, so it takes memory only while a cable is being read.
 *
 * An 8250 keeps one character, so nothing slow may happen while they arrive:
 * the lines are kept as they come, and handed to the core (the `command`
 * service, as "add ...") only when the sender is done (Ctrl+Z) or you are (Esc).
 * No C library in a module: the BIOS and DOS are called directly.
 */
#include "modapi.h"

static char rx[6000];

unsigned bios14(unsigned ax, unsigned dx);               /* INT 14h, the serial port: AX in, AX out */
#pragma aux bios14 = "int 14h" __parm [__ax] [__dx] __value [__ax] __modify __exact [__ax];
unsigned dos21(unsigned ax);                             /* INT 21h with AH (and AL) only: AX out */
#pragma aux dos21 = "int 21h" __parm [__ax] __value [__ax] __modify __exact [__ax];

int __far __loadds mod_main(const mod_svc __far *svc, int port, void __far *arg)
{
    unsigned len = 0, i, from, ax, k;
    int lines = 0, c;
    char cmd[90];
    if (svc->version != MOD_VERSION || port < 1 || port > 2) return -1;
    bios14(0x00E3, port - 1);                            /* 9600, no parity, 1 stop, 8 bits */
    for (;;) {
        if (dos21(0x0B00) & 0xFF) {                      /* a key: Esc stops (an extended key's two halves read) */
            c = dos21(0x0800) & 0xFF;
            if (c == 0) dos21(0x0800); else if (c == 27) break;
        }
        ax = bios14(0x0300, port - 1);
        if (!(ax & 0x0100)) continue;                    /* no character waiting */
        ax = bios14(0x0200, port - 1);
        if (ax & 0x8000) continue;                       /* (a time-out, or a line error) */
        if ((ax & 0xFF) == 26) break;                    /* Ctrl+Z: the sender is done */
        if (len < sizeof rx - 1) rx[len++] = (char)ax;
        else break;
    }
    rx[len] = 0;
    for (i = from = 0; i <= len; i++) {                  /* now the lines, at leisure */
        if (i < len && rx[i] != '\r' && rx[i] != '\n') continue;
        rx[i] = 0;
        if (i > from && rx[from] != ';' && rx[from] != '#') {
            cmd[0] = 'a'; cmd[1] = 'd'; cmd[2] = 'd'; cmd[3] = ' ';
            for (k = 0; k < 80 && rx[from + k]; k++) cmd[4 + k] = rx[from + k];
            cmd[4 + k] = 0;
            if (S_COMMAND(svc, cmd) > 0) lines++;
        }
        from = i + 1;
    }
    if (arg) *(int __far *)arg = len >= sizeof rx - 1;   /* the buffer filled */
    return lines;
}
