# Print templates (Futura Express, Belo Horizonte)

Futura Express's own templates, fetched from futuraexpress.com.br on 2026-11-30. They're kept here for the print
editions and are not committed: the files are theirs. To fetch them again, use each product page's "Gabarito para criação".

- `futura/`: Livro Capa Flexível Vertical, A5 (Cod 76). Their soft-cover book comes only in A3/A4/A5/A6.
  - Cover: back + spine + front laid flat, 5 mm bleed, 10 mm safe area.
  - Interior: 158 × 220 mm, which is A5 plus 5 mm bleed.
  - The spine width depends on the page count and paper. Their calculator link (/calculadora-de-lombada) returned 404,
    so ask them. Our 204 pages on Sulfite 90 g come to roughly 11–12 mm.
- `futura-box/`: Embalagem E07 (Cod 201), a tuck-end box 180 × 220 × 40 mm closed, 445 × 328 mm flat. Its panels
  are front, back, two sides, a top and a bottom flap. It is the "big box": the A5 book (~148 × 210 × 12 mm) fits
  with room for the disks and cards.

Prices seen 2026-11-30, shipping not included:

| | 1 | 3 | 5 |
|---|---|---|---|
| A5 book, 204 pp, Sulfite 90 g, Supremo 250 cover 4×0 matte, interior B&W "text" grade | R$ 68,92 | R$ 200,40 | R$ 312,95 |
| A5 book, the same, B&W "image" grade (the screenshots) | R$ 164,16 | R$ 371,76 | R$ 550,05 |
| E07 box, Supremo 250 g, matte lamination | R$ 25,70 | R$ 74,70 | R$ 120,80 |

The box's artwork: `box/box.py` places every panel on the E07 template's geometry (read from its PDF). It writes
`build/box/box-art.png` and `.pdf` at the template's size, and `box-proof.png` with the template's lines laid over
in magenta. It needs `print-templates/futura-box/` (the template) for the proof only.

The other things in the box:
- **Quick-reference card:** `box/card.py`, on the Tri-Folder Slim Dobra Z (Cod 07), 100 × 210 mm folded (300 × 210
  open), colour both sides. Its template is in `futura-card/`. Seen 2026-11-30 on Couchê Fosco 115 g: 1 for
  R$ 25,59, 5 for R$ 71,75, 10 for R$ 112,00.
- **Disk label:** `box/label.py`, a 70 × 70 mm wrap-around label printed on the custom sticker ("Adesivo 100%
  Personalizável", any size, coated paper or vinyl, cut out singly, lamination optional). Measure a disk's label
  recess before ordering.
- **Quick-reference postcard:** `box/refcard.py`, on the Pop Card e Postal (Cod 57), 150 × 100 mm, colour both sides on
  Couchê Fosco 300 g. Template in `futura-postcard/`. Seen 2026-11-30: 1–5 for R$ 25,25, 10 for R$ 49,00. It is the one
  chosen for the box; the tri-fold `card.py` stays as the fuller alternative.
- **Registration postcard: dropped from the kit (2026-12-08)** in favour of REGISTER.TXT on the disks, sent by e-mail to
  starstereo@gentropic.org. The script stays, should a card come back. `box/regcard.py`, the same stock and price as the Quick Reference: the form on the front,
  the address side (stamp, CEP boxes) on the back. The real address is private: it comes from
  `box/address.local.json` (gitignored); without it the card prints a placeholder (Caixa Postal 0000, 30000-970).
- Boxes (E07, matte), seen 2026-11-30: 5 for R$ 120,80; 10 for R$ 225,40; 15 for R$ 317,85; 20 for R$ 401,00.
- Labels (70 × 70 custom sticker), seen 2026-11-30: R$ 8,95 on coated paper and R$ 17,50 on white vinyl, the same for
  1–10 (one printed sheet).
