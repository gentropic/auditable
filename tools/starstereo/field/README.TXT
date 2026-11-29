
                   StarStereo 1.9 -- Field Edition
           (c) 1989-1991 Geoscientific Chaos Union

  The last of the 1.x line, small enough for any PC that goes into the field:
  an 8086 with CGA, a Hercules portable, DOS 2 or later. It plots planes and
  lines on a stereonet, contours them, works out their statistics, prints the
  net, and takes measurements typed in, read from a file, or sent down a cable.


  WHAT IT NEEDS

    An 8086 or better, DOS 2.0 or later, 256 KB. Not only an IBM PC: any
    machine that runs MS-DOS. The best display there is is found by itself:

      CGA        640 x 200, two colours
      Hercules   720 x 348, two colours
      EGA        640 x 350, sixteen colours
      MCGA       640 x 480, two colours
      VGA        640 x 480, sixteen colours
      text       no graphics at all: the net in half blocks, the density shaded
      Olivetti   M24, AT&T 6300: 640 x 400, two colours (twice CGA's lines)
      Amstrad    PC1512: 640 x 200, sixteen colours
      PCjr       IBM PCjr (128 KB) and the Tandy 1000s that have it:
                 640 x 200, four colours
      PC-98      NEC's PC-9801 and its kin: 640 x 400, eight colours
      plain DOS  any other MS-DOS machine (a Rainbow, a Tandy 2000, an
                 Apricot...): the net in letters, printed as on a teletype,
                 a command a line. Nothing used but DOS itself.

    The net stays round on every one of them (a CGA pixel is 2.4 times as tall
    as it is wide; the net is drawn narrower by the same amount). If it looks
    oval, it is the monitor's height and width knobs.


  STARTING

      STAR19 [file] [/CGA|/HERC|/EGA|/MCGA|/VGA|/TEXT|/PC98|/TTY|/OLI|/AMS|/JR]
             [/WULFF] [/KAMB|/PCT] [/RUN script]
             [/EPS|/PDF|/DXF|/HPGL|/PRINT out] [/BATCH] [/?]

      STAR19 QUARRY.DAT                the net, on the best screen there is
      STAR19 QUARRY.DAT /KAMB /CGA     contoured, on the CGA
      STAR19 QUARRY.DAT /BATCH         no screen: the statistics, as text
      STAR19 QUARRY.DAT /KAMB /EPS Q.EPS     the figure, and back to DOS


  THE COMMAND LINE

    The net is always on the screen. Under it is the Command: line; type a
    command and press Enter. Any beginning of a command will do as long as it
    is not ambiguous (c is circles, co is contour). The up arrow brings back
    the last command; Esc clears the line. The line above it lists the
    commands, and says what the last one did.

      open FILE          read measurements: dip direction/dip for planes,
                         trend/plunge for lines (DAT, CSV, TXT)
      add 045/30 ...     type them in. Planes, until an l; then lines, until
                         a p:   add 045/30 120/60 l 200/40 205/38
      list               the measurements, numbered
      del N              delete measurement N
      save [FILE]        save them (to the same file, if no name)
      net schmidt        equal-area net (the default)
      net wulff          equal-angle net
      poles on|off       the poles to the planes, and the lines
      circles on|off|auto   the planes as great circles (auto: up to 60)
      contour kamb       Kamb contours: 2, 4, 6 and 8 sigma, 3 sigma cone
      contour 1%         1 per cent counting: 1, 2, 4 and 8 per cent
      contour off
      stats on|off       eigenvalues and axes, the fabric, the mean
      screen MODE        cga, herc, ega, mcga, vga, text, pc98, tty (plain
                         DOS), oli, ams or jr, if the machine can
      eps FILE           the figure as Encapsulated PostScript
      pdf FILE           ... as a PDF
      dxf FILE           ... as a DXF drawing, a layer for each kind of line
      hpgl FILE          ... for a pen plotter
      print [FILE]       on the dot-matrix printer (see PRINTING)
      com [1|2]          measurements down a cable (see THE CABLE)
      run SCRIPT         these commands from a file, one a line
      dir                the files here
      help               the commands
      quit

    Contouring counts every point at every node of a 40 by 40 grid; on an
    8086 that takes a while, and the message line says "counting..." while
    it does. It is done once: turning the poles on and off does not count
    again; a new measurement or another net does.


  TWO COLOURS

    On CGA, Hercules, MCGA and paper, what sixteen colours tell apart is told
    by patterns: the graticule is the lightest (a dot in three), and the four
    contour levels go from dotted (the lowest) to dashed, solid, and thick
    (the highest). In text mode the levels are shades instead, from light
    to solid.


  PRINTING

    print sends the net to the printer on LPT1, in Epson codes (ESC L, 120
    dots an inch): an Epson FX or MX, or anything that understands them.
    The printer is asked first whether it is ready; if it isn't, nothing is
    sent and the message line says so. print FILE writes the same codes to a
    file, to copy to the printer later (COPY /B FILE PRN).
    The printer port is an IBM PC's: on a PC-98 or another machine, print
    FILE writes the same Epson codes into a file, for a printer that knows
    them.


  THE CABLE

    com takes measurements from another computer over a null-modem cable --
    a pocket computer, a portable, a calculator with a serial port. COM1 (or
    com 2: COM2), 9600 baud, 8 bits, no parity, 1 stop bit. One measurement a
    line, written as for add; lines beginning ; or # are notes and are
    skipped. The sender ends with Ctrl+Z, or you end with Esc; then the
    lines are read, and the net is drawn again.
    The serial ports are an IBM PC's: on another machine, send the file over
    with its own program, and open it.


  SCRIPTS

    A script is a text file of commands, one a line (; or # for notes). run
    reads one at the Command: line; /RUN at the start (a script that ends
    with quit leaves its picture on the screen and returns to DOS). With
    /BATCH and an output (/EPS, /PRINT ...), StarStereo draws the figure and
    stops, without a screen -- for a whole field season of stations, from a
    batch file.


  STARSTEREO 1.9 AND STARSTEREO 93

    On a 386, STARSTER.EXE is the full DOS program, and under Windows,
    STAR93.EXE. StarStereo 1.9 lives inside STAR93.EXE as its DOS part: run
    STAR93 on a PC without Windows and this is what answers. Its numbers are
    the same as theirs, to the last digit.

