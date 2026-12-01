# ROTNETS.PY -- rotation nets for the box: equal-area (Schmidt) nets, lower hemisphere, whose graticule turns about an
# axis A plunging P degrees toward N -- P = 0 (the ordinary net), 10, 20, ... 90 (the polar net) -- one to an A5 page.
# A rotation about an inclined axis is then one move: turn the tracing until the axis lies on A, and each point moves
# along its small circle (round A), the great circles through A counting the angle. Vector PDF, written directly
# (lines, and PDF's own Helvetica): sharp at any printer.
#   python rotnets.py OUT.PDF [STEP]
import sys, math, zlib

OUT = sys.argv[1]
STEP = int(sys.argv[2]) if len(sys.argv) > 2 else 10
PT = 72 / 25.4
PW, PH = 148 * PT, 210 * PT                                  # A5, portrait
R = 65 * PT                                                  # the net's radius (13 cm across)
CX, CY = PW / 2, 112 * PT                                    # its centre (PDF: y up from the foot)

def norm(v):
    l = math.sqrt(sum(c * c for c in v)); return tuple(c / l for c in v)
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])

def project(d):
    """lower hemisphere, equal-area: (x, y) on the unit disc (x east, y north); and whether d was turned down"""
    e, n, u = d
    up = u > 0
    if up: e, n, u = -e, -n, -u
    rr = math.sqrt(2) * math.sin(math.acos(max(-1.0, min(1.0, -u))) / 2)
    h = math.hypot(e, n)
    return ((rr * e / h, rr * n / h) if h > 1e-12 else (0.0, 0.0)), up

def curve(points):
    """a curve on the sphere -> polylines on the net, broken where it crosses the horizontal (and is turned over)"""
    out, cur, prev = [], [], None
    for d in points:
        (x, y), up = project(d)
        if prev is not None and (up != prev[1] or math.hypot(x - prev[0][0], y - prev[0][1]) > 0.25):
            if len(cur) > 1: out.append(cur)
            cur = []
        cur.append((x, y)); prev = ((x, y), up)
    if len(cur) > 1: out.append(cur)
    return out

