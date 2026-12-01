# GEN.PY -- the tables appendix, set: tables.c's numbers (StarStereo's own trigonometry) into LaTeX for ssmanual.
#   python gen.py TABLES.TXT OUT.TEX [SIZE_PT]
# Writes the appendix's body: the trig table (Table F-1), the one table T that holds every direction cosine
# (Table F-2, in blocks of plunges, two halves of trends a page), and the method by hand (prosthaphaeresis), worked
# on the road cut's first joint.
import sys

SRC, OUT = sys.argv[1], sys.argv[2]
SIZE = float(sys.argv[3]) if len(sys.argv) > 3 else 5.5
L = open(SRC).read().split('\n')
i, h, j = L.index('trig'), L.index('half'), L.index('T')
trig = {int(r.split()[0]): list(map(int, r.split()[1:])) for r in L[i + 1:h] if r.strip()}
half = {int(r.split()[0]): list(map(int, r.split()[1:])) for r in L[h + 1:j] if r.strip()}   # x: [1/2 sin, 1/2 cos] x 10^5
T = [list(map(int, r.split())) for r in L[j + 1:j + 92]]
def f4(v): return f'{v / 1e4:.4f}'                       # 0.7071
def d4(v): return '10000' if v >= 10000 else f'{v:04d}'  # the table's own: digits, the point understood

o = []
o.append(r'\chapter{Tables}\label{ap:tables}')
o.append(r'''
Before calculators were cheap, a geologist turned an attitude into numbers with tables, and this appendix is the
desk's copy of what StarStereo does inside. Every number in it was computed by StarStereo's own fixed-point
trigonometry (the routine that draws every net), rounded to four places; each one has been checked against the correctly
rounded value, and all agree.

\section{Sines, cosines and tangents}
Table~\ref{tab:trig} gives them for every whole degree. Between two degrees, take the difference in proportion: the
sine of $32.4^\circ$ is the sine of $32^\circ$ and four tenths of the way to the sine of $33^\circ$.
''')
# ---- F-1: the trig table, two halves side by side ----
o.append(r'\begin{table}[p]\centering\sffamily\footnotesize\setlength{\tabcolsep}{4pt}')
o.append(r'\begin{tabular}{@{}rrrr@{\hspace{14pt}}rrrr@{}}\toprule')
o.append(r'\textbf{deg} & \textbf{sin} & \textbf{cos} & \textbf{tan} & \textbf{deg} & \textbf{sin} & \textbf{cos} & \textbf{tan} \\ \midrule')
for k in range(46):
    a = k; b = k + 46
    sa, ca, ta = trig[a]
    row = f'{a} & {f4(sa)} & {f4(ca)} & {f4(ta)} & '
    if b <= 90:
        sb, cb, tb = trig[b]
        row += f'{b} & {f4(sb)} & {f4(cb)} & ' + (r'$\infty$' if tb < 0 else (f4(tb) if tb < 10 ** 6 else f'{tb / 1e4:.1f}'))
    else: row += ' & & & '
    o.append(row + r' \\' + (r'\addlinespace[2pt]' if k % 5 == 4 else ''))
o.append(r'\bottomrule\end{tabular}')
o.append(r'\caption{Sines, cosines and tangents, every degree.}\label{tab:trig}\end{table}')

