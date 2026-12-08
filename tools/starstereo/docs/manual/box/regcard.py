# REGCARD.PY -- the registration card in the box, as a postcard: the Quick Reference's stock (Futura Express's
# "Pop Card e Postal", Cod 57, 150 x 100 mm landscape, colour both sides on 300 g; the template 160 x 110 mm, 5 mm
# bleed). Front: the form -- who, where, which edition on what machine. Back: the address side, as a Brazilian
# postcard has it -- a message on the left, the stamp and the address on the right, the CEP in its boxes.
#   python regcard.py OUTDIR [DPI]
import sys, os
from PIL import Image, ImageDraw, ImageFont, JpegImagePlugin, PdfImagePlugin   # (the PDF writer needs JPEG loaded)

# WHERE IT GOES. The real address is private, and this repository is public: it lives in address.local.json beside
# this script, which git ignores --
#   {"lines": ["the addressee", "StarStereo \u2013 Registro", "the street, number, flat"], "cep": "00000000",
#    "city": "Belo Horizonte \u2013 MG"}
# Without it the card prints a placeholder (a Caixa Postal 0000, a CEP of the form a post-office box has), so the
# design can be worked on and committed with no address in it.
import json
_local = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'address.local.json')
if os.path.exists(_local):
    with open(_local, encoding='utf-8') as fh: _a = json.load(fh)
    ADDRESS, CEP, CITY = _a['lines'], _a['cep'].replace('-', ''), _a['city']
else:
    ADDRESS = ['Geoscientific Chaos Union', 'StarStereo \u2013 Registro', 'Caixa Postal 0000']
    CEP = '30000970'
    CITY = 'Belo Horizonte \u2013 MG'
assert len(CEP) == 8 and CEP.isdigit(), 'the CEP is eight digits'   # the boxes take them one each

OUTDIR = sys.argv[1]
DPI = int(sys.argv[2]) if len(sys.argv) > 2 else 300
MM = DPI / 25.4
def px(mm): return round(mm * MM)
FONTS = 'C:/Users/endar/AppData/Local/Programs/MiKTeX/fonts/opentype/public/tex-gyre/'
def font(name, mm): return ImageFont.truetype(FONTS + name, max(6, round(mm * MM)))
BOLD, REG, MONOB = 'texgyreheros-bold.otf', 'texgyreheros-regular.otf', 'texgyrecursor-bold.otf'
INK, GREY, NAVY, PALE, TINT, RULE = (20, 20, 22), (110, 110, 116), (22, 38, 84), (200, 208, 228), (236, 238, 243), (170, 172, 180)
SET = {1: (205, 35, 30), 2: (30, 80, 190), 3: (235, 150, 20)}
W, H, BL, M = 150.0, 100.0, 5.0, 7.0                       # the card, the bleed, the margin (safe area: 5)
HAIR = max(1, px(0.18))

def new():
    im = Image.new('RGB', (px(W + 2 * BL), px(H + 2 * BL)), (255, 255, 255))
    return im, ImageDraw.Draw(im)

def band(d, title, sub):
    """the navy band across the top, as the Quick Reference's: the name, the card's title; the set colours under it"""
    d.rectangle([0, 0, px(W + 2 * BL), px(BL + 17)], fill=NAVY)
    for i, s in enumerate((1, 2, 3)):
        d.rectangle([0, px(BL + 17 + i * 1.0), px(W + 2 * BL), px(BL + 17 + i * 1.0 + 0.6)], fill=SET[s])
    f = font(BOLD, 6.2)
    d.text((px(BL + M), px(BL + 5)), 'StarStereo', font=f, fill=(255, 255, 255), anchor='lt')
    w = d.textlength('StarStereo', font=f)
    d.text((px(BL + M) + w + px(1.1), px(BL + 5)), '93', font=f, fill=SET[1], anchor='lt')
    d.text((px(BL + W - M), px(BL + 5.2)), title, font=font(BOLD, 3.6), fill=(255, 255, 255), anchor='rt')
    d.text((px(BL + W - M), px(BL + 10.4)), sub, font=font(REG, 2.4), fill=PALE, anchor='rt')

