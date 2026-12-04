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

## Driven tests (checked, not only timed)

A `RUN.TXT` line may end `|!step;step;...`. When it does, `RUNNER.EXE` drives the program and logs what it meets as
`A label ...` lines. When the run is over, `wfwbench.mjs` checks those lines and the files on the disk image. The
steps are documented at the top of `runner.c`:
- **wait** / **calm**: wait for a window, or for the program to go idle;
- **cmd**: post a menu item;
- **exec**: start a program;
- **save**: fill in the common dialog;
- **box**: answer a box, logging its words;
- **nobox** / **close**: check that no box appears, or close a window.

```
NODOS=1 node tools/starstereo/test/86box/wfwbench.mjs 1500 4096 deep,png,savepic,setup,setup2
```

| Test | What is checked |
|---|---|
| `deep` | GCS calls 196 deep answered; a call without end stopped at 200, saying so (Win32s' stack) |
| `png` | `png` FILE from a script: the net, Kalsbeek's contours, the rose as figure 2. Each must be a whole PNG (every CRC, every pixel byte). `png BIG 2000 1400` on 4 MB is refused, saying why |
| `savepic` | File > Save the net as a picture in Windows 3.1's own dialog, in a folder named `SAVE.PIC`: A with PNG → `A.PNG`; B with Bitmap → `B.BMP`; `C.PNG` with Bitmap → `C.PNG`; A again → "A.png is there already", answered No, then Yes |
| `setup` | `SETUP.EXE` from the 1.44 MB set's disk 1, in **B:** (in A: the BIOS would boot from it). Its dialog is OK'd and Program Manager is running for the group. Disk 2's question is Cancelled: 86Box can't change a floppy from here |
| `setup2` | Setup's second step (`/INSTALL-FROM`, all five of the dialog's choices) on disk 2's files, read off its image into `C:\BENCH\DISK2`. Then every file of both disks must be in `C:\STAR93` byte for byte (`STAR93.INI` only present: StarStereo, started after, keeps its settings there); a group in `PROGMAN.INI`; nothing Setup "couldn't" do |

Two things learned getting there:
- **The common dialog's name has to be typed.** Windows 3.1's dialog under Win32s ignores a name set with
  `SetWindowText`, even one marked modified: it saved as its own `NET.PNG`, while the box read back the name we set.
  So the runner types it, one `WM_CHAR` at a time. Read from another task, the box's text is no guide either way.
- **An OK-only message box's one button has id 2 there, not `IDOK`.** The runner presses whatever id it has.