# ---- the one table, and how to read it ----
o.append(r'''
\section{Direction cosines: one table for all of them}
A line of trend $t$ and plunge $p$ points along its \emph{direction cosines}: $l$ north, $m$ east, $n$ down,
\[ l = \cos p \cos t, \qquad m = \cos p \sin t, \qquad n = \sin p. \]
All three are values of one product, $T(t, p) = \cos p \sin t$, because $\cos t = \sin(90^\circ - t)$ and
$\sin p = \cos(90^\circ - p)$. For a trend $t$ between $0$ and $90^\circ$:
\[ l = T(90^\circ - t,\, p), \qquad m = T(t,\, p), \qquad n = T(90^\circ,\, 90^\circ - p). \]
Table~\ref{tab:T} is $T$ for every whole degree of both, in ten-thousandths: \typed{7071} is $0.7071$. Its rows are
the trend, its columns the plunge. For a trend in another quadrant, take its angle $r$ from the north--south line and
the signs below; for a plane, its pole (trend: the dip direction $+180^\circ$; plunge: $90^\circ$ less the dip).
\par\medskip
{\sffamily\small\noindent\begin{tabular}{@{}llll@{}}\toprule
\textbf{Trend} & $r$ & $l$ & $m$ \\ \midrule
$0$--$90^\circ$ & $t$ & $+T(90^\circ - r, p)$ & $+T(r, p)$ \\
$90$--$180^\circ$ & $180^\circ - t$ & $-T(90^\circ - r, p)$ & $+T(r, p)$ \\
$180$--$270^\circ$ & $t - 180^\circ$ & $-T(90^\circ - r, p)$ & $-T(r, p)$ \\
$270$--$360^\circ$ & $360^\circ - t$ & $+T(90^\circ - r, p)$ & $-T(r, p)$ \\ \bottomrule
\end{tabular}}
''')
# the worked example: the road cut's first joint, 123/64
pt, pp = 303, 26
r = 360 - pt
lv, mv, nv = T[90 - r][pp], T[r][pp], T[90][90 - pp]
o.append(rf'''
\par\medskip\noindent\textbf{{An example.}} The road cut's first joint dips $64^\circ$ toward $123^\circ$. Its pole
plunges $26^\circ$ toward $303^\circ$: the last quadrant, $r = 57^\circ$. From the table, $T(33^\circ, 26^\circ) =
\typed{{{d4(lv)}}}$, $T(57^\circ, 26^\circ) = \typed{{{d4(mv)}}}$ and $T(90^\circ, 64^\circ) = \typed{{{d4(nv)}}}$, so
\[ l = +{f4(lv)}, \qquad m = -{f4(mv)}, \qquad n = {f4(nv)}. \]

\section{{Multiplying without multiplying: prosthaphaeresis}}
Without $T$, a direction cosine is a product of two numbers from Table~\ref{{tab:trig}}, and a product of four-figure
numbers by hand is slow and easy to get wrong. Astronomers of the sixteenth century, before logarithms, turned it into
a sum with
\[ \sin a \cos b = \tfrac12 \bigl[ \sin(a + b) + \sin(a - b) \bigr], \]
and its companions $\cos a \cos b = \tfrac12[\cos(a - b) + \cos(a + b)]$ and
$\sin a \sin b = \tfrac12[\cos(a - b) - \cos(a + b)]$: two look-ups, one addition, one halving.
\par\medskip\noindent For the pole above, $m = -\cos 26^\circ \sin 57^\circ$:
\[ \sin 57^\circ \cos 26^\circ = \tfrac12 \bigl[ \sin 83^\circ + \sin 31^\circ \bigr]
   = \tfrac12 \bigl[ {f4(trig[83][0])} + {f4(trig[31][0])} \bigr] = {(trig[83][0] + trig[31][0]) / 2e4:.5f}, \]
which is the table's \typed{{{d4(mv)}}}. The same two look-ups serve any product of sines and cosines: the angle between
two lines ($\cos\theta = l_1 l_2 + m_1 m_2 + n_1 n_2$) is three of them and a sum.
''')

# ---- the half-values: a table, and the angle between two lines by look-ups alone ----
def f5(v): return f'{v / 1e5:+.5f}'.replace('+', '')
def H(x):
    """1/2 cos x from the table (x any whole angle): cos is even and turns every 360"""
    x = abs(x) % 360
    if x > 180: x = 360 - x
    return half[x][1]
o.append(r'''
\section{Half-sines and half-cosines}
With Table~\ref{tab:half} the halving is done in advance: $\sin a \cos b$ is $\tfrac12\sin(a+b) + \tfrac12\sin(a-b)$,
two look-ups and an addition. It runs to $180^\circ$, so a sum of two angles is always in it. For a negative angle,
$\tfrac12\sin(-x) = -\tfrac12\sin x$ and $\tfrac12\cos(-x) = \tfrac12\cos x$; past $180^\circ$, use $360^\circ - x$, the
sine with its sign changed. Five places, so that two halves added keep the four of the other tables.
''')
o.append(r'\begin{table}[p]\centering\sffamily\scriptsize\setlength{\tabcolsep}{2.6pt}')
o.append(r'\begin{tabular}{@{}rrr@{\hspace{9pt}}rrr@{\hspace{9pt}}rrr@{}}\toprule')
o.append(' & '.join([r'$x$ & $\frac12\sin x$ & $\frac12\cos x$'] * 3) + r' \\ \midrule')
for k in range(61):
    cells = []
    for x in (k, k + 61, k + 122):
        cells.append(f'{x} & {f5(half[x][0])} & {f5(half[x][1])}' if x <= 180 else ' & & ')
    o.append(' & '.join(cells) + r' \\' + (r'[1.4pt]' if k % 5 == 4 else ''))
