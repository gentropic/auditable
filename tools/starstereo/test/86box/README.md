# StarStereo on period machines, in 86Box

Timings on emulated hardware, unattended: nothing typed, nothing read off the screen. Each bench writes its tests
into a disk image, boots 86Box on it, waits for `END` in the image's `TIMES.TXT` (read from the host), and kills 86Box
by its process id. The times are the emulated machine's own clocks (the BIOS tick, 55 ms; Windows' GetTickCount).

| File | What |
|---|---|
| `bench86.mjs` | STAR19/STAR30 on a FreeDOS boot floppy: an XT, a 386DX/33 |
| `wfwbench.mjs` | STAR93 (Win32s) under Windows for Workgroups 3.11 on a 386DX/33, with STAR30's DOS baseline on the same disk first, and STAR93's own `STARLOG` |
| `make.mjs` | builds the little programs below with Open Watcom into `build/86box/` (both benches run it first) |
| `tick.c`, `tickc.c` | TICK.COM / TICKC.COM: the BIOS clock appended to `TIMES.TXT` with a label |
| `runner.c` | RUNNER.EXE: a Win16 shell (`SYSTEM.INI shell=`) that launches each test, times it, closes it, leaves Windows |
| `fat16.mjs` | reads and writes files in the hard-disk image (FAT16) |
| `getout.mjs` | copies other files out of the image |
| `cmos.mjs` | a CMOS for an AT-class machine, set as its setup would leave it |
| `asus386.nvr` | the 386's CMOS as its BIOS setup saved it (the bench fills in the disk's geometry and memory) |
| `snap2.ps1` | a screenshot of 86Box's window (`SHOTS=1`) |
| `U8.CSV` | data with Chinese, Polish, Portuguese text, for the Unicode tests |

## What is NOT here, and never will be

- **86Box's ROMs**: under `~/opt/86box` (86Box itself at `~/opt/86box/86Box.exe`).
- **The Windows disk image**: DOS 6.22 + Windows for Workgroups 3.11 + Win32s 1.30c, installed by hand from licensed
  media, at `~/opt/86box/vms/ss-wfw-base/c-active.img` (or `WFW_BASE=...`). The bench copies it fresh each run;
  the base is never booted.

## Running

```
node tools/starstereo/build.mjs                                   # the editions first
node tools/starstereo/test/86box/wfwbench.mjs 600 4096 kamb,modkamb
node tools/starstereo/test/86box/bench86.mjs 386dx33
```

`NODOS=1` leaves out the DOS baseline. Results land in `build/86box/` (`times-*.txt`, `w31_*` — what STAR93
wrote, including `w31_LOG.TXT`). Keep runs short: 86Box opens a window on the desktop.
