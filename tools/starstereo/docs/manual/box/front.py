# FRONT.PY -- the box's front (Futura Express E07: 180 x 220 mm). A white box, as professional software came in 1993:
# the name large in black, a thin rule in the three sets' colours, and one figure -- the road cut on the Schmidt net as
# StarStereo draws it: the Kamb density at the net's own four levels (2 4 6 8 sigma) as grey tints with their contour
# lines, from the engine's counts (density.c -> grid.txt), and each joint's pole a dot in its set's colour (cover.json,
# from the engine too).
#   python front.py GRID.TXT POLES.JSON OUT.PNG [DPI] [DOS-SHOT.PNG] [WINDOWS-SHOT.PNG]
import sys, os, math, json
import numpy as np
from PIL import Image, ImageDraw, ImageFont

GRID, POLES, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
DPI = int(sys.argv[4]) if len(sys.argv) > 4 else 150
MM = DPI / 25.4
W, H = round(180 * MM), round(220 * MM)
FONTS = 'C:/Users/endar/AppData/Local/Programs/MiKTeX/fonts/opentype/public/tex-gyre/'
def font(name, mm): return ImageFont.truetype(FONTS + name, max(6, round(mm * MM)))
BOLD, REG = 'texgyreheros-bold.otf', 'texgyreheros-regular.otf'
INK, GREY = (20, 20, 22), (110, 110, 116)
SET = {1: (205, 35, 30), 2: (30, 80, 190), 3: (235, 150, 20), 0: (120, 120, 126)}

# ---- the counts and the net's four levels (net_threshold: (L + 3) sd, sd = 3n / (n + 9); checked) ----
L = open(GRID).read().split('\n')
g, n = map(int, L[0].split())
th = list(map(float, L[1].split()))
counts = np.array([list(map(int, l.split())) for l in L[2:g + 2]], dtype=float)
sd = 3 * n / (n + 9)
for k, t in enumerate(th):
    assert abs((2 * k + 2 + 3) * sd - t) < 0.01, (k, t)
planes = json.load(open(POLES))['planes']
def smooth(a, r):
    '''a hair of smoothing for print (whole-number counts: their contours come out ragged): a gaussian of r nodes,
    over the net only'''
    k = np.exp(-0.5 * (np.arange(-3 * r, 3 * r + 1) / r) ** 2); k /= k.sum()
    m = a >= 0; z = np.where(m, a, 0.0)
    conv = lambda v: np.apply_along_axis(lambda q: np.convolve(q, k, 'same'), 0, np.apply_along_axis(lambda q: np.convolve(q, k, 'same'), 1, v))
    return np.where(m, conv(z) / np.maximum(conv(m.astype(float)), 1e-9), -1)
counts = smooth(counts, 3)

def field(D):
    """the counts over a D x D raster of the net (bilinear between the grid's nodes); nan off the net"""
    u = np.linspace(-1, 1, D)
    X, Y = np.meshgrid(u, u)
    gi = np.clip((X + 1) / 2 * (g - 1), 0, g - 1.001); gj = np.clip((Y + 1) / 2 * (g - 1), 0, g - 1.001)   # (row 0 north)
    i0, j0 = gi.astype(int), gj.astype(int); fx, fy = gi - i0, gj - j0
    c = np.where(counts < 0, 0, counts)
    v = c[j0, i0] * (1 - fx) * (1 - fy) + c[j0, i0 + 1] * fx * (1 - fy) + c[j0 + 1, i0] * (1 - fx) * fy + c[j0 + 1, i0 + 1] * fx * fy
    return np.where(X ** 2 + Y ** 2 <= 1, v, np.nan)

