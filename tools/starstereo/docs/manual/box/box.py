# BOX.PY -- the whole box, flat, on Futura Express's E07 template (180 x 220 x 40 mm; the sheet 464.6 x 337.7 mm with
# 5 mm of bleed): the front (front.py), the back, the two sides, the top and bottom flaps. The glue flap stays blank
# (the template: "no printing"); the side dust flaps and the tuck tabs too (inside the box). Writes the artwork at the
# template's size, and a proof with the template's own lines laid over it.
#   python box.py GRID.TXT POLES.JSON OUTDIR [DPI] [TEMPLATE.PDF]
import sys, os, math, subprocess
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter, JpegImagePlugin, PdfImagePlugin   # (the PDF writer needs JPEG loaded)

GRID, POLES, OUTDIR = sys.argv[1], sys.argv[2], sys.argv[3]
DPI = int(sys.argv[4]) if len(sys.argv) > 4 else 150
TEMPLATE = sys.argv[5] if len(sys.argv) > 5 else None
HERE = os.path.dirname(os.path.abspath(__file__))
SHOTS = os.path.join(HERE, '..', 'figures', 'shots')
MM = DPI / 25.4
def px(mm): return round(mm * MM)
FONTS = 'C:/Users/endar/AppData/Local/Programs/MiKTeX/fonts/opentype/public/tex-gyre/'
def font(name, mm): return ImageFont.truetype(FONTS + name, max(6, round(mm * MM)))
BOLD, REG = 'texgyreheros-bold.otf', 'texgyreheros-regular.otf'
INK, GREY, NAVY, PALE = (20, 20, 22), (110, 110, 116), (22, 38, 84), (200, 208, 228)
SET = {1: (205, 35, 30), 2: (30, 80, 190), 3: (235, 150, 20)}

# ---- the template's geometry (mm, the sheet's top left; read from its PDF): panels at their trim ----
SHEET = (464.6, 337.7)
FRONT = (20.0, 58.9, 180.0, 219.8)
SIDE1 = (199.9, 58.9, 39.9, 219.8)
BACK = (239.8, 58.9, 179.9, 219.8)
SIDE2 = (419.7, 58.9, 39.9, 219.8)
TOP = (20.0, 18.8, 180.0, 40.1)                           # (folds over the top; joined to the front)
BOTTOM = (20.0, 278.7, 180.0, 40.1)                       # (folds under; joined to the front)
BAND = 40.0                                                # the navy band at the foot of front, sides and back

sheet = Image.new('RGB', (px(SHEET[0]), px(SHEET[1])), (255, 255, 255))
d = ImageDraw.Draw(sheet)

# ---- the navy band, round the box: front, sides, back, at one height, bled past the far side's edge ----
yb = FRONT[1] + FRONT[3] - BAND
d.rectangle([px(FRONT[0]), px(yb), px(SHEET[0]), px(FRONT[1] + FRONT[3])], fill=NAVY)
for k, s in enumerate((1, 2, 3)):
    y0 = yb - (3 - k) * 1.1
    d.rectangle([px(FRONT[0]), px(y0), px(SHEET[0]), px(y0 + 0.7)], fill=SET[s])
# the bottom flap: navy, bled past its cut edges
d.rectangle([px(BOTTOM[0] - 5), px(BOTTOM[1]), px(BOTTOM[0] + BOTTOM[2] + 5), px(BOTTOM[1] + BOTTOM[3] + 5)], fill=NAVY)

# ---- the front: front.py's panel, placed at its trim ----
fp = os.path.join(OUTDIR, 'front-panel.png')
args = [sys.executable, os.path.join(HERE, 'front.py'), GRID, POLES, fp, str(DPI), os.path.join(SHOTS, 'star30-welcome.png'),
        os.path.join(HERE, 'shots', 'star93-wfw.png')]
subprocess.run(args, check=True)
front = Image.open(fp).convert('RGB').resize((px(FRONT[2]), px(FRONT[3])), Image.LANCZOS)
sheet.paste(front, (px(FRONT[0]), px(FRONT[1])))
d = ImageDraw.Draw(sheet)

