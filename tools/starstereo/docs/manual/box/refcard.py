# REFCARD.PY -- the quick-reference card in the box, as a postcard: Futura Express's "Pop Card e Postal" (Cod 57),
# 150 x 100 mm landscape, colour both sides on 300 g card (the template: 160 x 110 mm, 5 mm bleed). Front: the function
# keys (the same in StarStereo 93 and 3.0) and StarStereo 93's own; back: the commands of all three editions. The
# rest -- the table's keys, 3.0's commands, faults and slopes -- is the manual's (Appendix B), whose tables these
# follow: keep them in step.
#   python refcard.py OUTDIR [DPI]
import sys, os
from PIL import Image, ImageDraw, ImageFont, JpegImagePlugin, PdfImagePlugin   # (the PDF writer needs JPEG loaded)

OUTDIR = sys.argv[1]
DPI = int(sys.argv[2]) if len(sys.argv) > 2 else 300
MM = DPI / 25.4
def px(mm): return round(mm * MM)
FONTS = 'C:/Users/endar/AppData/Local/Programs/MiKTeX/fonts/opentype/public/tex-gyre/'
def font(name, mm): return ImageFont.truetype(FONTS + name, max(6, round(mm * MM)))
BOLD, REG, MONOB = 'texgyreheros-bold.otf', 'texgyreheros-regular.otf', 'texgyrecursor-bold.otf'
INK, GREY, NAVY, PALE, TINT = (20, 20, 22), (110, 110, 116), (22, 38, 84), (200, 208, 228), (236, 238, 243)
SET = {1: (205, 35, 30), 2: (30, 80, 190), 3: (235, 150, 20)}
W, H, BL, M = 150.0, 100.0, 5.0, 7.0                       # the card, the bleed, the margin (safe area: 5)

def new():
    im = Image.new('RGB', (px(W + 2 * BL), px(H + 2 * BL)), (255, 255, 255))
    return im, ImageDraw.Draw(im)

def band(d, title, sub):
    """the navy band across the top: the name, the card's title; the set colours under it"""
    d.rectangle([0, 0, px(W + 2 * BL), px(BL + 17)], fill=NAVY)
    for i, s in enumerate((1, 2, 3)):
        d.rectangle([0, px(BL + 17 + i * 1.0), px(W + 2 * BL), px(BL + 17 + i * 1.0 + 0.6)], fill=SET[s])
    f = font(BOLD, 6.2)
    d.text((px(BL + M), px(BL + 5)), 'StarStereo', font=f, fill=(255, 255, 255), anchor='lt')
    w = d.textlength('StarStereo', font=f)
    d.text((px(BL + M) + w + px(1.1), px(BL + 5)), '93', font=f, fill=SET[1], anchor='lt')
    d.text((px(BL + W - M), px(BL + 5.2)), title, font=font(BOLD, 3.6), fill=(255, 255, 255), anchor='rt')
    d.text((px(BL + W - M), px(BL + 10.4)), sub, font=font(REG, 2.4), fill=PALE, anchor='rt')

def key(d, x, y, label):
    f = font(BOLD, 2.3)
    w = d.textlength(label, font=f) / MM + 2.2
    d.rounded_rectangle([px(x), px(y - 0.3), px(x + w), px(y + 3.3)], radius=px(0.6), fill=TINT, outline=INK, width=max(1, px(0.18)))
    d.text((px(x + w / 2), px(y + 1.5)), label, font=f, fill=INK, anchor='mm')
    return w

def keys(d, x, y, spec):
    cx = x
    for gi, grp in enumerate(spec.split(', ')):
        if gi: cx += 1.2
        for pi, part in enumerate(grp.split('+')):
            if pi: d.text((px(cx + 0.2), px(y + 1.5)), '+', font=font(REG, 2.2), fill=GREY, anchor='lm'); cx += 1.5
            cx += key(d, cx, y, part) + 0.15
    return cx - x

def heading(d, x, y, text):
    d.text((px(x), px(y)), text, font=font(BOLD, 2.6), fill=GREY, anchor='lt')
    return y + 4.6

def keyrows(d, x, y, items, colw, step=4.0):
    for a, b in items:
        keys(d, x, y, a)
        d.text((px(x + colw), px(y + 0.2)), b, font=font(REG, 2.45), fill=INK, anchor='lt')
        y += step
    return y

def cmdrows(d, x, y, items, colw, step=3.6):
    for a, b in items:
        d.text((px(x), px(y)), a, font=font(MONOB, 2.35), fill=INK, anchor='lt')
        d.text((px(x + colw), px(y + 0.1)), b, font=font(REG, 2.3), fill=INK, anchor='lt')
        y += step
    return y

os.makedirs(OUTDIR, exist_ok=True)