def heading(d, x, y, text):
    d.text((px(x), px(y)), text, font=font(BOLD, 2.6), fill=GREY, anchor='lt')
    return y + 4.6

def field(d, x, y, w, label):
    """a label over a hairline to write on"""
    d.text((px(x), px(y)), label, font=font(REG, 2.0), fill=GREY, anchor='lt')
    d.line([(px(x), px(y + 6.2)), (px(x + w), px(y + 6.2))], fill=RULE, width=HAIR)
    return y + 7.6

def boxes(d, x, y, label, items, w):
    """a question and its tick boxes, wrapped to the width"""
    d.text((px(x), px(y)), label, font=font(REG, 2.0), fill=GREY, anchor='lt')
    y += 3.4
    cx, f = x, font(REG, 2.35)
    for it in items:
        tw = d.textlength(it, font=f) / MM + 4.6
        if cx + tw > x + w: cx, y = x, y + 4.0
        d.rectangle([px(cx), px(y), px(cx + 2.6), px(y + 2.6)], outline=INK, width=HAIR)
        d.text((px(cx + 3.6), px(y + 1.3)), it, font=f, fill=INK, anchor='lm')
        cx += tw + 1.2
    return y + 5.6

os.makedirs(OUTDIR, exist_ok=True)

# ===== the front: the form =====
im1, d = new()
band(d, 'Registration Card', 'Tell us who you are, and we will tell you what comes next')
x1, x2, y0 = BL + M, BL + 80, BL + 23
c1, c2 = 66, BL + W - M - x2
y = heading(d, x1, y0, 'YOU')
for label in ('Name', 'Institution or company', 'Address', 'City, state, postcode, country', 'Telephone, or electronic mail (Internet, BITNET)',
              'Where you found StarStereo'):
    y = field(d, x1, y, c1, label)
field(d, x1, y + 2.0, c1, 'Date, and your signature')
y = heading(d, x2, y0, 'YOUR STARSTEREO')
# (the box holds all three editions, so: the one used most, not the one owned)
y = boxes(d, x2, y, 'The edition you use most', ['93 for Windows', '3.0 for DOS', '1.9, the Field Edition'], c2)
y = boxes(d, x2, y, 'On a', ['8086 or 8088', '286', '386', '486', 'other'], c2)
y = boxes(d, x2, y, 'With', ['VGA', 'EGA', 'CGA', 'Hercules', 'other'], c2)
y = boxes(d, x2, y, 'For', ['mapping', 'mining', 'slopes and tunnels', 'teaching', 'research'], c2)
# what a maker of the day asked: editions it hadn't made, as a wish -- the card claims none of them exists
boxes(d, x2, y, 'Would you like StarStereo for', ['the Macintosh', 'OS/2', 'a UNIX workstation'], c2)
d.text((px(x1), px(BL + H - M - 2.6)), 'We keep your name to tell you of new editions, and give it to no one.',
       font=font(REG, 2.1), fill=GREY, anchor='lt')
d.text((px(BL + W - M), px(BL + H - M + 1.2)), 'SS93-1-RC', font=font(BOLD, 2.0), fill=GREY, anchor='rb')
im1.save(os.path.join(OUTDIR, 'regcard-1.png'), dpi=(DPI, DPI))

# ===== the back: the address side =====
im2, d = new()
xm = BL + 76                                               # the line between the message and the address
d.line([(px(xm), px(BL + 10)), (px(xm), px(BL + H - 10))], fill=RULE, width=HAIR)
# the message: the left half, ruled
f = font(BOLD, 2.6)
d.text((px(BL + M), px(BL + 9)), 'WHAT SHOULD STARSTEREO DO NEXT?', font=f, fill=GREY, anchor='lt')
for k in range(9):
    yy = BL + 21 + k * 7.0
    d.line([(px(BL + M), px(yy)), (px(xm - 5), px(yy)), ], fill=RULE, width=HAIR)