def net(D):
    """the figure, D px across (drawn 3x, then reduced): tints, contour lines, graticule, poles, primitive"""
    S = 3 * D
    v = field(S)
    lev = np.zeros(v.shape, int)
    for t in th: lev += (np.nan_to_num(v) >= t)
    tints = np.array([[255, 255, 255], [232, 232, 234], [208, 208, 212], [182, 182, 188], [152, 152, 160]], np.uint8)
    img = tints[lev]
    edge = np.zeros(v.shape, bool)                          # the contour lines: where the level changes
    edge[:-1, :] |= lev[:-1, :] != lev[1:, :]; edge[:, :-1] |= lev[:, :-1] != lev[:, 1:]
    sc = max(0.4, D / (96 * MM))                            # (a smaller net: thinner lines, as drawn smaller)
    lw = max(1, round(0.18 * MM * 3 * sc))
    for _ in range(lw - 1):
        e2 = edge.copy(); e2[1:, :] |= edge[:-1, :]; e2[:, 1:] |= edge[:, :-1]; edge = e2
    img[edge] = [60, 60, 66]
    inside = ~np.isnan(v)
    rgba = np.zeros((S, S, 4), np.uint8); rgba[..., :3] = img; rgba[..., 3] = inside * 255
    im = Image.fromarray(rgba, 'RGBA')
    d = ImageDraw.Draw(im)
    r, c0 = S / 2, S / 2
    gl = max(1, round(0.1 * MM * 3 * sc))
    for k in range(1, 18):                                # the graticule: great circles through N-S every 10 deg
        a = math.radians(k * 10 - 90); pts = []
        for t in np.linspace(-89.9, 89.9, 181):
            p = math.radians(t)
            e, nn, uu = math.cos(p) * math.sin(a), math.sin(p), -math.cos(p) * math.cos(a)
            rr = math.sqrt(2) * math.sin(math.acos(max(-1, min(1, -uu))) / 2); hz = math.hypot(e, nn) or 1
            pts.append((c0 + r * rr * e / hz, c0 - r * rr * nn / hz))
        d.line(pts, fill=(160, 160, 168, 255), width=gl)
    for k in range(1, 18):                                # and small circles round N-S
        b = math.radians(k * 10); pts = []
        for t in np.linspace(0, math.pi, 181):
            e, nn, uu = math.sin(b) * math.cos(t), math.cos(b), -math.sin(b) * math.sin(t)
            rr = math.sqrt(2) * math.sin(math.acos(max(-1, min(1, -uu))) / 2); hz = math.hypot(e, nn) or 1
            pts.append((c0 + r * rr * e / hz, c0 - r * rr * nn / hz))
        d.line(pts, fill=(160, 160, 168, 255), width=gl)
    pr = 0.85 * MM * 3 * max(0.4, D / (96 * MM))          # the poles: a dot each (scaled with the net), its set colour, a white ring
    for p in sorted(planes, key=lambda q: q['set'] != 0):
        t, pl = math.radians((p['dd'] + 180) % 360), math.radians(90 - p['dip'])
        rr = math.sqrt(2) * math.sin((math.pi / 2 - pl) / 2)
        x, y = c0 + r * rr * math.sin(t), c0 - r * rr * math.cos(t)
        d.ellipse([x - pr - lw, y - pr - lw, x + pr + lw, y + pr + lw], fill=(255, 255, 255, 255))
        d.ellipse([x - pr, y - pr, x + pr, y + pr], fill=SET[p['set']] + (255,))
    d.ellipse([lw, lw, S - lw, S - lw], outline=INK + (255,), width=round(0.45 * MM * 3))   # the primitive
    return im.resize((D, D), Image.LANCZOS)

if os.environ.get('FRONT_NET_ONLY'):                       # (just the figure, FRONT_NET_ONLY mm across: the box's sides)
    net(round(float(os.environ['FRONT_NET_ONLY']) * MM)).save(OUT, dpi=(DPI, DPI))
    sys.exit(0)

im = Image.new('RGB', (W, H), (255, 255, 255))
d = ImageDraw.Draw(im)
x0 = round(16 * MM)

# ---- the maker, the name, the line under it ----
d.text((x0, round(16 * MM)), 'GEOSCIENTIFIC CHAOS UNION', font=font(BOLD, 3.0), fill=GREY, anchor='lt')
size = 17.0                                               # the name: sized to fill the measure, margin to margin
for _ in range(6):
    fn = font(BOLD, size)
    span = d.textlength('StarStereo', font=fn) + round(0.18 * size * MM) + d.textlength('93', font=fn)
    size *= (W - 2 * x0) / span
fn = font(BOLD, size)
gap = round(0.18 * size * MM)
d.text((x0 - round(0.05 * size * MM), round(21 * MM)), 'StarStereo', font=fn, fill=INK, anchor='lt')
tw = d.textlength('StarStereo', font=fn)
d.text((x0 + tw + gap, round(21 * MM)), '93', font=fn, fill=SET[1], anchor='lt')
top = round(21 * MM) + d.textbbox((0, 0), 'StarStereo', font=fn, anchor='lt')[3]
d.text((x0, top + round(5 * MM)), 'Stereographic analysis of structural data', font=font(REG, 4.6), fill=INK, anchor='lt')
y = top + round(13.5 * MM)                                 # the rule: the three sets' colours, then a long hairline
for k, s in enumerate((1, 2, 3)):
    d.rectangle([x0 + k * round(12 * MM), y, x0 + (k + 1) * round(12 * MM) - round(1 * MM), y + round(1.6 * MM)], fill=SET[s])
d.rectangle([x0 + 3 * round(12 * MM), y + round(0.6 * MM), W - x0, y + round(0.9 * MM)], fill=(200, 200, 205))