o.append(r'\bottomrule\end{tabular}')
o.append(r'\caption{Half the sine and half the cosine, $0$ to $180^\circ$, for prosthaphaeresis.}\label{tab:half}\end{table}')

# the angle between two lines: the poles of the road cut's first joint (123/64) and its first of set 2 (220/58)
(t1, p1), (t2, p2) = (303, 26), (40, 32)
s_, d_, D = p1 + p2, p1 - p2, t1 - t2
terms = [d_ + D, d_ - D, s_ + D, s_ - D]
Hs = [H(x) for x in terms]
cos_t = (sum(Hs) / 2 + H(d_) - H(s_)) / 1e5
import math
exact = math.degrees(math.acos(math.cos(math.radians(p1)) * math.cos(math.radians(p2)) * math.cos(math.radians(D))
                               + math.sin(math.radians(p1)) * math.sin(math.radians(p2))))
theta = math.degrees(math.acos(cos_t))
o.append(r'''
\section{The angle between two lines, by look-ups alone}
For lines $t_1/p_1$ and $t_2/p_2$ the angle $\theta$ between them has
\[ \cos\theta = \cos p_1 \cos p_2 \cos(t_1 - t_2) + \sin p_1 \sin p_2. \]
Prosthaphaeresis, twice, takes every product out of it. With $s = p_1 + p_2$, $d = p_1 - p_2$ and $\Delta = t_1 - t_2$,
\[ \cos\theta = \tfrac12\bigl[ H(d + \Delta) + H(d - \Delta) + H(s + \Delta) + H(s - \Delta) \bigr] + H(d) - H(s), \]
where $H(x) = \tfrac12\cos x$, from Table~\ref{tab:half}: six look-ups, a sum, a halving; then Table~\ref{tab:trig}
backwards for $\theta$. For planes, take their poles; for the angle between two planes, the same.
''' + rf'''
\par\medskip\noindent\textbf{{An example.}} The road cut's first joint, 123/64, and the first of its second set,
220/58: their poles are $t_1/p_1 = 303/26$ and $t_2/p_2 = 040/32$, so $s = {s_}^\circ$, $d = {d_}^\circ$,
$\Delta = {D}^\circ$, and
\par\smallskip
{{\sffamily\small\noindent\begin{{tabular}}{{@{{}}lr@{{}}}}
$H({terms[0]}^\circ)$ & ${f5(Hs[0])}$ \\ $H({terms[1]}^\circ)$ & ${f5(Hs[1])}$ \\
$H({terms[2]}^\circ)$ & ${f5(Hs[2])}$ \\ $H({terms[3]}^\circ)$ & ${f5(Hs[3])}$ \\ \midrule
the sum, halved & ${f5(sum(Hs) / 2)}$ \\ $+\,H({d_}^\circ)$ & ${f5(H(d_))}$ \\ $-\,H({s_}^\circ)$ & ${f5(-H(s_))}$ \\ \midrule
$\cos\theta$ & ${cos_t:.4f}$ \\
\end{{tabular}}}}
\par\smallskip\noindent
so $\theta = {theta:.1f}^\circ$ (to more places than the tables give, ${exact:.2f}^\circ$). The angle between the two
joints is the angle between their poles: about ${round(theta)}^\circ$.
''')

# ---- the worksheets: to photocopy, or to copy into a field book ----
def box_rows(rows, cols=('Line 1', 'Line 2')):
    out = [r'{\sffamily\small\renewcommand{\arraystretch}{2.05}\noindent\begin{tabularx}{\linewidth}{@{}>{\raggedright\arraybackslash}X|'
           + '|'.join(['p{0.2\\linewidth}'] * len(cols)) + r'|@{}}\cline{2-' + str(len(cols) + 1) + '}']
    out.append(r'\multicolumn{1}{@{}l|}{} & ' + ' & '.join(rf'\multicolumn{{1}}{{c|}}{{\textbf{{{c}}}}}' for c in cols)
               + r' \\ \hline')
    for r in rows:
        if r.startswith('#'):
            out.append(r'\multicolumn{' + str(len(cols) + 1) + r'}{@{}l}{\footnotesize\bfseries ' + r[1:] + r'} \\ \hline')
        else: out.append(r + ' & ' * len(cols) + r' \\ \hline')
    out.append(r'\end{tabularx}}')
    return '\n'.join(out)