d.text((px(BL + M), px(BL + H - M + 1.2)), 'StarStereo was written in 2026, as if it had shipped in 1993: see NOTE2026.TXT.',
       font=font(REG, 1.8), fill=GREY, anchor='lb')
# the stamp: a dashed box, top right
sx1, sy0, sw, sh = BL + W - M, BL + 7, 22.0, 26.0
sx0 = sx1 - sw
for t in range(0, int(2 * (sw + sh)), 2):
    def at(s):
        if s < sw: return sx0 + s, sy0
        s -= sw
        if s < sh: return sx1, sy0 + s
        s -= sh
        if s < sw: return sx1 - s, sy0 + sh
        return sx0, sy0 + sh - (s - sw)
    a, b = at(t), at(min(t + 1.0, 2 * (sw + sh)))
    d.line([(px(a[0]), px(a[1])), (px(b[0]), px(b[1]))], fill=GREY, width=HAIR)
d.text((px(sx0 + sw / 2), px(sy0 + sh / 2 - 1.8)), 'SELO', font=font(BOLD, 2.6), fill=GREY, anchor='mm')
d.text((px(sx0 + sw / 2), px(sy0 + sh / 2 + 1.8)), 'stamp', font=font(REG, 2.2), fill=GREY, anchor='mm')
d.text((px(xm + 6), px(BL + 9)), 'CART\u00c3O POSTAL', font=font(BOLD, 3.0), fill=NAVY, anchor='lt')
d.text((px(xm + 6), px(BL + 13.4)), 'postcard', font=font(REG, 2.2), fill=GREY, anchor='lt')
# the address, on its lines
ax, ay = xm + 6, BL + 44
lines = [(t, BOLD if k == 0 else REG) for k, t in enumerate(ADDRESS)] + \
        [(CEP[:5] + '-' + CEP[5:] + '  ' + CITY, REG), ('BRASIL', BOLD)]
for k, (t, fn) in enumerate(lines):
    yy = ay + k * 6.4
    d.text((px(ax), px(yy)), t, font=font(fn, 3.0), fill=INK, anchor='ls')
    d.line([(px(ax), px(yy + 1.4)), (px(BL + W - M), px(yy + 1.4))], fill=RULE, width=HAIR)
# the CEP, a digit to a box, five and three, as the Correios ask
cy = ay + len(lines) * 6.4 + 1.0
d.text((px(ax), px(cy + 2.5)), 'CEP', font=font(BOLD, 2.6), fill=GREY, anchor='lm')
bx, bw = ax + 9, 4.6
for i, ch in enumerate(CEP):
    x0 = bx + i * (bw + 0.8) + (2.6 if i >= 5 else 0)
    d.rectangle([px(x0), px(cy), px(x0 + bw), px(cy + 5.0)], outline=INK, width=HAIR)
    d.text((px(x0 + bw / 2), px(cy + 2.6)), ch, font=font(MONOB, 3.4), fill=INK, anchor='mm')
    if i == 4: d.text((px(x0 + bw + 1.7), px(cy + 2.5)), '-', font=font(BOLD, 3.0), fill=INK, anchor='mm')
d.text((px(BL + W - M), px(BL + H - M + 1.2)), 'SS93-1-RC', font=font(BOLD, 2.0), fill=GREY, anchor='rb')
im2.save(os.path.join(OUTDIR, 'regcard-2.png'), dpi=(DPI, DPI))

im1.save(os.path.join(OUTDIR, 'regcard.pdf'), save_all=True, append_images=[im2], resolution=DPI)
print('regcard:', os.path.join(OUTDIR, 'regcard.pdf'))
