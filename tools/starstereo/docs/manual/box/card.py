# CARD.PY -- the quick-reference card in the box: Futura Express's Tri-Folder Slim, Z-fold, 100 x 210 mm folded (300 x
# 210 open; the template's sheets 310 x 220 mm with 5 mm bleed). Sheet 1: two inside panels, then the front cover
# (rightmost); sheet 2: two inside panels, then the back. Its keys and commands are the manual's own tables
# (Appendix B, chapters/commands.tex): keep them in step if those change.
#   python card.py OUTDIR [DPI] [NET.PNG]   (NET: the box's small net -- box.py's side-net.png)
import sys, os
from PIL import Image, ImageDraw, ImageFont, JpegImagePlugin, PdfImagePlugin   # (the PDF writer needs JPEG loaded)

OUTDIR = sys.argv[1]
DPI = int(sys.argv[2]) if len(sys.argv) > 2 else 150
MM = DPI / 25.4
def px(mm): return round(mm * MM)
FONTS = 'C:/Users/endar/AppData/Local/Programs/MiKTeX/fonts/opentype/public/tex-gyre/'
def font(name, mm): return ImageFont.truetype(FONTS + name, max(6, round(mm * MM)))
BOLD, REG, MONO, MONOB = 'texgyreheros-bold.otf', 'texgyreheros-regular.otf', 'texgyrecursor-regular.otf', 'texgyrecursor-bold.otf'
INK, GREY, NAVY, PALE, TINT = (20, 20, 22), (110, 110, 116), (22, 38, 84), (200, 208, 228), (236, 238, 243)
SET = {1: (205, 35, 30), 2: (30, 80, 190), 3: (235, 150, 20)}
SW, SH, BL = 310.0, 220.0, 5.0                              # the sheet, with its bleed
def panel(k): return BL + 100 * k                           # a panel's left edge (k = 0, 1, 2)
M = 8.0                                                     # the margin inside a panel (the template's safe area: 5)

def new():
    im = Image.new('RGB', (px(SW), px(SH)), (255, 255, 255))
    return im, ImageDraw.Draw(im)

def head(d, k, title, y=BL + M):
    """a panel's heading: the set colours, then the title"""
    x = panel(k) + M
    for i, s in enumerate((1, 2, 3)):
        d.rectangle([px(x + i * 6), px(y), px(x + i * 6 + 5.2), px(y + 0.9)], fill=SET[s])
    d.text((px(x), px(y + 3)), title, font=font(BOLD, 4.8), fill=INK, anchor='lt')
    return y + 13

def key(d, x, y, label):
    """a key cap, as the manual draws them; its width"""
    f = font(BOLD, 2.8)
    w = d.textlength(label, font=f) / MM + 2.8
    d.rounded_rectangle([px(x), px(y - 0.5), px(x + w), px(y + 4.1)], radius=px(0.7), fill=TINT, outline=INK, width=max(1, px(0.2)))
    d.text((px(x + w / 2), px(y + 1.8)), label, font=f, fill=INK, anchor='mm')
    return w

def keys(d, x, y, spec):
    """'Ctrl+N, Ctrl+O' as caps: + joins, comma separates; returns the width"""
    cx = x
    for gi, grp in enumerate(spec.split(', ')):
        if gi: cx += 1.6
        for pi, part in enumerate(grp.split('+')):
            if pi: d.text((px(cx + 0.3), px(y + 1.6)), '+', font=font(REG, 2.4), fill=GREY, anchor='lm'); cx += 1.8
            cx += key(d, cx, y, part) + 0.2
    return cx - x

def wrap(d, text, f, width):
    lines, line = [], ''
    for w in text.split():
        t = (line + ' ' + w).strip()
        if d.textlength(t, font=f) > px(width) and line: lines.append(line); line = w
        else: line = t
    return lines + [line]

def rows(d, k, y, items, colw, mono=True, lead=4.0):
    """a two-column list: a command (typewriter) or keys, and what it does, wrapped"""
    x = panel(k) + M
    width = 100 - 2 * M
    fb = font(REG, 3.0)
    for a, b in items:
        if a is None:                                       # a rule and a little heading
            y += 1.2
            d.rectangle([px(x), px(y), px(x + width), px(y + 0.2)], fill=(190, 190, 196))
            d.text((px(x), px(y + 1.6)), b, font=font(BOLD, 3.0), fill=GREY, anchor='lt'); y += 7.0
            continue
        if mono:
            al = wrap(d, a, font(MONOB, 3.0), colw - 1)
            for i, l in enumerate(al): d.text((px(x), px(y + i * 3.7)), l, font=font(MONOB, 3.0), fill=INK, anchor='lt')
            ah = len(al) * 3.7
        else:
            keys(d, x, y, a); ah = lead
        bl = wrap(d, b, fb, width - colw)
        for i, l in enumerate(bl): d.text((px(x + colw), px(y + i * 3.8)), l, font=fb, fill=INK, anchor='lt')
        y += max(ah, len(bl) * 3.8) + 2.4
    return y

