# StarStereo 93 User's Guide — the outline

The whole book, written and not, in its order. The numbers come from the order (`chapters/index.tex` lists the files;
every cross-reference is a `\ref` to a label, never a number), so chapters can still move. A chapter is written against
the program as it is, screenshots taken by the build, and bugs found on the way are fixed as they turn up.

| # | file | chapter | covers | state |
|---|---|---|---|---|
| — | front | Title, notices, contents, About this guide | the family, how the guide is arranged, conventions | **written** |
| 1 | welcome | Welcome to StarStereo | the three editions; what's new; installing (plain disks / the ZIP: copy and run; a STAR93.INI beside the EXE makes it portable; Win32s on 3.1; what DOS needs) | **written** |
| 2 | session | A First Session | the road cut's joints, from opening the file to the report: a tutorial | **written** |
| 3 | workspace | The Workspace | panels and tabs, docking and floats, Properties (panel and bound windows), the console, accounts and charts as tabs, drag-and-drop, file associations | **written** |
| 4 | data | Your Data | files (CSV, pt-BR CSVs, GeoEAS, field logs), column mapping, the table, typed columns, entry and conventions (dip direction, right-hand rule, quadrants), undo, Unicode names | **written** |
| 5 | net | The Net | projections and the hemisphere, poles and circles, contours, layers and groups, the net's text | **written** |
| 6 | choosing | Choosing Rows | pick, lasso, cone, band, expressions; a selection into a layer | **written** |
| 7 | geometry | Geometry and Rotations | the calculator, rotate / untilt / level / declination, folds and the hinge surface, blind zone, the data's history | **written** |
| 8 | statistics | Statistics | tensor, shape, Lisle, uniformity, Fisher, is-it-Fisher, Kent, Bingham, cones, weights, sets, two groups, set spacing | **written** |
| 9 | core | Oriented Core | alpha/beta/gamma, core logs, the hole's direction, surveys | **written** |
| 10 | faults | Faults | slip arrows, P/T, kinematic axes, right dihedra, stress, tendencies, Mohr, several stresses | **written** |
| 11 | rock | Rock and Roses | kinematic slope analysis, roses and histograms, uncertainty | **written** |
| 12 | reports | Reports | results and notes, writing the report, Markdown and Rich Text, figures in it, your own notes as RTF, checking one | **written** (split from 11) |
| 13 | figures | Figures and Printing | figures numbered, EPS/PDF/DXF/HP-GL/WMF, pictures, copying, printing, the Epson | **written** |
| 14 | scripts | Scripts | GCS 1: a first script, running one (parameters, one undo, the report's stamp), values (decimal numbers, text, planes and lines, lists, records, tables), expressions, statements, commands and their twins, errors, the box, the same everywhere, the console as a calculator | **written** |
| 15 | dos | The DOS Edition | STAR30's screen, keys and menus, the command line, what differs from Windows | **written** |
| 16 | field | The Field Edition | STAR19: an 8086 and a floppy, CGA to VGA, the command line, scripts, /BATCH, the modules | **written** |
| A | formats | File Formats | .SSD, CSV (both kinds), field logs, GeoEAS, Dips/Stereonet/OpenStereo | **written** |
| B | commands | Keys and Commands | the command language; the keys of each edition | **written** (commands, scripts, keys) |
| C | methods | Methods and References | the mathematics, with the papers | **written** |
| D | messages | Messages | what the status line can say, and what to do | **written** |
| E | trouble | Troubleshooting | | **written** |
| — | | Index | | **built** (indexmap.py: entries by heading) |

GCS's functions in Appendix B are the program's own table (`help functions`, made by the texts phase): never typed twice.
The chapter's example scripts are `scripts/*.GCS`, run by the build: their output in the book is what they printed.

The index is kept as data in `indexmap.py` (heading -> entries); run it after a heading changes.

Drawn figures (TikZ, the oriented core's style) where a screenshot can't show the geometry: conventions block (4),
projection and counting (5), untilting / fold / blind zone (7), Vollmer's triangle, Woodcock, the Fisher cone (8),
fault slip and P/T, right dihedra, Mohr (10), the slope failure modes and their nets (11).

The cover is the only colour. Notes on the period, the print decision and the design: `spec_inbox/starstereo-manual-NOTES.md` (private).
