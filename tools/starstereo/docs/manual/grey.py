# grey.py -- a screenshot's print copy for the greyscale pages: python grey.py in.png out.png [ink|hues]
# Desaturating alone washes the net out: red poles and purple constructions turn pale grey on a pale graticule.
# So a coloured pixel (and an anti-aliased one, in proportion) is pushed toward a dark grey -- one near-black for
# all ('ink'), or a grey per hue ('hues', when colours tell layers apart); the rest is plain luminance.
import sys
from PIL import Image

src, dst = sys.argv[1], sys.argv[2]
mode = sys.argv[3] if len(sys.argv) > 3 else 'ink'
INK = 22

def hue_grey(r, g, b):
    mx, mn = max(r, g, b), min(r, g, b)
    d = mx - mn or 1
    if mx == r: h = (60 * ((g - b) / d)) % 360
    elif mx == g: h = 60 * ((b - r) / d) + 120
    else: h = 60 * ((r - g) / d) + 240
    if h < 15 or h >= 345: return 22     # red
    if h < 70: return 125                # orange, yellow
    if h < 170: return 68                # green
    if h < 260: return 42                # blue
    return 96                            # purple, magenta

im = Image.open(src).convert('RGB')
px = im.load()
out = Image.new('L', im.size)
po = out.load()
for y in range(im.size[1]):
    for x in range(im.size[0]):
        r, g, b = px[x, y]
        lum = 0.299 * r + 0.587 * g + 0.114 * b
        s = max(r, g, b) - min(r, g, b)
        t = min(1.0, max(0.0, (s - 24) / 70))
        target = hue_grey(r, g, b) if mode == 'hues' else INK
        po[x, y] = int(round(lum * (1 - t) + target * t))
out.save(dst, optimize=True)
