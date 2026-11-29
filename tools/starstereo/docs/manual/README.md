# The StarStereo 93 User's Guide (LaTeX)

The printed manual for the StarStereo family, set as a 1993 desktop-publishing shop would have set it for a
laser printer: greyscale pages (the cover is the only colour), a 7½ × 9¼ in page, a Times-like body and
Helvetica-like headings, chapter–page numbers (7-3), keycaps, numbered procedures and notes in the margin. Its
screenshots are taken from the programs themselves, so they can't go stale.

## Build

```
node tools/starstereo/build.mjs                        # the programs first: STAR93.EXE, STARSTER.EXE
node tools/starstereo/docs/manual/build.mjs            # shots · print · pdf -> build/starstereo-manual.pdf
node tools/starstereo/docs/manual/build.mjs pdf        # the book only (a shot not taken prints as a labelled box)
node tools/starstereo/docs/manual/build.mjs shots print --only star93-sets-report
```

Needs: Windows for the STAR93 shots (`test/wincap.ps1` runs the real program and photographs its window); js-dos
for the STARSTER shots (`shot-dos.mjs`, found at `$SHOT_DOS` or `~/opt/jsdos/shot-dos.mjs`, outside the repo);
Python with Pillow for the greyscale copies; LuaLaTeX and latexmk (MiKTeX or TeX Live) with the TeX Gyre fonts.

## Layout

| path | what |
|---|---|
| `starstereo-manual.tex` | the book's main file |
| `ssmanual.sty` | the house style |
| `chapters/` | one file per chapter; `index.tex` places each at its number |
| `OUTLINE.md` | the whole book, written and not |
| `data.mjs` | the sample files the shots are taken on, written fresh each time |
| `scenes.mjs` | how each shot is staged: menu commands and keys sent to the real program |
| `grey.py` | a shot's print copy: coloured marks pushed to dark greys, so the net doesn't wash out |
| `build.mjs` | the harness |

`figures/shots/`, `figures/print/` and `build/` are outputs (gitignored).

## Keeping it true

A procedure in the book is one that was carried out on the program as built; a number in a caption is the
number on the screenshot beside it; a claim about speed or size is measured, or not made. A chapter is
written in the same stretch of work as the code it describes, not after.
