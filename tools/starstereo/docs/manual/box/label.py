# LABEL.PY -- the disk's label: a wrap-around 3.5-inch diskette label, 70 x 70 mm (the common size: about 54 mm on the
# front, the rest folded over the back edge, there upside down), printed as Futura Express's custom sticker
# ("Adesivo 100% Personalizavel", cut out singly) with 2 mm of bleed. MEASURE A DISK before ordering: label recesses
# vary by a millimetre or two from maker to maker.
#   python label.py OUTDIR [DPI]
import sys, os
from PIL import Image, ImageDraw, ImageFont, JpegImagePlugin, PdfImagePlugin   # (the PDF writer needs JPEG loaded)

OUTDIR = sys.argv[1]
DPI = int(sys.argv[2]) if len(sys.argv) > 2 else 300
MM = DPI / 25.4
def px(mm): return round(mm * MM)
FONTS = 'C:/Users/endar/AppData/Local/Programs/MiKTeX/fonts/opentype/public/tex-gyre/'
def font(name, mm): return ImageFont.truetype(FONTS + name, max(6, round(mm * MM)))
BOLD, REG = 'texgyreheros-bold.otf', 'texgyreheros-regular.otf'
INK, GREY, NAVY, PALE = (20, 20, 22), (110, 110, 116), (22, 38, 84), (200, 208, 228)
SET = {1: (205, 35, 30), 2: (30, 80, 190), 3: (235, 150, 20)}
LW, LH, FRONT, BL = 70.0, 70.0, 54.0, 2.0                    # the label; its front part; the bleed

im = Image.new('RGB', (px(LW + 2 * BL), px(LH + 2 * BL)), (255, 255, 255))
d = ImageDraw.Draw(im)
X, Y = BL, BL                                                # the label's top left (trim)
M = 4.0

# ---- the front: the maker, the name, which disk, what's on it; the navy band at its foot ----
d.text((px(X + M), px(Y + M)), 'GEOSCIENTIFIC CHAOS UNION', font=font(BOLD, 1.9), fill=GREY, anchor='lt')
f = font(BOLD, 8.0)
d.text((px(X + M - 0.4), px(Y + M + 3.2)), 'StarStereo', font=f, fill=INK, anchor='lt')
w = d.textlength('StarStereo', font=f)
d.text((px(X + M) + w + px(1.4), px(Y + M + 3.2)), '93', font=f, fill=SET[1], anchor='lt')
d.text((px(X + M), px(Y + M + 13.5)), 'Disk 1 of 1', font=font(BOLD, 3.0), fill=INK, anchor='lt')
d.text((px(X + LW - M), px(Y + M + 13.5)), '3\u00bd-inch 1.44 MB', font=font(REG, 2.6), fill=GREY, anchor='rt')
for i, s in enumerate((1, 2, 3)):
    d.rectangle([px(X + M + i * 5.5), px(Y + M + 18.6), px(X + M + i * 5.5 + 4.8), px(Y + M + 19.3)], fill=SET[s])
for i, t in enumerate(('StarStereo 93 for Windows, and Setup', 'StarStereo 3.0 for DOS', 'StarStereo 1.9, the Field Edition',
                       'the samples and the scripts')):
    d.text((px(X + M), px(Y + M + 21.5 + i * 3.3)), t, font=font(REG, 2.4), fill=INK, anchor='lt')
yb = Y + FRONT - 9.5
d.rectangle([0, px(yb), im.width, px(Y + FRONT)], fill=NAVY)
d.text((px(X + M), px(yb + 2.6)), 'Install: run SETUP.EXE (Windows), or INSTALL (DOS).', font=font(REG, 2.0), fill=(255, 255, 255), anchor='lt')
d.text((px(X + M), px(yb + 5.6)), 'SS93-1-D1', font=font(BOLD, 2.0), fill=PALE, anchor='lt')
d.text((px(X + LW - M), px(yb + 5.6)), '\u00a9 2026 GCU \u00b7 MIT', font=font(REG, 2.0), fill=PALE, anchor='rt')

# ---- the fold, and the back part: upside down, so it reads when the disk is turned over ----
back = Image.new('RGB', (px(LW + 2 * BL), px(LH - FRONT + BL)), NAVY)
bd = ImageDraw.Draw(back)
bd.text((px(BL + M), px(3.5)), 'StarStereo 93  \u00b7  Disk 1 of 1', font=font(BOLD, 2.6), fill=(255, 255, 255), anchor='lt')
bd.text((px(BL + M), px(8.0)), 'gentropic.org/starstereo  \u00b7  written in 2026; see NOTE2026.TXT', font=font(REG, 1.9), fill=PALE, anchor='lt')
im.paste(back.rotate(180), (0, px(Y + FRONT)))
os.makedirs(OUTDIR, exist_ok=True)
im.save(os.path.join(OUTDIR, 'label.png'), dpi=(DPI, DPI))
im.save(os.path.join(OUTDIR, 'label.pdf'), resolution=DPI)
# a proof: the trim and the fold marked
pr = im.copy(); pd = ImageDraw.Draw(pr)
pd.rectangle([px(X), px(Y), px(X + LW), px(Y + LH)], outline=(255, 0, 255), width=max(1, px(0.2)))
for xx in range(px(X), px(X + LW), px(1.6)):
    pd.line([(xx, px(Y + FRONT)), (xx + px(0.8), px(Y + FRONT))], fill=(255, 0, 255), width=max(1, px(0.2)))
pr.save(os.path.join(OUTDIR, 'label-proof.png'))
print('label:', os.path.join(OUTDIR, 'label.pdf'))
