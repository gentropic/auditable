# The cover: the projection, done with light

StarStereo 93's guide is styled as a 1993 manual, so its cover is a period one: a photograph to the page's edges and
the title in white over it (`chapters/front.tex`), not the GCU series cover that wuffle's and micro's books share. The
series rule still holds: the picture is a figure, computed from the program's own data, and the book says what it shows
and how (on the notices page, as a 1993 manual credited its cover).

**What it shows.** A glass bowl, the lower half of a sphere, stands in a brass ring on a sheet of paper that touches
its lowest point. A small bulb hangs at the top of the sphere the bowl belongs to. A ray from there through any point
of the bowl meets the paper at that point's stereographic projection, so the shadows on the paper are a Wulff net,
exactly:
- the net's great and small circles, etched on the glass every 10°, cast the graticule;
- the ring casts the primitive;
- a dab of whiteboard marker inside the bowl at each pole of the road cut's 195 joints casts a coloured spot where
  StarStereo plots that pole. Each dab is the colour of the set `sets auto` put it in: red, blue and amber, with
  grey for the planes in no set.

It is a Wulff (equal-angle) net because a lamp can only make that one. No light casts the equal-area net.

**Where the numbers come from.** `data.mjs` builds STAR30 natively, opens the road cut as the guide's samples write
it, runs `sets auto`, and reads every plane's dip direction, dip and set back through `/PIPE`, giving `cover.json`.
`hemisphere.py` places a dab at each pole from that file.

**What is made up.** Everything that makes the render read as a photograph is seeded, so it is the same every run:
- the paper's cockle, fibres and tooth;
- smudges and dust on the glass, and the brass's patina;
- the marker's uneven ink, and the marker left uncapped on the sheet (generic print, no brand);
- the oak desk, and the retort stand holding the lamp (a cast-iron base, steel rods, a boss head, the cable);
- the room's light: Poly Haven's *studio_small_09* HDRI (CC0, fetched into `assets/`), seen only in the glass and
  the brass;
- the lens and the film: depth of field at f/2.8, a vignette, a hair of lateral colour, bloom off the bulb, and
  grain in the midtones.

    node tools/starstereo/docs/manual/build.mjs cover    # ~20 min at 2250 px, 512 samples; --res= --samples=
    node tools/starstereo/docs/manual/build.mjs pdf

Outputs, all gitignored:
- `cover.json`;
- `hemisphere.png` (16-bit);
- `hemisphere-cover.jpg`, which the book takes.

Without the JPG, the book starts at its title page.
