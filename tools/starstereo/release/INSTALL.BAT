@ECHO OFF
REM INSTALL.BAT -- StarStereo's files copied from this disk to a directory, for DOS.
REM From the disk's drive:   A:     then   INSTALL C:\STEREO
REM (A set of more than one disk: the same, from each.)
IF "%1"=="" GOTO HOW
IF NOT EXIST %1\NUL MD %1
COPY *.* %1 >NUL
ECHO StarStereo is in %1. Type   %1\STAR30 %1\JOINTS.CSV   to start it
IF EXIST %1\STAR19.EXE ECHO (or STAR19, on a PC older than a 386).
GOTO END
:HOW
ECHO INSTALL copies StarStereo from this disk to a directory:
ECHO.
ECHO     INSTALL C:\STEREO
ECHO.
ECHO (Nothing needs installing: StarStereo also runs from the disk.)
:END