def page(P):
    """the content stream of one page: the net for an axis plunging P toward N"""
    p = math.radians(P)
    A = (0.0, math.cos(p), -math.sin(p))                    # the axis (east, north, up)
    B = (1.0, 0.0, 0.0)                                      # east: square to A
    C = norm(cross(A, B))
    s = []
    def stroke(polys, w, g):
        s.append(f'{w:.2f} w {g:.2f} G')
        for pl in polys:
            x, y = pl[0]; s.append(f'{CX + R * x:.2f} {CY + R * y:.2f} m')
            for x, y in pl[1:]: s.append(f'{CX + R * x:.2f} {CY + R * y:.2f} l')
            s.append('S')
    N = 720
    for k in range(2, 180, 2):                               # small circles round A, every 2 degrees (10: bolder)
        t = math.radians(k)
        pts = [tuple(math.cos(t) * A[i] + math.sin(t) * (math.cos(f) * B[i] + math.sin(f) * C[i]) for i in range(3))
               for f in (2 * math.pi * j / N for j in range(N + 1))]
        stroke(curve(pts), 0.5 if k % 10 == 0 else 0.16, 0.30 if k % 10 == 0 else 0.68)
    for k in range(0, 180, 2):                               # great circles through A, every 2 degrees round it
        q = math.radians(k)
        M = tuple(math.cos(q) * B[i] + math.sin(q) * C[i] for i in range(3))
        pts = [tuple(math.cos(t) * A[i] + math.sin(t) * M[i] for i in range(3)) for t in (2 * math.pi * j / N for j in range(N + 1))]
        stroke(curve(pts), 0.5 if k % 10 == 0 else 0.16, 0.30 if k % 10 == 0 else 0.68)
    s.append(f'0.9 w 0 G {CX + R:.2f} {CY:.2f} m')           # the primitive
    for j in range(1, 361):
        a = math.radians(j); s.append(f'{CX + R * math.cos(a):.2f} {CY + R * math.sin(a):.2f} l')
    s.append('S')
    for k in range(0, 360, 10):                              # the degree ring: ticks out, every 10 (90s longer)
        a = math.radians(90 - k); l = 3.2 if k % 90 == 0 else 1.8
        s.append(f'0.5 w 0 G {CX + R * math.cos(a):.2f} {CY + R * math.sin(a):.2f} m '
                 f'{CX + (R + l * PT) * math.cos(a):.2f} {CY + (R + l * PT) * math.sin(a):.2f} l S')
    (ax, ay), _ = project(A)                                 # A, marked: a ring and its letter
    X, Y = CX + R * ax, CY + R * ay
    s.append(f'0.8 w 0.80 0.14 0.12 RG {X + 2.4:.2f} {Y:.2f} m')
    for j in range(1, 37):
        a = math.radians(j * 10); s.append(f'{X + 2.4 * math.cos(a):.2f} {Y + 2.4 * math.sin(a):.2f} l')
    s.append('S')
    def text(x, y, size, t, font='F1', gray=0.0, centre=False, right=False):
        t = t.replace('\\', '\\\\').replace('(', '\\(').replace(')', '\\)')
        w = size * 0.5 * len(t)                              # (a rough width, Helvetica, for centring)
        if centre: x -= w / 2
        if right: x -= w
        s.append(f'BT /{font} {size} Tf {gray:.2f} g {x:.2f} {y:.2f} Td ({t}) Tj ET')
    text(X + 3.6, Y - 1.2 if P < 90 else Y + 3, 7, 'A', 'F2', 0)
    text(CX - 2.4, CY + R + 6 * PT, 9, 'N', 'F2')
    for k, lab in ((90, 'E'), (180, 'S'), (270, 'W')):
        a = math.radians(90 - k)
        text(CX + (R + 6.5 * PT) * math.cos(a) - 2.8, CY + (R + 6.5 * PT) * math.sin(a) - 3, 8, lab, 'F1', 0.35)
    top = PH - 14 * PT
    text(12 * PT, top, 12, 'StarStereo 93', 'F2')
    text(PW - 12 * PT, top, 12, f'Axis plunging {P}' + '\260', 'F2', right=True)
    text(12 * PT, top - 5.5 * PT, 7.5, 'A rotation net: equal-area (Schmidt), lower hemisphere', 'F1', 0.35)
    text(PW - 12 * PT, top - 5.5 * PT, 7.5, 'small circles round A, 2' + '\260' + ' apart', 'F1', 0.35, right=True)
    foot = 30 * PT
    lines = [f'To turn data about an axis plunging {P}' + '\260' + ': put north on the tracing at N, and turn the tracing about the',
             'centre until the axis lies on A. Each point moves along its small circle; the great circles through A',
             'count the angle (2' + '\260' + ' apart, every tenth bolder). Then turn the tracing back.']
    for i, l in enumerate(lines): text(12 * PT, foot - i * 3.9 * PT, 7.2, l, 'F1', 0.15)
    text(12 * PT, 10 * PT, 6.5, f'Geoscientific Chaos Union  \267  SS93-1-RN{P:02d}', 'F1', 0.45)
    return '\n'.join(s)

# ---- the PDF, by hand: a catalog, the pages, two of the standard fonts ----
plunges = list(range(0, 91, STEP))
objs = ['<< /Type /Catalog /Pages 2 0 R >>', None,
        '<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>',
        '<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>']
kids = []
for P in plunges:
    body = page(P).encode('latin-1')
    body = zlib.compress(body, 9)                          # (the lines: Flate, as any PDF)
    objs.append(f'<< /Length {len(body)} /Filter /FlateDecode >>\nstream\n'.encode('latin-1') + body + b'\nendstream')
    objs.append(f'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {PW:.2f} {PH:.2f}] /Contents {len(objs)} 0 R '
                f'/Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> >>')
    kids.append(len(objs))
objs[1] = f'<< /Type /Pages /Kids [{" ".join(f"{k} 0 R" for k in kids)}] /Count {len(kids)} >>'
out = bytearray(b'%PDF-1.4\n')
offs = []
for i, o in enumerate(objs, 1):
    offs.append(len(out))
    out += f'{i} 0 obj\n'.encode() + (o if isinstance(o, bytes) else o.encode('latin-1')) + b'\nendobj\n'
x = len(out)
out += f'xref\n0 {len(objs) + 1}\n0000000000 65535 f \n'.encode() + b''.join(f'{o:010d} 00000 n \n'.encode() for o in offs)
out += f'trailer\n<< /Size {len(objs) + 1} /Root 1 0 R >>\nstartxref\n{x}\n%%EOF\n'.encode()
open(OUT, 'wb').write(out)
print('rotation nets:', OUT, f'{len(plunges)} pages, axis plunging', plunges)
