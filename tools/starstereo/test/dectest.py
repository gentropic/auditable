# dectest.py -- the cases for core/dec.c and their answers, from Python's decimal module in decimal64's context
# (prec 16, Emax 384, Emin -383, half even). The angles (degrees) from series of our own here, at 80 digits, then
# rounded the same way. One case a line: "op a [b]<TAB>answer"; answers as dectest.c writes them.
#   python dectest.py [N]   (N cases of each kind; the seed is fixed: the same cases every run)
import sys, random
from decimal import Decimal as D, Context, ROUND_HALF_EVEN, ROUND_FLOOR, Overflow, DivisionByZero, InvalidOperation, localcontext
from fractions import Fraction

N = int(sys.argv[1]) if len(sys.argv) > 1 else 300
rnd = random.Random(1993)
C = Context(prec=16, Emax=384, Emin=-383, rounding=ROUND_HALF_EVEN, clamp=1, traps=[])   # (traps off: the standard's default, GCS's)
BIG = Context(prec=2000, Emax=999999, Emin=-999999, traps=[Overflow, DivisionByZero, InvalidOperation])

def canon(d):
    if d.is_nan(): return 'nan'
    if d.is_infinite(): return '-inf' if d.is_signed() else 'inf'
    if d.is_zero(): return '0'
    s, digits, e = d.as_tuple()
    t = ''.join(map(str, digits)).rstrip('0')
    e += len(digits) - len(t)
    return ('-' if s else '') + t + 'e' + str(e)

def num(lo=-20, hi=20, digits=16):
    k = rnd.randint(1, digits)
    c = rnd.randint(10 ** (k - 1), 10 ** k - 1)
    e = rnd.randint(lo, hi)
    s = '-' if rnd.random() < 0.5 else ''
    return s + str(c) + 'e' + str(e)

def pos(lo=-20, hi=20, digits=16): return num(lo, hi, digits).lstrip('-')

def run(op, f, *args):
    # the value, and the flag the operation raised (as dec.c's code): value!FLAG
    C.clear_flags()
    r = canon(f(*[D(a.replace('nan', 'NaN').replace('inf', 'Infinity')) for a in args]))
    for flag, name in ((InvalidOperation, 'DOMAIN'), (DivisionByZero, 'DIVZERO'), (Overflow, 'OVERFLOW')):
        if C.flags[flag]: r += '!' + name; break
    print(op + ' ' + ' '.join(args) + '\t' + r)

# ---- the special values: every pairing the oracle has (mod and div are GCS's own floor ones: by hand in dectest.mjs) ----
SP = ['inf', '-inf', 'nan', '0', '1', '-1', '2', '-2', '0.5', '-0.5', '3', '2.5', '1e384', '-1e384']
for a in SP:
    for b in SP:
        run('add', C.add, a, b); run('sub', C.subtract, a, b); run('mul', C.multiply, a, b); run('div', C.divide, a, b)
        run('pow', C.power, a, b)
    run('sqrt', C.sqrt, a); run('exp', C.exp, a); run('ln', C.ln, a); run('log10', C.log10, a)

def floordiv(a, b):
    q = BIG.divide(a, b).to_integral_value(rounding=ROUND_FLOOR)
    return q

# ---- arithmetic ----
for i in range(N):
    a, b = num(), num()
    run('add', C.add, a, b); run('sub', C.subtract, a, b); run('mul', C.multiply, a, b); run('div', C.divide, a, b)
    a2 = num(-5, 5); b2 = num(-30, 30)                # (far apart: the sticky digit)
    run('add', C.add, a2, b2); run('sub', C.subtract, b2, a2)
    run('mul', C.multiply, num(-200, 200), num(-200, 200))   # (overflows, subnormals)
    run('div', C.divide, num(-200, 200), num(-200, 200))
    m, n = num(-3, 3, 8), num(-2, 2, 6)
    run('mod', lambda x, y: C.plus(BIG.subtract(x, BIG.multiply(y, floordiv(x, y)))), m, n)
    run('idiv', lambda x, y: C.plus(floordiv(x, y)), m, n)
