# DCNET.PY -- the direction-cosine net, for the box: the lower hemisphere in ORTHOGRAPHIC projection over a square
# grid, so that a line's direction cosines are its coordinates. A line of trend t and plunge p lies cos p from the
# centre toward t: its x is cos p sin t = m (east), its y is cos p cos t = l (north); n = sin p from the scale beside.
# Backwards too: plot (m, l) -- a set's summed direction cosines, say -- and read its trend and plunge. One A5 page,
# vector, written directly like rotnets.py.
#   python dcnet.py OUT.PDF
import sys, math, zlib

OUT = sys.argv[1]
PT = 72 / 25.4
PW, PH = 148 * PT, 210 * PT                                  # A5, portrait
R = 60 * PT                                                  # the net's radius: 1.0 of the grid
CX, CY = PW / 2, 113 * PT
GRID = (0.45, 0.62, 0.84)                                    # the grid in blue, the net in grey: two things, told apart
s = []
def X(v): return CX + R * v
def Y(v): return CY + R * v
def line(x0, y0, x1, y1): s.append(f'{x0:.2f} {y0:.2f} m {x1:.2f} {y1:.2f} l S')
def poly(pts):
    s.append(f'{pts[0][0]:.2f} {pts[0][1]:.2f} m ' + ' '.join(f'{x:.2f} {y:.2f} l' for x, y in pts[1:]) + ' S')
def text(x, y, size, t, font='F1', gray=0.0, align='l', rgb=None):
    t = t.replace('\\', '\\\\').replace('(', '\\(').replace(')', '\\)')
    w = size * 0.52 * len(t)
    if align == 'c': x -= w / 2
    if align == 'r': x -= w
    col = f'{rgb[0]:.2f} {rgb[1]:.2f} {rgb[2]:.2f} rg' if rgb else f'{gray:.2f} g'
    s.append(f'BT /{font} {size} Tf {col} {x:.2f} {y:.2f} Td ({t}) Tj ET')

# ---- the grid: inside the circle, every 0.02 (0.1 bolder); its own axes labelled l (north) and m (east) ----
for k in range(-50, 51):
    v = k / 50
    h = math.sqrt(max(0.0, 1 - v * v))
    bold = k % 5 == 0
    s.append(f'{0.5 if bold else 0.15:.2f} w {GRID[0]:.2f} {GRID[1]:.2f} {GRID[2]:.2f} RG')
    if h > 0:
        line(X(v), Y(-h), X(v), Y(h))                        # a line of equal m
        line(X(-h), Y(v), X(h), Y(v))                        # a line of equal l
# ---- the net: plunge circles (radius cos p) every 10 (5: thin), trend lines every 10 from the rim inward ----
for p in range(5, 90, 5):
    r = math.cos(math.radians(p))
    s.append(f'{0.6 if p % 10 == 0 else 0.25:.2f} w {0.25 if p % 10 == 0 else 0.55:.2f} G')
    poly([(X(r * math.sin(a)), Y(r * math.cos(a))) for a in (2 * math.pi * j / 360 for j in range(361))])
    if p % 10 == 0:                                          # its plunge, written on it (south-west of the centre)
        a = math.radians(214)
        text(X(r * math.sin(a)) + 0.6, Y(r * math.cos(a)) + 0.6, 5.2, f'{p}' + '\260', 'F2', 0.2)
for t in range(0, 360, 10):
    a = math.radians(t); r0 = math.cos(math.radians(80))
    s.append(f'{0.45 if t % 90 == 0 else 0.22:.2f} w 0.40 G')
    line(X(r0 * math.sin(a)), Y(r0 * math.cos(a)), X(math.sin(a)), Y(math.cos(a)))
s.append('1.0 w 0 G')                                        # the primitive, and its degree ring outside
poly([(X(math.sin(a)), Y(math.cos(a))) for a in (2 * math.pi * j / 360 for j in range(361))])
for t in range(0, 360, 2):
    a = math.radians(t); l = 3.0 if t % 30 == 0 else (1.8 if t % 10 == 0 else 0.9)
    s.append('0.4 w 0 G'); line(X(math.sin(a)), Y(math.cos(a)), CX + (R + l * PT) * math.sin(a), CY + (R + l * PT) * math.cos(a))
    if t % 30 == 0:
        text(CX + (R + 6.5 * PT) * math.sin(a), CY + (R + 6.5 * PT) * math.cos(a) - 2.2, 6.2,
             {0: 'N', 90: 'E', 180: 'S', 270: 'W'}.get(t, f'{t:03d}'), 'F2' if t % 90 == 0 else 'F1', 0, 'c')

# ---- the grid's numbers: along the two axes, on white -- m along E-W, l along N-S ----
def tag(x, y, size, t, rgb):
    w = size * 0.52 * len(t)
    s.append(f'1 g {x - w / 2 - 0.8:.2f} {y - 1.2:.2f} {w + 1.6:.2f} {size + 0.4:.2f} re f')
    text(x, y, size, t, 'F1', align='c', rgb=rgb)
for k in range(-9, 10):
    if k == 0: continue
    v = k / 10; lab = f'{v:+.1f}'.replace('+', '').replace('0.', '.')
    tag(X(v), Y(0) - 5.4, 5.2, lab, (0.20, 0.36, 0.62))
    tag(X(0) + 7.0, Y(v) - 1.6, 5.2, lab, (0.20, 0.36, 0.62))
