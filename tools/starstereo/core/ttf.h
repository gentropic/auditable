/*
 * TTF.H -- a TrueType font read, and cut down to the glyphs a figure uses (TTF.C): so a PDF carries the letters it
 * shows -- Chinese, Polish, an emoji's outline -- as real text, in a font a few kilobytes long. Integers throughout,
 * C89, no C library beyond memory: the engine's rules.
 *
 * A font is reached through its source: read(ctx, tag, off, buf, len) gives len bytes of the table named tag (as
 * 'glyf', four characters) from off -- Windows' GetFontData does exactly that (a .TTF or a face of a .TTC alike), and
 * a file on disk can be read so too (ttf_file_src). Nothing large is held: a glyph is read when it is wanted.
 *
 * The subset renumbers the glyphs from 0 (0 is .notdef, as TrueType wants): a figure of a dozen Chinese characters
 * embeds a font of a dozen glyphs, not thirty thousand empty places. A composite glyph's parts come along, their
 * numbers rewritten.
 */
#ifndef TTF_H
#define TTF_H

typedef unsigned long ttag;
#define TTAG(a, b, c, d) (((ttag)(a) << 24) | ((ttag)(b) << 16) | ((ttag)(c) << 8) | (ttag)(d))

typedef struct {
    void *ctx;
    long (*read)(void *ctx, ttag tag, unsigned long off, void *buf, unsigned long len);   /* bytes read, <0: no table */
    char name[64];                       /* the face's name, for the PDF (letters and digits only) */
} ttf_src;

#define TTF_MAXSUB 1024                  /* the glyphs one subset may hold (with .notdef and the composites' parts) */

typedef struct {
    ttf_src src;
    unsigned em;                         /* units per em */
    int loca_long;                       /* loca's entries: 0 16-bit halves, 1 32-bit */
    unsigned nglyphs, nhm;               /* maxp's glyphs; hhea's metrics (the last width repeats) */
    int ascent, descent, xmin, ymin, xmax, ymax, cap;
    unsigned fstype;                     /* OS/2 fsType: what the font's maker allows (TTF_EMBED) */
    unsigned char *cmap;                 /* the character map's subtable (format 4 or 12), held: it is looked up often */
    unsigned long cmap_len;
    int cmap_fmt;
    unsigned long glyf_len;
    /* the subset, as it grows: old glyph number of each new one; its character (0: a part, or .notdef) */
    unsigned nsub;
    unsigned short *sub_old;
    unsigned long *sub_cp;
} ttf;

int  ttf_open(ttf *f, const ttf_src *src);        /* 1: a TrueType font (glyf outlines) we can read; 0 not */
void ttf_close(ttf *f);
unsigned ttf_glyph(const ttf *f, unsigned long cp);     /* the glyph of a character (0: the font hasn't it) */
unsigned ttf_advance(const ttf *f, unsigned g);         /* its advance, in the font's units */

/* what the maker allows (fsType): 0 not to be embedded (restricted, or bitmaps only); 1 embedded, a subset; 2 embedded
   whole only (no subsetting) -- then STAR93 draws its letters as outlines, as programs that respect a licence do */
#define TTF_NO 0
#define TTF_SUBSET 1
#define TTF_WHOLE 2
int  ttf_embed(const ttf *f);

/* a character into the subset: its new glyph number (1 up; 0: the subset is full, or the font hasn't it) */
unsigned ttf_use(ttf *f, unsigned long cp);
/* the subset as a TrueType file (malloc'd, *len its size; 0: no room): glyf, loca, head, hhea, hmtx, maxp, and the
   hinting the font has (cvt, fpgm, prep) -- what a PDF needs of an embedded TrueType font */
unsigned char *ttf_subset(ttf *f, unsigned long *len);

/* a glyph's outline, in the font's units: contours of on- and off-curve points (TrueType's quadratic curves) --
   for the formats that can't carry a font (HP-GL, a WMF) and a font that may not be embedded. 0: no outline */
typedef struct { void *ctx; void (*move)(void *ctx, long x, long y); void (*line)(void *ctx, long x, long y);
                 void (*quad)(void *ctx, long cx, long cy, long x, long y); void (*close)(void *ctx); } ttf_pen;
int  ttf_outline(const ttf *f, unsigned g, const ttf_pen *pen);

#ifndef FIELD_EDITION
/* a .TTF file as a source (the DOS editions, the tests): its table directory read, its tables reached by seeking */
int  ttf_file_src(ttf_src *src, const char *path);
void ttf_file_close(ttf_src *src);
#endif

#endif
