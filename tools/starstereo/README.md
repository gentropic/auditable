# StarStereo — the source

A stereonet program for structural geology, written in 2026 the way it could have been written for the PCs of the
early 1990s. It is three programs on one engine, in strict C89, with **no floating point anywhere**. Every edition
fits on a floppy, and all three give the same answers, to the last digit.

| Edition | File | Runs on |
|---|---|---|
| StarStereo 1.9, Field Edition | `STAR19.EXE` | an 8086 with CGA, DOS 2+; 16-bit real mode, a 64 KB core plus modules |
| StarStereo 3.0 for DOS | `STAR30.EXE` | a 386SX with no coprocessor; 32-bit DOS (DOS/32A extender), VGA |
| StarStereo 93 for Windows | `STAR93.EXE` | Windows 3.1 with Win32s, and every Windows after it, 11 included |

The dates and the history (1989, 1991, 1993, a "Release 2007") are the story the program is told in. The program
itself is real and does what its guide says. `release/NOTE2026.TXT` says so to users, and so do the site and the
guide. Appendix G of the guide is the *real* history it is dedicated to: TRADE, TRADE-AP and ESTER, the Brazilian
stereonet programs of the 1980s and 90s. Keep the fiction and the real history apart, as the guide does.

- **Users:** https://gentropic.org/starstereo/ — downloads, disk images, the User's Guide.
- **The 3.0 edition in a browser:** https://gentropic.org/wuffle/1993/ (DOSBox; `web/`).
- **This folder:** the source, the tests, the guide's sources, the release machinery. The site repo
  ([gentropic/starstereo](https://github.com/gentropic/starstereo)) holds only the page; it points here.

---

## The rules

Everything else follows from these. A change that breaks one is the wrong change, however it looks.

1. **No floating point.**
   - All arithmetic is integer:
     - `Q2.30` for unit vectors, sines, cosines and tensor entries;
     - `Q16.16` for angles (in **degrees**), counts and results;
     - CORDIC for the trigonometry;
     - a hand-kept 64-bit accumulator (`acc64`) where a sum needs one. See `core/fixmath.h`.
   - The build enforces it: it fails on any x87 instruction in any object we compile (it disassembles each one).
   - It also fails if the link map shows any of the C library's floating-point support.
   - It even checks itself: it builds a probe that does use a `double` and refuses to go on if the gate doesn't
     catch it.
   - The goal is a program that runs on a 386SX without a coprocessor and gives the same bits on every machine.
2. **One engine.**
   - `core/` is shared by all three editions and has no video, no keyboard and no OS in it.
   - Drawing goes through a canvas vtable (`core/net.h`). VGA, GDI, EPS, PDF, DXF and HP-GL are each one canvas.
   - What an edition can't afford is compiled out (`FIELD_EDITION`) or moved into a module. The engine is never
     forked.
3. **Same answers everywhere.**
   - STAR19, STAR30, STAR93 and a native clang build must agree exactly.
   - The DOS build's pictures and reports are byte-identical to the native build's, and `test/identity.mjs` pins
     them by hash.
4. **Checked against someone else's numbers.**
   - Each method is tested against an independent oracle written in floating point: `@gcu/bearing` (wuffle's
     engine), Python's `decimal`, NumPy-style re-derivations written in the test, other people's deflate and PDF
     readers.
   - "It looks right" is not a test.
5. **Strict C89, every warning an error.**
   - `-za -wx -we`, and no `long long` outside the native test build.
   - The 16-bit edition has `int` = 16 bits. `s32`/`u32` exist for that; use them.
6. **Period-honest, except where it says so.**
   - The program runs on the period machines for real: tested in QEMU, 86Box and DOSBox (below).
   - What is plainly 2026 is listed in `NOTE2026.TXT`: Unicode file names on NT, PNG, the MCP adapter, the
     Vista-era dialogs where Windows has them.
   - Don't add a modern dependency quietly.

---

## Layout

| Path | What |
|---|---|
| `core/` | the engine and everything edition-free (below) |
| `dos/` | STAR30: Mode X / 640×480×16 VGA by registers (`vga.c`), framebuffer (`gfx.c`), Borland-style menus (`ui.c`), file browser, table, `star30.c` (commands, `STAR30.CFG`); `more.c` → `MORE.COM` (DOSBox has no pager) |
| `field/` | STAR19: every 8086-era card (CGA, Hercules, EGA, MCGA, VGA, or a text screen for an MDA; `video.c`) drawn straight into video memory; **modules** (`modapi.h`): HELP, COM (data down a serial cable), EXPORT, appended to the EXE and loaded when used |
| `win/` | STAR93: MDI frame, workspace laid out by `core/rails.c`, layers, table, console, figures, settings (`STAR93.INI`), `/PIPE` and `/LISTEN` (`live.c`), `SETUP.EXE` (`setup.c`), the icon drawn in code (`icon.mjs`) |
| `test/` | the suites (`all.mjs` runs them), their native C drivers, GCS scripts with expected output, Windows GUI checks (`*.ps1`), period-machine benches (`86box/`) |
| `docs/manual/` | the User's Guide in LuaLaTeX, screenshots taken from the real programs; its own `README.md` |
| `release/` | disk sets, FreeDOS boot disks, ZIP, `SHA256SUMS.TXT` (`release.mjs`); the site (`site.mjs`, `site.html`, `publish.yml`); `README.TXT` / `LICENSE.TXT` / `NOTE2026.TXT` as they go on the disks |
| `web/` | the `/wuffle/1993` page: a GCU workbench of DOSBox machines running STAR30 (`publish.mjs`) |
| `mcp/` | `starstereo_mcp.py`: STAR93's `/PIPE` and `/LISTEN` as MCP tools (an AI at StarStereo's console); the program itself knows nothing of MCP |
| `build.mjs` | the build and its gates (below) |

**`core/`, by job.** Each header's opening comment explains it properly; start there.

- **Engine:**
  - `fixmath` — the integer arithmetic;
  - `stereo` — directions, projections, the orientation tensor and eigenvectors, density counts; pure;
  - `lattice` — counting on the sphere.
- **Data:**
  - `data` — rows, reading and writing them, the analysed set;
  - `doc` — datasets and layers;
  - `edit` — every change, undoable;
  - `entry` — an attitude as typed;
  - `select` and `expr` — choosing rows;
  - `ssd` — the `.SSD` document, plain text;
  - `fileio`.
- **Statistics and geology:**
  - `stats`, `statdata`, `sets` (k-means and EM with BIC), `unc` (uncertainty);
  - `fault` (slip, inversions), `kin` (slope kinematics), `rose`;
  - `geom` and `geotool` (rotations, folds, the calculator);
  - `ocore` and `ocdata` (oriented drill core);
  - `layerops`.
- **Output:**
  - `net` — the net through a canvas;
  - `export` — EPS, PDF 1.0, DXF R12, HP-GL, WMF;
  - `png` plus `deflate`, and `inflate`;
  - `ttf` — fonts subset into PDFs;
  - `report` (written so a reader can redo it), `mdrtf` (Markdown to RTF), `result` (analyses kept as things in the
    document);
  - `srgb`, `fontdir`.
- **Commands and scripting:**
  - `cmdline` and `command` — the command language STAR30's `:` key, STAR93's console and `/RUN` scripts all
    speak;
  - `gcs_*` — **GCS 1**, the GCU Command System, StarStereo's macro language;
  - `dec` — decimal64 in software, GCS's numbers.
- **Layout:** `rails` — `@gcu/rails`'s layout model ported to C, so STAR93's panels arrange like Auditable Works'.

---

## Build

```
node tools/starstereo/build.mjs
```

- **Builds into `build/` (gitignored):**
  - `build/dos/`: `STAR30.EXE`, `HARNESS.EXE` (the engine's test driver), `MORE.COM`, `RUNIN.COM`;
  - `build/field/`: `STAR19.EXE`, with its modules appended;
  - `build/win/`: `STAR93.EXE` (STAR19 grafted in as its DOS part) and `SETUP.EXE`.
- **Toolchain:** Open Watcom v2 at `~/opt/watcom`, or set `WATCOM`. Builds on Windows or Linux.
- **Gates, all of them failing the build:**
  - no x87 instruction in any object;
  - no floating-point runtime in any link map;
  - STAR19's resident core under 64 KB;
  - every far-callable module routine sets up its own DS. Watcom drops `__loadds` silently in some cases, and that
    showed up only as a hang;
  - STAR93's imports must all be functions that Win32s 1.30c exports, and none of the ones Win32s exports but
    doesn't implement (threads, enhanced metafiles…).
- **The Win32s export list:** taken from the real DLLs. It lives at `WIN32S_EXPORTS`, default
  `~/Documents/retro-pc/work/win32s/exports.txt`.
  - It is **never in the repo**, and neither is any Microsoft media.
  - Without it the build says the imports weren't checked, rather than pretending they were.
- **STAR93's DOS part** is grafted *after* the PE, not linked in front of it as a stub. Win32s can't load a PE whose
  headers were pushed up by a big stub. `graftDos()` in `build.mjs` explains the layout.

## Test

```
node tools/starstereo/test/all.mjs              # build, then every suite, one summary
node tools/starstereo/test/all.mjs --quick      # without DOS emulation and the decimal oracle
node tools/starstereo/test/all.mjs --no-build   # skip the build
node tools/starstereo/test/all.mjs cmdtest gcstest     # only these
node tools/starstereo/test/all.mjs --gui        # also the checks that open windows (Windows; they take the focus)
```

- **How suites are found:** every `test/*.mjs` is a suite unless `all.mjs` lists it as a tool, so a new suite runs
  without being registered.
- **Skips:** a suite that can't run here says so and is skipped, never quietly passed. STAR93's suites need Windows,
  `dectest` needs Python, and the emulated ones need DOSBox (js-dos).
- **The usual shape:** a small native C driver (`test/xxx.c`, built with clang) runs the real `core/` code. The
  `.mjs` beside it holds it to an oracle written independently, in floating point. Examples: `settest`, `kintest`,
  `stattest`, `contourtest`, `rosetest`, `faulttest`, `kbtest`, `fittest`, `pngtest`, `inflatetest`, `railstest`
  (against `@gcu/rails` itself).
- **`identity.mjs`:** the DOS edition's pictures, reports and figure exports, as hashes, over a matrix of data ×
  screen × projection × contours.
  - Run `check` after any change. A refactor must leave every hash alone.
  - When a picture changes **on purpose**, run `record` and say why in the commit.
- **Through the programs:**
  - `cmdtest` and `gcstest` run the command language and GCS scripts (`test/gcs/*.gcs` against `*.out`).
  - `contest` checks that STAR93's console and STAR30 answer the same script the same way.
- **On the period machines:**
  - `engine16` runs the engine as an 8086 program;
  - `modtest` checks STAR19's modules in DOSBox;
  - `test/86box/` times the editions on an emulated XT, a 386DX/33, and Windows for Workgroups 3.11 with Win32s;
    see its README.
  - Win32s is verified on a real DOS 6.22 + WfW 3.11 install in QEMU, outside the repo. **The js-dos DOSBox is not
    reliable for Win32s; don't use it for Windows.**
- **In the repo's own suites:**
  - `test/starstereo.test.mjs`, part of `npm test`: the C engine against `@gcu/bearing` (every Kamb and 1% count
    identical); skipped without clang;
  - `test/starstereo-page-smoke.mjs`: the `/wuffle/1993` page in Chromium.

---

## Adding to it

A feature usually touches these places. The order is the one that keeps it honest.

1. **The method in `core/`, in integers.**
   - Decide each quantity's format (Q2.30 or Q16.16) and what it can overflow; the 16-bit edition finds the
     overflows first.
   - Cite the method in a comment, and later in the guide's Appendix B.
2. **Its test, against an oracle you wrote separately in floating point** (or someone else's code). If the integer
   version and the oracle disagree, find out why before deciding which one is wrong.
3. **A command in `core/command.c`**, which gives it to STAR30's `:` line and STAR93's console at once. Then a GCS
   binding in `core/gcs_ss.c`, if scripts should reach it.
4. **Its account in the report** (`core/report.c`, `core/result.c`): enough for a reader to redo it.
5. **The interfaces:**
   - STAR93's menu or panel in `win/`;
   - STAR30's menu in `dos/`;
   - STAR19 only if it fits. Its core is at the 64 KB wall, so new things there are modules.
6. **The guide, in the same stretch of work.**
   - The rule is in `docs/manual/README.md`: a procedure in the book is one that was carried out on the program as
     built, and a number in a caption is the number on the screenshot beside it.
   - `docs/manual/OUTLINE.md` is the map of the whole book, and `docs/manual/BUGS.md` lists the bugs that writing the book found, each with how it was fixed.
7. **Run `all.mjs`**, and `identity.mjs check`.

**Windows 3.1 notes** (each was found on the real thing):

- Owner-drawn controls have no `LB_ITEMFROMPOINT`.
- A `COLOR_x+1` brush works only as a class background; make a real brush instead.
- The 16-colour VGA driver dithers brushes, so pick colours from the VGA palette (`PAL16`).
- Win32s exports some functions it doesn't implement; the build's `STUBS` list names them.

---

## Release and publishing

1. `node tools/starstereo/build.mjs`, then the guide: `node tools/starstereo/docs/manual/build.mjs`.
2. `node tools/starstereo/release/release.mjs` builds `build/dist/`:
   - **the disk sets:**
     - 2.88 MB: everything;
     - 1.44 MB and 1.2 MB: two disks each, Windows and DOS;
     - 720 KB: the DOS editions;
     - 360 KB: the Field Edition alone;
   - FreeDOS boot copies of some of them;
   - a ZIP and `SHA256SUMS.TXT`.

   Every file is dated with the commit's date, so the same source makes the same bytes. FreeDOS's kernel and FreeCOM
   are fetched from the FreeDOS repository and hash-checked (`release/freedos/README.md`); only the boot sector is
   in the repo.
3. `node tools/starstereo/release/site.mjs ../StarStereo` fills the page in the sibling checkout of
   `gentropic/starstereo`.
4. Commit and push that repo, and create a release there tagged `vYYYY.MM.DD` (`.2`, `.3`… for more than one a day)
   with the `build/dist/` files as its assets. The site's workflow fetches the newest release's files at deploy time
   and checks them against `SHA256SUMS.TXT`. (Run it by hand with
   `gh workflow run publish.yml --repo gentropic/starstereo --ref main`.)
5. The `/wuffle/1993` page is separate: `node tools/starstereo/web/publish.mjs ../wuffle/1993`, then the wuffle
   repo.

Releases and pushes are public, so ask before each one.

## Where else to look

- `release/README.TXT`: what a user reads on the disk.
- `release/NOTE2026.TXT`: the honest note.
- `docs/manual/`: the guide's sources. The book is the user-facing reference for every command, method and GCS
  function.
- `test/86box/README.md`: the period-machine benches.
- `release/freedos/README.md`: what of FreeDOS is shipped, and where its sources are.
- `mcp/starstereo_mcp.py`: its docstring is the adapter's documentation.
- `@gcu/bearing` (`ext/bearing`) and wuffle (`tools/wuffle`): the modern line StarStereo is checked against.
