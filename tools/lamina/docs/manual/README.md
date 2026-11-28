# The lamina manual (LaTeX)

The typeset manual for lamina: a LuaLaTeX book whose screenshots are made by driving lamina itself, so
they can't go stale. Started 2026-11-27 on the wuffle manual's design and method.

## Build

```
node build.js --target=lamina                         # the shots are taken from a BUILT lamina.html
node tools/lamina/docs/manual/build.mjs               # shots · print · pdf → build/lamina-manual.pdf
node tools/lamina/docs/manual/build.mjs pdf           # the book only
node tools/lamina/docs/manual/build.mjs shots --only gt-report,dq
```

**Which lamina is shot:** `work/lamina.html` when it exists (a PINNED build — copy one there to write and
shoot against a fixed version while lamina itself changes), else `lamina.html` at the repo root. `work/` is
gitignored; so are `build/` and the generated `figures/shots/` and `figures/print/`.

Needs Node with Playwright (the repo's dev dependency) and a TeX distribution with LuaLaTeX, biber and
latexmk. The fonts ship with the shared style (`tools/gcu-book/fonts/`, all OFL), read in place.

## Layout

| path | what |
|---|---|
| `lamina-manual.tex` | the book's main file |
| `../../../gcu-book/gcubook.sty` | the design, shared by every GCU manual (see `tools/gcu-book/README.md`) |
| `references.bib` | the works the book cites — not yet checked against publishers' records |
| `chapters/` | one file per chapter; `index.tex` lists them in order |
| `figures/wanted/shots.txt` | the screenshots the book asks for |
| `scenes.mjs`, `scenes/*.mjs` | how to stage each screenshot in a live lamina |
| `build.mjs` | the harness |
| `OUTLINE.md` | the whole book, written and not |
| `BUGS.md` | bugs and confusing behaviour found while writing, for the code track |

Write in the micro manual's voice: `tools/micro/docs/manual/STYLE.md` applies as it stands (plain, second
person, a real menu path and a real number, a try-it per chapter, no summaries). Code blocks are the
`codeblock` environment (fvextra Verbatim), never `listings`, which displaces non-ASCII characters.
Chapters still waiting on the code track carry a `pending` box.

## The style

The book uses the shared GCU book style, `tools/gcu-book/gcubook.sty` (2026-11-28; it had been the third
copy of micro's). A layout fix belongs there, where it reaches all the manuals.

## Keeping it true

Every claim was run against the pinned build with the probes in `work/probes/` (`node work/probe.mjs
<probe>`; fixtures from `work/make-fixtures.mjs`). Writing it found the bugs in `BUGS.md`. Where the book
describes a bug, it says what you see and how to get round it; change the sentence when the fix lands.