# ---- the figure, and its N ----
D = round(96 * MM)
cx, cy = round(16 * MM) + D // 2 - round(2 * MM), round(118 * MM)
netim = net(D)
im.paste(netim, (cx - D // 2, cy - D // 2), netim)
d = ImageDraw.Draw(im)
d.line([(cx, cy - D // 2 - round(1 * MM)), (cx, cy - D // 2 - round(4 * MM))], fill=INK, width=round(0.45 * MM))
d.text((cx, cy - D // 2 - round(5 * MM)), 'N', font=font(BOLD, 3.6), fill=INK, anchor='ms')
d.text((x0, cy + D // 2 + round(2.5 * MM)), 'The road cut\u2019s 195 joints on the Schmidt net: the poles by set,',
       font=font(REG, 2.1), fill=GREY, anchor='lt')
d.text((x0, cy + D // 2 + round(5.5 * MM)), 'the Kamb density at 2, 4, 6 and 8\u03c3.', font=font(REG, 2.1), fill=GREY, anchor='lt')

# ---- the screen: StarStereo 3.0 for DOS on a VGA (the manual's own shot of it), framed and shadowed, overlapping the
#      figure, as the boxes of the day showed the program at work ----
#      (two: StarStereo 93 under Windows for Workgroups 3.11 above, 3.0 for DOS below; both 640 x 480 VGA)
SHOTS = [(p, c) for p, c in zip(sys.argv[5:7], ['StarStereo 3.0 for DOS, on a VGA screen.',
                                                 'StarStereo 93 under Windows for Workgroups 3.11.']) if p]
from PIL import ImageFilter
for k, (path_, cap) in enumerate(SHOTS):
    sh = Image.open(path_).convert('RGB')
    sw = round(60 * MM); shh = round(sw * sh.height / sh.width)
    sh = sh.resize((sw, shh), Image.LANCZOS)
    fr = round(1.4 * MM)
    if k == 0: sx, sy = W - round(14 * MM) - sw - 2 * fr, round(122 * MM)    # (DOS: lower, at the right edge)
    else: sx, sy = W - round(20 * MM) - sw - 2 * fr, round(64 * MM)          # (Windows: upper, a little in)
    shadow = Image.new('RGBA', im.size, (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rectangle([sx + 1.5 * MM, sy + 2 * MM, sx + sw + 2 * fr + 1.5 * MM, sy + shh + 2 * fr + 2 * MM], fill=(0, 0, 0, 90))
    im = Image.alpha_composite(im.convert('RGBA'), shadow.filter(ImageFilter.GaussianBlur(1.6 * MM))).convert('RGB')
    d = ImageDraw.Draw(im)
    d.rectangle([sx, sy, sx + sw + 2 * fr, sy + shh + 2 * fr], fill=(28, 28, 30))
    im.paste(sh, (sx + fr, sy + fr))
    d = ImageDraw.Draw(im)
    if k == 0: d.text((sx, sy + shh + 2 * fr + round(1.6 * MM)), cap, font=font(REG, 2.1), fill=GREY, anchor='lt')
    else: d.text((sx + sw + 2 * fr, sy - round(1.4 * MM)), cap, font=font(REG, 2.1), fill=GREY, anchor='rb')

# ---- the foot: a band of colour across the bottom, the three editions in it, and what's inside ----
yb = H - round(40 * MM)
d.rectangle([0, yb, W, H], fill=(22, 38, 84))
for k, s_ in enumerate((1, 2, 3)):
    d.rectangle([0, yb - round((3 - k) * 1.1 * MM), W, yb - round((3 - k) * 1.1 * MM) + round(0.7 * MM)], fill=SET[s_])
cols = [('StarStereo 93', 'for Windows 3.1 with Win32s,', 'and every Windows since'),
        ('StarStereo 3.0', 'for MS-DOS on a 386', 'or better, with VGA'),
        ('StarStereo 1.9', 'the Field Edition: an 8086 or', 'better, DOS 2.11 or later; PC-98')]
cw = (W - 2 * x0) / 3
for k, (a_, b_, c_) in enumerate(cols):
    d.text((x0 + k * cw, yb + round(6 * MM)), a_, font=font(BOLD, 3.5), fill=(255, 255, 255), anchor='lt')
    d.text((x0 + k * cw, yb + round(11.5 * MM)), b_, font=font(REG, 2.6), fill=(200, 208, 228), anchor='lt')
    d.text((x0 + k * cw, yb + round(15.2 * MM)), c_, font=font(REG, 2.6), fill=(200, 208, 228), anchor='lt')
d.text((x0, H - round(16 * MM)), 'Includes the three programs on one 3½-inch disk, and the User’s Guide.', font=font(REG, 2.8), fill=(255, 255, 255), anchor='lt')
im.save(OUT, dpi=(DPI, DPI))
print('front:', OUT, im.size)