def name(x, y, size, light=False):
    """the name, as on the front: StarStereo in ink (or white), 93 in set 1's red"""
    f = font(BOLD, size)
    d.text((px(x), px(y)), 'StarStereo', font=f, fill=(255, 255, 255) if light else INK, anchor='lt')
    w = d.textlength('StarStereo', font=f)
    d.text((px(x) + w + px(0.18 * size), px(y)), '93', font=f, fill=SET[1], anchor='lt')

def screen(img, x, y, w, caption=None):
    """a screen shot, framed and shadowed, as on the front"""
    global d
    sh = Image.open(img).convert('RGB')
    sw = px(w); shh = round(sw * sh.height / sh.width); fr = px(1.2)
    sh = sh.resize((sw, shh), Image.LANCZOS)
    X, Y = px(x), px(y)
    shadow = Image.new('RGBA', sheet.size, (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rectangle([X + px(1.3), Y + px(1.8), X + sw + 2 * fr + px(1.3), Y + shh + 2 * fr + px(1.8)], fill=(0, 0, 0, 80))
    out = Image.alpha_composite(sheet.convert('RGBA'), shadow.filter(ImageFilter.GaussianBlur(px(1.4)))).convert('RGB')
    sheet.paste(out)
    d = ImageDraw.Draw(sheet)
    d.rectangle([X, Y, X + sw + 2 * fr, Y + shh + 2 * fr], fill=(28, 28, 30))
    sheet.paste(sh, (X + fr, Y + fr))
    if caption: d.text((X, Y + shh + 2 * fr + px(1.4)), caption, font=font(REG, 2.0), fill=GREY, anchor='lt')
    return (shh + 2 * fr) / MM

# ---- the back ----
bx, by = BACK[0] + 14, BACK[1] + 14
d.text((px(bx), px(by)), 'GEOSCIENTIFIC CHAOS UNION', font=font(BOLD, 2.6), fill=GREY, anchor='lt')
name(bx, by + 4.5, 9)
d.text((px(bx), px(by + 16)), 'The stereonet, from the outcrop to the report.', font=font(REG, 4.0), fill=INK, anchor='lt')
y = by + 24
for k, s in enumerate((1, 2, 3)):
    d.rectangle([px(bx + k * 9), px(y), px(bx + k * 9 + 8), px(y + 1.2)], fill=SET[s])
d.rectangle([px(bx + 27), px(y + 0.45), px(BACK[0] + BACK[2] - 14), px(y + 0.7)], fill=(200, 200, 205))

FEATURES = [
    ('The net', 'planes and lines, poles and great circles, on the equal-area or the equal-angle net; Kamb, 1%, modified Kamb and kernel contours'),
    ('Statistics', 'eigenvectors and Woodcock\u2019s K; Fisher, Kent and Bingham cones; weights; the sets found for you, a layer each'),
    ('Faults', 'kinematic axes, right dihedra, the stress inverted from the slips, slip and dilation tendency, the Mohr diagram'),
    ('Rock slopes', 'kinematic analysis of a face: planar sliding, wedges and flexural toppling, drawn on the net; roses'),
    ('Geometry', 'oriented core from alpha and beta, folds, rotations, the blind zone of a hole'),
    ('Reports and figures', 'a report in words, from your own templates; figures to EPS, PDF, DXF, HP-GL and the clipboard'),
    ('Scripts', 'GCS, one command language in all three editions: a script written in the field runs at the desk'),
]
y += 6
fh, fb = font(BOLD, 3.0), font(REG, 2.75)
colw = BACK[2] - 28
for head, body in FEATURES:
    d.text((px(bx), px(y)), head, font=fh, fill=INK, anchor='lt')
    words, line, lines = body.split(), '', []
    for w_ in words:                                          # (wrapped to the column)
        t = (line + ' ' + w_).strip()
        if d.textlength(t, font=fb) > px(colw - 32): lines.append(line); line = w_
        else: line = t
    lines.append(line)
    for i, l in enumerate(lines):
        d.text((px(bx + 32), px(y + 0.2 + i * 3.7)), l, font=fb, fill=INK, anchor='lt')
    y += max(1, len(lines)) * 3.7 + 2.2

# two screens: the Field Edition on CGA, StarStereo 3.0's kinematic analysis
y += 1.5
sw = (colw - 6) / 2
h1 = screen(os.path.join(SHOTS, 'star19-welcome.png'), bx, y, sw - 2.4, 'StarStereo 1.9, the Field Edition, on CGA.')
screen(os.path.join(SHOTS, 'star30-kin-report.png'), bx + sw + 6, y, sw - 2.4, 'StarStereo 3.0: a slope\u2019s kinematic analysis.')

# the band: what it needs, what's in the box
yy = yb + 5
d.text((px(bx), px(yy)), 'WHAT IT NEEDS', font=font(BOLD, 2.6), fill=PALE, anchor='lt')
NEEDS = [('StarStereo 93', 'Windows 3.1 or Windows for Workgroups 3.11 with Win32s 1.30c; Windows 95 and every Windows since'),
         ('StarStereo 3.0', 'a 386 or better, MS-DOS, VGA'),
         ('StarStereo 1.9', 'any PC from an 8086, DOS 2.11 or later, 96 KB free; CGA, Hercules, EGA, MCGA, VGA or text; the NEC PC-98')]
for i, (a, b) in enumerate(NEEDS):
    d.text((px(bx), px(yy + 4.5 + i * 4.0)), a, font=font(BOLD, 2.5), fill=(255, 255, 255), anchor='lt')
    d.text((px(bx + 22), px(yy + 4.5 + i * 4.0)), b, font=font(REG, 2.4), fill=PALE, anchor='lt')
d.text((px(bx), px(yy + 18.5)), 'IN THE BOX', font=font(BOLD, 2.6), fill=PALE, anchor='lt')
d.text((px(bx), px(yy + 23)), 'The three programs, the samples and the scripts on one 3\u00bd-inch 1.44 MB disk; the User\u2019s Guide.',
       font=font(REG, 2.4), fill=(255, 255, 255), anchor='lt')
d.text((px(bx), px(yy + 28.5)), 'StarStereo was written in 2026, as if it had shipped in 1993: see NOTE2026.TXT. The software is real, and free (MIT).  gentropic.org/starstereo',
       font=font(REG, 1.9), fill=PALE, anchor='lt')

# ---- the sides: the name running down them, the edition line in the band ----
def side(panel):
    """a side: the maker, a small net (the front's figure), the name running down, the set colours; the editions in
    the band"""
    x, y, w, h = panel
    cx = x + w / 2
    dd = ImageDraw.Draw(sheet)
    dd.text((px(cx), px(y + 9)), 'GEOSCIENTIFIC', font=font(BOLD, 2.1), fill=GREY, anchor='mt')
    dd.text((px(cx), px(y + 12)), 'CHAOS UNION', font=font(BOLD, 2.1), fill=GREY, anchor='mt')
    D = 27.0
    netim = Image.open(SIDENET).convert('RGBA').resize((px(D), px(D)), Image.LANCZOS)
    sheet.paste(netim, (px(cx - D / 2), px(y + 18)), netim)
    dd = ImageDraw.Draw(sheet)
    dd.line([(px(cx), px(y + 17.6)), (px(cx), px(y + 16.2))], fill=INK, width=max(1, px(0.3)))
    top = y + 18 + D + 8                                    # the name, running down from here
    L = yb - 8 - top
    tile = Image.new('RGBA', (px(L), px(w)), (0, 0, 0, 0))
    td = ImageDraw.Draw(tile)
    f = font(BOLD, 15)
    td.text((0, px(w / 2) - px(3)), 'StarStereo', font=f, fill=INK, anchor='lm')
    tw = td.textlength('StarStereo', font=f)
    td.text((tw + px(2.6), px(w / 2) - px(3)), '93', font=f, fill=SET[1], anchor='lm')
    td.text((0, px(w / 2) + px(9)), 'Stereographic analysis of structural data', font=font(REG, 3.2), fill=GREY, anchor='lm')
    rot = tile.rotate(-90, expand=True)                    # (reads top to bottom, as a box stands on the shelf)
    sheet.paste(rot, (px(x), px(top)), rot)
    dd = ImageDraw.Draw(sheet)
    for k, s_ in enumerate((1, 2, 3)):                      # the set colours, under the name
        dd.rectangle([px(cx - 13 + k * 9), px(yb - 6.5), px(cx - 13 + k * 9 + 8), px(yb - 5.3)], fill=SET[s_])
    fs = font(BOLD, 2.6)
    for i, t in enumerate(('Windows', 'MS-DOS', 'Field Edition')):
        dd.text((px(cx), px(yb + 9 + i * 6.5)), t, font=fs, fill=(255, 255, 255), anchor='mt')
    dd.text((px(cx), px(yb + 30)), '3½-inch disk', font=font(REG, 2.2), fill=PALE, anchor='mt')
SIDENET = os.path.join(OUTDIR, 'side-net.png')
subprocess.run([sys.executable, os.path.join(HERE, 'front.py'), GRID, POLES, SIDENET, str(DPI)], check=True,
               env={**os.environ, 'FRONT_NET_ONLY': '27'})
side(SIDE1); side(SIDE2)

# ---- the top flap: the name, read from the front ----
x, y, w, h = TOP
name(x + 14, y + 10, 9)
d.text((px(x + 14), px(y + 25)), 'Stereographic analysis of structural data', font=font(REG, 3.4), fill=GREY, anchor='lt')
for k, s in enumerate((1, 2, 3)):
    d.rectangle([px(x + w - 14 - (3 - k) * 9), px(y + 26), px(x + w - 14 - (3 - k) * 9 + 8), px(y + 27.2)], fill=SET[s])

# ---- the bottom flap: the maker, the part number, the honest line ----
x, y, w, h = BOTTOM
d.text((px(x + 14), px(y + 10)), 'Geoscientific Chaos Union', font=font(BOLD, 4.0), fill=(255, 255, 255), anchor='lt')
d.text((px(x + 14), px(y + 17)), 'StarStereo 93 \u00b7 StarStereo 3.0 for DOS \u00b7 StarStereo 1.9, the Field Edition', font=font(REG, 2.6), fill=PALE, anchor='lt')
d.text((px(x + 14), px(y + 22)), 'Copyright \u00a9 2026 Geoscientific Chaos Union. Free software (MIT). Made in 2026; see NOTE2026.TXT.', font=font(REG, 2.2), fill=PALE, anchor='lt')
d.text((px(x + w - 14), px(y + 10)), 'SS93-1', font=font(BOLD, 4.0), fill=(255, 255, 255), anchor='rt')

os.makedirs(OUTDIR, exist_ok=True)
art = os.path.join(OUTDIR, 'box-art.png')
sheet.save(art, dpi=(DPI, DPI))
pdf = os.path.join(OUTDIR, 'box-art.pdf')
sheet.save(pdf, resolution=DPI)
print('box:', art, pdf, sheet.size)

# ---- the proof: the template's own lines (its PDF, rasterised) laid over the art ----
if TEMPLATE:
    tmp = os.path.join(OUTDIR, 'template')
    subprocess.run(['pdftoppm', '-r', str(DPI), '-png', '-singlefile', TEMPLATE, tmp], check=True)
    t = Image.open(tmp + '.png').convert('RGB').resize(sheet.size)
    ta = np.asarray(t).astype(int)
    lines = (ta.sum(axis=2) < 200) | ((ta[..., 1] > 200) & (ta[..., 2] < 80))   # (its dark fold/cut lines; its yellow marks)
    proof = np.asarray(sheet).copy()
    proof[lines] = [255, 0, 255]
    Image.fromarray(proof).save(os.path.join(OUTDIR, 'box-proof.png'))
    print('proof:', os.path.join(OUTDIR, 'box-proof.png'))