def name(d, x, y, size, light=False):
    f = font(BOLD, size)
    d.text((px(x), px(y)), 'StarStereo', font=f, fill=(255, 255, 255) if light else INK, anchor='lt')
    w = d.textlength('StarStereo', font=f)
    d.text((px(x) + w + px(0.18 * size), px(y)), '93', font=f, fill=SET[1], anchor='lt')

os.makedirs(OUTDIR, exist_ok=True)

# ===== sheet 1: the function keys | StarStereo 93's keys | the cover =====
im1, d = new()
y = head(d, 0, 'The function keys')
d.text((px(panel(0) + M), px(y - 2)), 'The same in StarStereo 93 and StarStereo 3.0.', font=font(REG, 2.9), fill=GREY, anchor='lt')
y += 6
FKEYS = [('F1', 'the keys'), ('F2', 'open'), ('F3', 'Schmidt or Wulff'), ('F4', 'points on, off'), ('F5', 'great circles on, off'),
         ('F6', 'contours: Kamb, 1%, off'), ('F7', 'statistics on, off'), ('F8', 'add data as a layer (93); the picture as PCX (3.0)'),
         ('F9', 'the table (93); the plot or the preview (3.0)'), ('F10', 'the menus'), (':', 'the console (93); the command line (3.0)')]
y = rows(d, 0, y, FKEYS, 14, mono=False, lead=6.2)
y += 3
y = rows(d, 0, y, [(None, 'IN THE FIELD EDITION (1.9)')], 14)
y = rows(d, 0, y, [('open add list del save', 'the data'), ('net poles circles contour', 'the net'),
                   ('screen eps print', 'the screen mode; a figure; the printer'), ('help', 'the commands, all of them')], 30)

y = head(d, 1, 'StarStereo 93: the other keys')
OTHER = [('Ctrl+N, Ctrl+O', 'a new document; open'), ('Ctrl+S', 'save the document'), ('Ctrl+P', 'print the figure'),
         ('Ctrl+C', 'copy: the net, the rows, or the text, by where you are'), ('Ctrl+V', 'paste into the table'),
         ('Ctrl+Z, Ctrl+Y', 'undo; redo'), ('Ctrl+A', 'select all'), ('Alt+F4', 'leave')]
y = rows(d, 1, y, OTHER, 38, mono=False, lead=6.2)
y = rows(d, 1, y, [(None, 'IN THE TABLE')], 38)
y = rows(d, 1, y, [('Tab, PgUp, PgDn', 'move; arrows too'), ('Enter, F2', 'edit the cell; Esc drops the change'),
                   ('Ins, Del', 'insert a row; empty the cell'), ('Ctrl+Del', 'delete the row'), ('Shift+Space', 'select the row')],
         38, mono=False, lead=6.2)
y = rows(d, 1, y, [(None, 'ON THE NET')], 38)
y = rows(d, 1, y, [('click, drag', 'select a point; a lasso'), ('Shift, Ctrl', 'add to the selection; take from it'),
                   ('right button', 'cones, bands, the selection')], 38)

# the cover: navy, the name, a figure's worth of white
x0 = panel(2)
d.rectangle([px(x0), 0, px(SW), px(SH)], fill=NAVY)
for i, s in enumerate((1, 2, 3)):
    d.rectangle([px(x0), px(BL + 128 + i * 1.3), px(SW), px(BL + 128 + i * 1.3 + 0.8)], fill=SET[s])
d.text((px(x0 + M), px(BL + 22)), 'GEOSCIENTIFIC CHAOS UNION', font=font(BOLD, 2.6), fill=PALE, anchor='lt')
name(d, x0 + M, BL + 27, 10.5, light=True)
d.text((px(x0 + M), px(BL + 44)), 'Quick Reference', font=font(REG, 7.0), fill=(255, 255, 255), anchor='lt')
d.text((px(x0 + M), px(BL + 56)), 'Keys and commands', font=font(REG, 3.6), fill=PALE, anchor='lt')
d.text((px(x0 + M), px(BL + 61)), 'StarStereo 93 for Windows', font=font(REG, 3.0), fill=PALE, anchor='lt')
d.text((px(x0 + M), px(BL + 65.5)), 'StarStereo 3.0 for DOS', font=font(REG, 3.0), fill=PALE, anchor='lt')
d.text((px(x0 + M), px(BL + 70)), 'StarStereo 1.9, the Field Edition', font=font(REG, 3.0), fill=PALE, anchor='lt')
NET = sys.argv[3] if len(sys.argv) > 3 else None
if NET:
    from PIL import Image as _I
    n = _I.open(NET).convert('RGBA').resize((px(70), px(70)), _I.LANCZOS)
    im1.paste(n, (px(x0 + 15), px(BL + 96)), n)   # (over the stripes, as on the box's front)