# ===== the front: the keys =====
im1, d = new()
band(d, 'Quick Reference', 'Windows \u00b7 DOS \u00b7 the Field Edition')
x1, x2, y0 = BL + M, BL + 80, BL + 23
y = heading(d, x1, y0, 'THE FUNCTION KEYS  (93 AND 3.0)')
y = keyrows(d, x1, y, [('F1', 'the keys'), ('F2', 'open'), ('F3', 'Schmidt or Wulff'), ('F4', 'points on, off'),
                   ('F5', 'great circles on, off'), ('F6', 'contours: Kamb, 1%, off'), ('F7', 'statistics on, off'),
                   ('F8', 'add a layer (93); a PCX (3.0)'), ('F9', 'the table (93); the plot (3.0)'), ('F10', 'the menus'),
                   (':', 'the console; the command line')], 10)
y = heading(d, x1, y + 1.2, 'THE FIELD EDITION (1.9): TYPE')
cmdrows(d, x1, y, [('open add list del save', 'the data'), ('net poles circles contour', 'the net'),
                   ('screen eps print help', '')], 44)
y = heading(d, x2, y0, 'STARSTEREO 93')
y = keyrows(d, x2, y, [('Ctrl+N, Ctrl+O', 'new; open'), ('Ctrl+S', 'save'), ('Ctrl+P', 'print the figure'),
                       ('Ctrl+C, Ctrl+V', 'copy; paste'), ('Ctrl+Z, Ctrl+Y', 'undo; redo'), ('Alt+F4', 'leave')], 31)
y = heading(d, x2, y + 1.4, 'ON THE NET')
y = cmdrows(d, x2, y, [('click, drag', 'a point; a lasso'), ('Shift, Ctrl', 'add; take away'), ('right button', 'cones, bands')], 31)
y = heading(d, x2, y + 1.2, 'IN THE TABLE')
keyrows(d, x2, y, [('Enter, F2', 'edit the cell'), ('Ins, Ctrl+Del', 'a row in; one out'), ('Shift+Space', 'select the row')], 31)
d.text((px(BL + W - M), px(BL + H - M + 1.2)), 'SS93-1-QR', font=font(BOLD, 2.0), fill=GREY, anchor='rb')
im1.save(os.path.join(OUTDIR, 'refcard-1.png'), dpi=(DPI, DPI))

# ===== the back: the commands =====
im2, d = new()
band(d, 'Commands', 'In all three editions, and in scripts (GCS)')
y = heading(d, x1, y0, 'THE DATA')
y = cmdrows(d, x1, y, [('open FILE', 'read measurements'), ('add 045/30 l 200/40', 'type them in (l: a line)'),
                       ('list', 'the rows'), ('del N', 'delete row N'), ('save [FILE]', 'save the data'),
                       ('save FILE excel', 'for Excel, with ; (3.0, 93)')], 33)
y = heading(d, x1, y + 1.4, 'SCRIPTS')
y = cmdrows(d, x1, y, [('run SCRIPT', 'commands from a file'), ('help, quit', '')], 33)
y = heading(d, x1, y + 1.2, 'SETS AND STATISTICS (3.0, CONSOLE)')
cmdrows(d, x1, y, [('select dip > 60', 'rows by an expression'), ('sets auto', 'the joint sets, found'),
                   ('report', 'the statistics in words'), ('cone, fold', 'Fisher’s cone; the fold')], 33)
y = heading(d, x2, y0, 'THE NET AND THE FIGURE')
y = cmdrows(d, x2, y, [('net schmidt|wulff', 'equal-area; equal-angle'), ('poles on|off', 'the poles'),
                       ('circles on|off', 'the great circles'), ('stats on|off', 'the statistics'),
                       ('contour kamb|1%|off', 'contours'), ('eps|pdf FILE', 'the figure, for print'),
                       ('dxf|hpgl FILE', 'for CAD; a plotter'), ('wmf FILE', 'a metafile (3.0, 93)')], 30)
y = heading(d, x2, y + 1.2, 'FAULTS AND SLOPES (3.0, CONSOLE)')
cmdrows(d, x2, y, [('kinematic 135/60 30', 'a slope analysed'), ('stress, mohr on', 'the stress; Mohr'),
                   ('contour dihedra', 'the right dihedra'), ('rose dipdir', 'a rose diagram')], 30)
d.text((px(x2), px(BL + H - M - 2.6)), 'The rest, and why: the User\u2019s Guide, Appendix B.', font=font(REG, 2.1), fill=GREY, anchor='lt')
d.text((px(x1), px(BL + H - M - 2.6)), 'gentropic.org/starstereo', font=font(REG, 2.1), fill=GREY, anchor='lt')
im2.save(os.path.join(OUTDIR, 'refcard-2.png'), dpi=(DPI, DPI))

im1.save(os.path.join(OUTDIR, 'refcard.pdf'), save_all=True, append_images=[im2], resolution=DPI)
print('refcard:', os.path.join(OUTDIR, 'refcard.pdf'))
