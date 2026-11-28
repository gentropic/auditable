# gcu-book — the shared style of the GCU manuals

The design of every typeset GCU manual: micro (`tools/micro/docs/manual`), wuffle
(`tools/wuffle/docs/manual`), lamina (`tools/lamina/docs/manual`), and the next one.

| file | what |
|---|---|
| `gcubook.sty` | the design: page, fonts, colours, part pages and chapter openers, the boxes (tip, note, caution, why, tryit, goals, pending), code blocks, tables that break well, figures, the index |
| `gcubookbreak.lua` | line-break points inside `\code`, `\file` and `\col` (after `/ . _ , = :`, before a bracket) |
| `gcubook.ist` | the makeindex style: a letter heading in the display face above each group |
| `fonts/` | Barlow, Barlow Semi Condensed, Space Mono, Noto Sans Math — all OFL (licences beside them) |

## How a book uses it

```latex
\documentclass[11pt, twoside, open=right, parskip=false, headings=standardclasses, numbers=noendperiod, toc=index]{scrbook}
\usepackage{gcubook}
…
\printbibliography[heading=gcubook]
```

The book's `latexmkrc` puts this folder on `TEXINPUTS` and hands makeindex `gcubook.ist`; its `build.mjs`
points `TTFONTS`/`OSFONTDIR` at `fonts/`. Copy any of the three books' `latexmkrc` as it stands. A book
lives at `tools/<book>/docs/manual/`: the style reaches its fonts and break script by that depth
(`../../../gcu-book/`), so a book elsewhere needs those two paths changed.

The voice the books are written in is `tools/micro/docs/manual/STYLE.md`.

## History

Until 2026-11-28 there were three copies: `micro.sty` (2026-11-22) → `wuffle.sty` (11-26) → `lamina.sty`
(11-27), each a fork with the names changed, each later one carrying fixes the earlier ones lacked: code
blocks through fvextra instead of listings (listings moved non-ASCII characters), math roman in Latin
Modern, room around displays, short tables kept whole, ragged-right references, tighter centred tables, a
heading kept with its first lines, `\ctl` and the `pending` box. `gcubook.sty` is lamina's copy with
neutral names, so micro and wuffle gained all of those. A layout fix for one book now reaches all of them;
make it here, then rebuild the three and look at the pages that moved.

After switching a book over, delete its stale `build/*.ind` (makeindex doesn't rerun on an unchanged
`.idx`, and the old index calls the old heading macro).
