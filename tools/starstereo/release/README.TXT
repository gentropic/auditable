                              StarStereo
                stereonets for structural geology, revised release
              (c) 1989-2007 Geoscientific Chaos Union

  StarStereo puts the orientations you measure where you can see them: joints
  and bedding, faults and their slips, fold axes, the planes logged down a
  drill core. On the net they fall into sets and girdles, and StarStereo turns
  those into numbers you can defend -- means and their cones, sets and their
  spreads, the stress that slipped the faults, the blocks a slope will lose.

  (NOTE2026.TXT says what this program really is. Please read it too.)


  WHAT IS ON THE DISK

    STAR93.EXE    StarStereo 93 for Windows: the full program
    STAR30.EXE    StarStereo 3.0 for DOS: a 386 or better, VGA
    STAR19.EXE    StarStereo 1.9, the Field Edition: any PC, from an 8086
      HELP.MOD COM.MOD EXPORT.MOD   (the Field Edition's parts: beside it)
    SETUP.EXE     puts StarStereo in a folder, with a group (Windows)
    INSTALL.BAT   the same, for DOS
    STAR93.INI    StarStereo 93's settings, empty (see SETTINGS, below)
    *.CSV         the sample data the guide works through
    *.GCS *.GCT   the guide's scripts and its report template; KAPPA, FOLDAXIS,
                  MIXSETS and SAMPLE make their own data (Chapter 14)
    PACKING.LST   what is on which disk (Setup reads it)
    README.TXT    this
    README19.TXT  the Field Edition's own
    NOTE2026.TXT  what this program is
    LICENSE.TXT   the terms (MIT)
    REGISTER.TXT  the registration form: fill it in and send it by mail

  A set of more than one disk says, in PACKING.LST, what is on each. The
  1.44 MB and 1.2 MB sets are two disks: Windows on the first (StarStereo 93,
  Setup), DOS on the second (3.0 and 1.9); the samples and scripts on both.
  The 2.88 MB disk holds everything. The 720 KB disk holds the DOS editions
  alone -- 3.0 and 1.9, without STAR93.EXE and SETUP.EXE.

  There are also disks that start a PC: put one in drive A: and start the
  machine (or an emulator) from it, and StarStereo runs, with no DOS needed
  on the machine. Each carries one program: a 1.44 MB disk with StarStereo
  93 (started from the disk it runs as 1.9 -- there is no Windows -- and in
  Windows the same disk is the full program), a 1.44 MB disk with
  StarStereo 3.0, and the Field Edition's 360 KB disk. What starts them is
  FreeDOS, whose files -- KERNEL.SYS, COMMAND.COM, AUTOEXEC.BAT -- are on
  them too. FREEDOS.TXT says what FreeDOS is, and where its source is.


  WHAT IT NEEDS

    StarStereo 93   Windows 3.1 or Windows for Workgroups 3.11 with Win32s
                    1.30c (Microsoft's; install it first), or Windows 95 and
                    every Windows since. 800 by 600 is comfortable.
    StarStereo 3.0  a 386 or better with VGA, MS-DOS (it brings its own
                    DOS extender).
    StarStereo 1.9  any PC from an 8086, DOS 2.11 or later; 96 KB of free
                    memory draws a net with contours. CGA, Hercules, EGA,
                    MCGA, VGA, a text screen, the PC-98, or a teletype.

  None of them needs a maths coprocessor, and none uses one: StarStereo does
  its arithmetic in whole numbers, so every machine gets exactly the same
  answers.

  STAR93.EXE carries the Field Edition inside it: started where there is no
  Windows -- at the DOS prompt, from a boot floppy -- it is StarStereo 1.9.


  INSTALLING

  Nothing needs installing. Each program is one file, which runs from wherever
  it is: the disk, a folder, a USB stick.

  For a folder and a group of its own on Windows, run SETUP.EXE (Windows 3.1:
  File > Run in Program Manager, A:\SETUP). It asks where, copies the files,
  and makes a group -- in Program Manager, or, on later Windows, in the Start
  menu. On Windows 2000 and later it also puts StarStereo in the list of
  programs Windows can remove; "Remove StarStereo" in its group does the same.

  On DOS, INSTALL.BAT copies the files to a directory; from the disk's drive:

      A:
      INSTALL C:\STEREO


  STARTING

    Windows:  STAR93.EXE, or StarStereo 93 in its group.
    DOS:      STAR30 JOINTS.CSV    or    STAR19 JOINTS.CSV

  JOINTS.CSV is the road cut the guide's first chapters work through: 195
  joints, three sets and a scatter. Open it, and choose Contours on the Plot
  menu.


  SETTINGS

  StarStereo 93 keeps its settings in STAR93.INI. If one is beside STAR93.EXE
  -- the disk carries an empty one -- it uses that, and writes nothing
  anywhere else on the computer. Without one beside it, it keeps them in your
  profile (Windows 2000 on) or in the Windows directory.


  THE GUIDE

  StarStereo's User's Guide, every screen and every command, is a separate
  download from the same place as these disks, as a PDF.


  SCRIPTS, AND OTHER PROGRAMS

  Any analysis can be written down as a GCS script and run again (Chapter 14
  of the guide). STAR93 /PIPE and STAR30 /PIPE take commands on their input,
  a line at a time, and answer on their output, so another program can drive
  them.
