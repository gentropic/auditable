# GEN.PY -- the tables appendix, set: tables.c's numbers (StarStereo's own trigonometry) into LaTeX for ssmanual.
#   python gen.py TABLES.TXT OUT.TEX [SIZE_PT]
# Writes the appendix's body: the trig table (Table F-1), the one table T that holds every direction cosine
# (Table F-2, in blocks of plunges, two halves of trends a page), and the method by hand (prosthaphaeresis), worked
# on the road cut's first joint.
import sys

SRC, OUT = sys.argv[1], sys.argv[2]
SIZE = float(sys.argv[3]) if len(sys.argv) > 3 else 5.5
L = open(SRC).read().split('\n')
i, j = L.index('trig'), L.index('T')
trig = {int(r.split()[0]): list(map(int, r.split()[1:])) for r in L[i + 1:j] if r.strip()}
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