d.text((px(x0 + M), px(BL + 210 - M - 4)), 'SS93-1-QR', font=font(BOLD, 2.6), fill=PALE, anchor='lt')
im1.save(os.path.join(OUTDIR, 'card-1.png'), dpi=(DPI, DPI))

# ===== sheet 2: the commands | StarStereo 3.0 and the console | the back =====
im2, d = new()
y = head(d, 0, 'Commands')
d.text((px(panel(0) + M), px(y - 2)), 'In all three editions, and in scripts (GCS).', font=font(REG, 2.9), fill=GREY, anchor='lt')
y += 6
BOTH = [('open FILE', 'reads a file of measurements'), ('add 045/30 l 200/40', 'types measurements in (l: a line)'),
        ('list', 'lists the rows'), ('del N', 'deletes row N'), ('save [FILE]', 'saves the data'),
        ('save FILE excel', 'with ; and decimal commas, for a Brazilian or European spreadsheet (3.0 and 93)'),
        ('net schmidt|wulff', 'equal-area or equal-angle'), ('poles|circles|stats on|off', 'what is drawn'),
        ('contour kamb|1%|off', 'contours'), ('eps|pdf|dxf|hpgl FILE', 'the figure, for a journal, CAD, a plotter'),
        ('wmf FILE', 'a Windows metafile (3.0 and 93)'), ('run SCRIPT', 'these commands from a file'), ('help, quit', '')]
y = rows(d, 0, y, BOTH, 36)

y = head(d, 1, 'StarStereo 3.0 and the console')
MORE = [('new, table', 'a new dataset; the table or the net'), ('contour modified|kernel', 'modified Kamb; kernel density'),
        ('contour filled on|off', 'the bands filled'), ('select dip > 60', 'rows by an expression; all, none, invert'),
        ('report', 'the statistics in words'), ('sets [auto|em N|kmeans N]', 'joint sets'),
        ('cone, fold', 'Fisher\u2019s cone; the fold from its girdle'), ('weights terzaghi LINE', 'Terzaghi\u2019s weights'),
        ('rotate untilt PLANE', 'back from the bedding\u2019s tilt'), ('rotate north DECL', 'magnetic to true north'),
        ('core [AZI/PL|SURVEY]', 'a core log made planes'), ('angle A B, meet P Q', 'between; where two planes meet'),
        ('undo, redo', '')]
y = rows(d, 1, y, MORE, 40)

# the back: faults and slopes; then the maker
x0 = panel(2)
y = head(d, 2, 'Faults and slopes')
FAULTS = [('faults', 'the kinematic axes'), ('contour dihedra', 'the right dihedra'), ('stress [N]', 'the stress from the faults'),
          ('mohr on|off', 'the Mohr diagram'), ('kinematic FACE [PHI]', 'a slope analysed: planar, wedge, toppling'),
          ('rose [strike|dipdir]', 'a rose diagram')]
y = rows(d, 2, y, FAULTS, 36)
d.rectangle([px(x0), px(BL + 210 - 48), px(SW), px(SH)], fill=NAVY)
for i, s in enumerate((1, 2, 3)):
    d.rectangle([px(x0), px(BL + 210 - 48 - (3 - i) * 1.3), px(SW), px(BL + 210 - 48 - (3 - i) * 1.3 + 0.8)], fill=SET[s])
yy = BL + 210 - 48 + 8
d.text((px(x0 + M), px(yy)), 'The whole of it, and why:', font=font(BOLD, 2.8), fill=(255, 255, 255), anchor='lt')
d.text((px(x0 + M), px(yy + 4.5)), 'the User\u2019s Guide, Appendix B.', font=font(REG, 2.8), fill=PALE, anchor='lt')
d.text((px(x0 + M), px(yy + 13)), 'Geoscientific Chaos Union', font=font(BOLD, 3.0), fill=(255, 255, 255), anchor='lt')
d.text((px(x0 + M), px(yy + 18)), 'gentropic.org/starstereo', font=font(REG, 2.6), fill=PALE, anchor='lt')
d.text((px(x0 + M), px(yy + 23)), 'Free software (MIT). Written in 2026; see NOTE2026.TXT.', font=font(REG, 2.2), fill=PALE, anchor='lt')
im2.save(os.path.join(OUTDIR, 'card-2.png'), dpi=(DPI, DPI))

im1.save(os.path.join(OUTDIR, 'card.pdf'), save_all=True, append_images=[im2], resolution=DPI)
print('card:', os.path.join(OUTDIR, 'card.pdf'))