# halfway cases: the 17th digit a 5, exactly
for i in range(N // 3):
    c = rnd.randint(10 ** 15, 10 ** 16 - 1)
    run('add', C.add, str(c), '0.5'); run('add', C.add, str(c), '-0.5'); run('sub', C.subtract, str(c) + 'e1', '5')
# ---- roots, logs, exp ----
for i in range(N):
    run('sqrt', C.sqrt, pos(-30, 30)); run('sqrt', C.sqrt, pos(-390, 368))
    run('exp', C.exp, num(-3, 1)); run('exp', C.exp, num(-1, 2, 5))
    run('ln', C.ln, pos(-30, 30)); run('log10', C.log10, pos(-30, 30))
    near1 = str(BIG.add(D(1), D(rnd.randint(1, 9999)).scaleb(-rnd.randint(6, 15)) * rnd.choice([1, -1])))   # (cancellation's ground)
    run('ln', C.ln, near1); run('log10', C.log10, near1)
for k in range(-12, 13): run('log10', C.log10, '1e' + str(k))
for x in ['1', '2', '10', '0.5', '0.1', '100', '1e-300', '9.999999999999999e384']: run('ln', C.ln, x); run('sqrt', C.sqrt, x)
for x in ['0', '1', '-1', '700', '-700', '885', '886', '-900']: run('exp', C.exp, x)
# ---- whole powers ----
for i in range(N):
    run('pow', C.power, num(-3, 3, 6), str(rnd.randint(-12, 12)))
    run('pow', C.power, num(-1, 1, 3), str(rnd.randint(-40, 40)))

# ---- the angles, our own series at 80 digits ----
P = 80
def pi():
    with localcontext() as c:
        c.prec = P + 10
        def at(n):
            x = D(1) / n; x2 = x * x; s = x; t = x; k = 1
            while True:
                t = -t * x2; k += 2
                if abs(t / k) < D(10) ** -(P + 5): break
                s += t / k
            return s
        return 16 * at(5) - 4 * at(239)
PI = pi()
def red(x): return Fraction(abs(D(x))) % 360
def sin_rad(t, cos=False):
    with localcontext() as c:
        c.prec = P + 10
        t2 = t * t
        s = term = D(1) if cos else t
        k = 1 if cos else 2
        while True:
            term = term * t2 / (k * (k + 1))
            if abs(term) < D(10) ** -(P + 5): break
            s = s - term if (k // 2) % 2 == 1 else s + term
            k += 2
        return s
def fr2d(f):
    with localcontext() as c:
        c.prec = P + 10
        return D(f.numerator) / D(f.denominator)
def sind(x, cos=False):
    f = red(x)
    if cos: f = (f + 90) % 360
    neg = D(x) < 0 and not cos
    if f % 180 == 0: return D(0)
    with localcontext() as c:
        c.prec = P + 10
        v = sin_rad(fr2d(f) * PI / 180)
    return -v if neg else v
def tand(x):
    f = red(x)
    if f % 180 == 0: return D(0)
    if f % 180 == 90: raise InvalidOperation
    with localcontext() as c:
        c.prec = P + 10
        return sind(x) / sind(x, True)
def atan(z):                                    # z >= 0, by halving and the series
    with localcontext() as c:
        c.prec = P + 10
        k = 0
        while z > D('0.1'): z = z / (1 + (1 + z * z).sqrt()); k += 1
        z2 = z * z; s = t = z; n = 1
        while True:
            t = -t * z2; n += 2
            if abs(t / n) < D(10) ** -(P + 5): break
            s += t / n
        return s * (2 ** k)
def atan2d(y, x):
    y, x = D(y), D(x)
    if y == 0 and x == 0: raise InvalidOperation
    if y == 0: return D(180) if x < 0 else D(0)
    if x == 0: return D(-90) if y < 0 else D(90)
    with localcontext() as c:
        c.prec = P + 10
        a = atan(abs(y) / abs(x)) * 180 / PI
        if x < 0: a = 180 - a
        return -a if y < 0 else a
def asind(x, acos=False):
    x = D(x)
    if abs(x) > 1: raise InvalidOperation
    with localcontext() as c:
        c.prec = 2 * P
        s = (1 - x * x).sqrt()
    return atan2d(s, x) if acos else atan2d(x, s)
def runa(op, f, *args):
    try: r = canon(C.plus(f(*args)))
    except Overflow: r = 'inf!OVERFLOW'               # (an invalid angle: a NaN, flagged -- the standard's default)
    except InvalidOperation: r = 'nan!DOMAIN'
    print(op + ' ' + ' '.join(args) + '\t' + r)

angles = [str(k) for k in range(-720, 721, 15)] + ['1e20', '-1e20', '3.6e2', '0.000001', '1e-300', '89.99999999999999', '90.00000000000001']
angles += [num(-3, 3) for i in range(N)] + [num(-10, -1) for i in range(N // 3)]
for a in angles:
    runa('sin', sind, a); runa('cos', lambda x: sind(x, True), a); runa('tan', tand, a)
units = ['0', '1', '-1', '0.5', '-0.5', '0.7071067811865476', '0.9999999999999999', '1e-20'] + [num(-8, -1, 16) for i in range(N)]
units = [u for u in units if abs(D(u)) <= 1]
for u in units: runa('asin', asind, u); runa('acos', lambda x: asind(x, True), u)
for i in range(N): runa('atan2', atan2d, num(-5, 5), num(-5, 5))
for y, x in [('0', '0'), ('0', '-3'), ('0', '2'), ('5', '0'), ('-5', '0'), ('1', '1'), ('-1', '-1'), ('1', '-1')]: runa('atan2', atan2d, y, x)