o.append(r'\clearpage\section*{Worksheet A: a line\rq s direction cosines}\markright{Worksheet A}')
o.append(r'{\footnotesize\sffamily (Copy this page, or rule it in a field book. $H$: Table~\ref{tab:half}; signs: the quadrant table above.)}\par\medskip')
o.append(box_rows([
    '#The line (a plane: its pole)',
    'trend $t$', 'plunge $p$', '$r$, the angle from N or S', 'signs of $l$, $m$',
    r'#$m = \tfrac12\sin(r+p) + \tfrac12\sin(r-p)$',
    r'$\tfrac12\sin(r+p)$', r'$\tfrac12\sin(r-p)$', r'$m$ (with its sign)',
    r'#$l = \tfrac12\sin(90^\circ-r+p) + \tfrac12\sin(90^\circ-r-p)$',
    r'$\tfrac12\sin(90^\circ-r+p)$', r'$\tfrac12\sin(90^\circ-r-p)$', r'$l$ (with its sign)',
    r'#$n = \sin p$', r'$n$']))
o.append(r'\clearpage\section*{Worksheet B: the angle between two lines}\markright{Worksheet B}')
o.append(r'{\footnotesize\sffamily (Copy this page. $H(x) = \tfrac12\cos x$, Table~\ref{tab:half}: an angle past $180^\circ$ as $360^\circ$ less it; a negative one as positive.)}\par\medskip')
o.append(box_rows([
    '#The two lines (planes: their poles)',
    r'line 1: $t_1/p_1$', r'line 2: $t_2/p_2$',
    r'$s = p_1 + p_2$', r'$d = p_1 - p_2$', r'$\Delta = t_1 - t_2$',
    '#Six look-ups',
    r'$H(d+\Delta)$', r'$H(d-\Delta)$', r'$H(s+\Delta)$', r'$H(s-\Delta)$', r'their sum, halved', r'$+ H(d)$', r'$- H(s)$',
    '#The angle',
    r'$\cos\theta$, the total', r'$\theta$ (Table~\ref{tab:trig}, backwards)'], cols=('Value',)))

# ---- F-2: T, in blocks of plunges; two halves of the trends a page ----
blocks = [(0, 18), (19, 36), (37, 54), (55, 72), (73, 90)]
halves = [(0, 45), (46, 90)]
first = True
for (p0, p1) in blocks:
    for (t0, t1) in halves:
        o.append(r'\clearpage')
        cap = (r'\caption{$T(t, p) = \cos p \sin t$, in ten-thousandths: $t$ the trend (down), $p$ the plunge '
               r'(across). $l$, $m$ and $n$ from it as in the text.}\label{tab:T}' if first else
               rf'\caption*{{Table~\ref{{tab:T}}, continued: plunge {p0}--{p1}$^\circ$, trend {t0}--{t1}$^\circ$.}}')
        o.append(r'\begin{table}[p]\centering')
        o.append(rf'{{\fontsize{{{SIZE}}}{{{SIZE * 1.22:.2f}}}\selectfont\sffamily\setlength{{\tabcolsep}}{{1.1pt}}')
        cols = 'r|' + 'r' * (p1 - p0 + 1)
        o.append(rf'\begin{{tabular}}{{@{{}}{cols}@{{}}}}')
        o.append(r'\textbf{t\,\textbackslash\,p} & ' + ' & '.join(rf'\textbf{{{p}}}' for p in range(p0, p1 + 1)) + r' \\ \hline')
        for t in range(t0, t1 + 1):
            row = rf'\textbf{{{t}}} & ' + ' & '.join(d4(T[t][p]) for p in range(p0, p1 + 1))
            o.append(row + r' \\' + (r'[1.6pt]' if t % 5 == 4 else ''))
        o.append(r'\end{tabular}}')
        o.append(cap + r'\end{table}')
        first = False
open(OUT, 'w', encoding='utf-8', newline='\n').write('\n'.join(o) + '\n')
print('tables:', OUT)