text(X(1) - 3 * PT, Y(0) + 2.2, 6.5, 'm', 'F2', rgb=(0.20, 0.36, 0.62))
text(X(0) - 4.2, Y(1) - 4.6 * PT, 6.5, 'l', 'F2', rgb=(0.20, 0.36, 0.62))

# ---- the example: the road cut's first joint, 123/64 -> its pole 303/26 ----
tt, pp = 303, 26
m_ = math.cos(math.radians(pp)) * math.sin(math.radians(tt)); l_ = math.cos(math.radians(pp)) * math.cos(math.radians(tt))
px_, py_ = X(m_), Y(l_)
s.append('0.9 w 0.80 0.14 0.12 RG')
line(px_ - 2.6, py_, px_ + 2.6, py_); line(px_, py_ - 2.6, px_, py_ + 2.6)
s.append('0.4 w 0.80 0.14 0.12 RG [1.5 1.2] 0 d')
line(px_, py_, px_, Y(0)); line(px_, py_, X(0), py_)
s.append('[] 0 d')
s.append(f'1 g {px_ + 2:.2f} {py_ + 2:.2f} 92 9 re f')
text(px_ + 3.5, py_ + 4, 6.2, f'pole 303/26: l = {l_:.2f}, m = {m_:.2f}', 'F2', rgb=(0.80, 0.14, 0.12))

# ---- n = sin p: a scale under the net, plunge above it, n below ----
y0, x0, w = 34 * PT, 22 * PT, PW - 44 * PT
s.append('0.6 w 0 G'); line(x0, y0, x0 + w, y0)
for k in range(0, 101):                                      # n, every 0.01 (0.1 labelled)
    v = k / 100; l = 2.4 if k % 10 == 0 else (1.5 if k % 5 == 0 else 0.8)
    s.append('0.3 w 0 G'); line(x0 + w * v, y0, x0 + w * v, y0 - l * PT)
    if k % 10 == 0: text(x0 + w * v, y0 - 5.6 * PT, 5.5, f'{v:.1f}', 'F1', 0, 'c')
for p in range(0, 91, 2):                                    # the plunge whose sine it is, every 2 (10 labelled)
    v = math.sin(math.radians(p)); l = 2.4 if p % 10 == 0 else 1.2
    s.append('0.3 w 0 G'); line(x0 + w * v, y0, x0 + w * v, y0 + l * PT)
    if p % 10 == 0 and p not in (80, 90): text(x0 + w * v, y0 + 3.6 * PT, 5.5, f'{p}' + '\260', 'F1', 0, 'c')
text(x0 + w * math.sin(math.radians(90)), y0 + 3.6 * PT, 5.5, '90' + '\260', 'F1', 0, 'c')
text(x0 - 2.5 * PT, y0 + 2.6 * PT, 6, 'plunge', 'F2', 0, 'r'); text(x0 - 2.5 * PT, y0 - 4.6 * PT, 6, 'n', 'F2', 0, 'r')

# ---- the words ----
top = PH - 13 * PT
text(12 * PT, top, 12, 'StarStereo 93', 'F2'); text(PW - 12 * PT, top, 12, 'Direction cosines', 'F2', align='r')
text(12 * PT, top - 5 * PT, 7.2, 'An orthographic net, lower hemisphere, on a square grid:', 'F1', 0.3)
text(12 * PT, top - 8.8 * PT, 7.2, 'a line\222s direction cosines are its coordinates.', 'F1', 0.3)
text(PW - 12 * PT, top - 5 * PT, 7.2, 'l: north;  m: east', 'F1', 0.3, 'r')
text(PW - 12 * PT, top - 8.8 * PT, 7.2, 'n: the scale below', 'F1', 0.3, 'r')
lines = ['Plot the line: its trend round the rim, its plunge on its circle (a plane: its pole). Read l and m off the',
         'blue grid -- negative south and west of the centre -- and n under its plunge on the scale. Backwards: add',
         'up a set\222s l, m and n, divide each by the length of the sum, plot (m, l), and read the mean\222s trend and plunge.']
for i, l in enumerate(lines): text(12 * PT, 23 * PT - i * 3.7 * PT, 6.6, l, 'F1', 0.12)
text(12 * PT, 9 * PT, 6.2, 'Geoscientific Chaos Union  \267  SS93-1-DC', 'F1', 0.45)

# ---- the PDF ----
body = zlib.compress('\n'.join(s).encode('latin-1'), 9)
objs = [b'<< /Type /Catalog /Pages 2 0 R >>', b'<< /Type /Pages /Kids [5 0 R] /Count 1 >>',
        b'<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>',
        b'<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>',
        f'<< /Length {len(body)} /Filter /FlateDecode >>\nstream\n'.encode() + body + b'\nendstream',
        f'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {PW:.2f} {PH:.2f}] /Contents 5 0 R /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> >>'.encode()]
objs[1], objs[4], objs[5] = b'<< /Type /Pages /Kids [6 0 R] /Count 1 >>', objs[4], objs[5]
out = bytearray(b'%PDF-1.4\n'); offs = []
for i, o in enumerate(objs, 1):
    offs.append(len(out)); out += f'{i} 0 obj\n'.encode() + o + b'\nendobj\n'
x = len(out)
out += f'xref\n0 {len(objs) + 1}\n0000000000 65535 f \n'.encode() + b''.join(f'{o:010d} 00000 n \n'.encode() for o in offs)
out += f'trailer\n<< /Size {len(objs) + 1} /Root 1 0 R >>\nstartxref\n{x}\n%%EOF\n'.encode()
open(OUT, 'wb').write(out)
print('direction-cosine net:', OUT)
