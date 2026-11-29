#!/usr/bin/env node
// Two samples, one population? (core/stats.c stat_compare, stat_f_z). Paulson's approximation to F's tail against
// the exact F (the incomplete beta, in floating point); the two statistics against floating point; their rejection
// rates under the null by Monte Carlo; their power against a shifted mean and an unequal spread.
//   node tools/starstereo/test/cmptest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'cmptest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'cmptest.exe' : 'cmptest');
const core = path.join(root, 'core');
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'cmptest.c'),
  ...['fixmath.c', 'stereo.c', 'stats.c'].map((f) => path.join(core, f))], { stdio: 'inherit' });

// ---- the exact F: its upper tail through the regularized incomplete beta (Lentz's continued fraction) ----
function lgamma(x) {
  const g = 7, c = [0.99999999999980993, 676.5203681218851, -1259.1392167224028, 771.32342877765313, -176.61502916214059,
    12.507343278686905, -0.13857109526572012, 9.9843695780195716e-6, 1.5056327351493116e-7];
  if (x < 0.5) return Math.log(Math.PI / Math.sin(Math.PI * x)) - lgamma(1 - x);
  x -= 1; let a = c[0]; const t = x + g + 0.5;
  for (let i = 1; i < 9; i++) a += c[i] / (x + i);
  return 0.5 * Math.log(2 * Math.PI) + (x + 0.5) * Math.log(t) - t + Math.log(a);
}
function betacf(a, b, x) {
  let c = 1, d = 1 - (a + b) * x / (a + 1); d = 1 / (Math.abs(d) < 1e-300 ? 1e-300 : d); let h = d;
  for (let m = 1; m < 300; m++) {
    const m2 = 2 * m;
    let aa = m * (b - m) * x / ((a + m2 - 1) * (a + m2));
    d = 1 + aa * d; d = 1 / (Math.abs(d) < 1e-300 ? 1e-300 : d); c = 1 + aa / c; h *= d * c;
    aa = -(a + m) * (a + b + m) * x / ((a + m2) * (a + m2 + 1));
    d = 1 + aa * d; d = 1 / (Math.abs(d) < 1e-300 ? 1e-300 : d); c = 1 + aa / c; const del = d * c; h *= del;
    if (Math.abs(del - 1) < 1e-14) break;
  }
  return h;
}
function ibeta(a, b, x) {
  if (x <= 0) return 0; if (x >= 1) return 1;
  const bt = Math.exp(lgamma(a + b) - lgamma(a) - lgamma(b) + a * Math.log(x) + b * Math.log(1 - x));
  return x < (a + 1) / (a + b + 2) ? bt * betacf(a, b, x) / a : 1 - bt * betacf(b, a, 1 - x) / b;
}
const fTail = (F, d1, d2) => ibeta(d2 / 2, d1 / 2, d2 / (d2 + d1 * F));          // P(F' > F)
const fQuant = (p, d1, d2) => { let lo = 0, hi = 1e4; for (let i = 0; i < 200; i++) { const m = (lo + hi) / 2; if (fTail(m, d1, d2) > p) lo = m; else hi = m; } return lo; };

let fails = 0;
const check = (what, ok, detail) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}${detail ? ': ' + detail : ''}`); if (!ok) fails++; };

// ---- Paulson's decisions, either side of the exact 5% and 1% points ----
{
  const cases = [];
  for (const d1 of [2, 6, 20, 80, 300]) for (const d2 of [6, 20, 80, 300, 2000]) for (const [p, zc] of [[0.05, 1.645], [0.01, 2.326]]) {
    const q = fQuant(p, d1, d2);
    cases.push({ d1, d2, p, zc, F: q * 0.95, want: false }, { d1, d2, p, zc, F: q * 1.05, want: true });
  }
  const file = path.join(work, 'z.txt');
  fs.writeFileSync(file, cases.map((c) => `${c.F} ${c.d1} ${c.d2}`).join('\n') + '\n');
  const zs = execFileSync(exe, ['z', file], { encoding: 'utf8' }).trim().split(/\r?\n/).map(Number);
  const wrong = cases.filter((c, i) => (zs[i] >= c.zc) !== c.want);
  check(`Paulson's z: the right side of the exact 5% and 1% points within 5% of F (${cases.length} cases, d1 2..300, d2 6..2000)`,
    wrong.length === 0, wrong.map((c) => `d1 ${c.d1} d2 ${c.d2} p ${c.p} F ${c.F.toFixed(3)}`).join('; '));
}

// ---- samples ----
const R = Math.PI / 180;
const toPlane = (v) => { let [e, n, u] = v; if (u > 0) { e = -e; n = -n; u = -u; } return [((Math.atan2(e, n) / R) + 180 + 360) % 360, 90 - Math.asin(-u) / R]; };
const pole = (dd, dip) => { const t = (dd + 180) * R, p = (90 - dip) * R; return [Math.sin(t) * Math.cos(p), Math.cos(t) * Math.cos(p), -Math.sin(p)]; };
let seed = 99;
// mulberry32: an LCG mod 2^31 correlates successive draws, and tilted the girdles kbtest makes (a bias that grew with n)
const rnd = () => { seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
function draw(mu, kappa, m) {
  const a = Math.abs(mu[2]) < 0.9 ? [0, 0, 1] : [1, 0, 0];
  let u1 = [mu[1] * a[2] - mu[2] * a[1], mu[2] * a[0] - mu[0] * a[2], mu[0] * a[1] - mu[1] * a[0]];
  const l = Math.hypot(...u1); u1 = u1.map((x) => x / l);
  const u2 = [mu[1] * u1[2] - mu[2] * u1[1], mu[2] * u1[0] - mu[0] * u1[2], mu[0] * u1[1] - mu[1] * u1[0]];
  return Array.from({ length: m }, () => {
    const u = rnd(), w = 1 + Math.log(u + (1 - u) * Math.exp(-2 * kappa)) / kappa, s = Math.sqrt(Math.max(0, 1 - w * w)), th = 2 * Math.PI * rnd();
    const v = [0, 1, 2].map((k) => w * mu[k] + s * (Math.cos(th) * u1[k] + Math.sin(th) * u2[k]));
    return rnd() < 0.5 ? v : v.map((x) => -x);
  });
}
const turn = (mu, deg) => { const [dd, dip] = toPlane(mu.map((x) => -x)); return pole(dd, Math.min(89, dip) - deg); };   // (a pole tipped deg)
const pick = () => pole(360 * rnd(), 20 + 60 * rnd());
function engine(pairs) {
  const file = path.join(work, 'g.txt'), fmt = (s) => s.map(toPlane).map(([a, b]) => `${a.toFixed(3)} ${b.toFixed(3)}`).join('\n');
  fs.writeFileSync(file, pairs.map(([a, b]) => fmt(a) + '\n--\n' + fmt(b)).join('\n\n') + '\n');
  return execFileSync(exe, ['g', file], { encoding: 'utf8' }).trim().split(/\r?\n/).map((l) => l.split(' ').map(Number));
}
function float(a, b) {      // the same statistics in floating point (planes rounded as the file has them)
  const rd = (s) => s.map(toPlane).map(([x, y]) => pole(Math.round(x * 1000) / 1000, Math.round(y * 1000) / 1000));
  const res = (d) => {
    const T = [[0, 0, 0], [0, 0, 0], [0, 0, 0]];
    for (const x of d) for (let i = 0; i < 3; i++) for (let j = 0; j < 3; j++) T[i][j] += x[i] * x[j];
    let v = [0.577, 0.577, 0.577];
    for (let i = 0; i < 300; i++) { const w = [0, 1, 2].map((r) => T[r][0] * v[0] + T[r][1] * v[1] + T[r][2] * v[2]); const l = Math.hypot(...w); v = w.map((x) => x / l); }
    return d.reduce((s, x) => { const sg = x[0] * v[0] + x[1] * v[1] + x[2] * v[2] < 0 ? -1 : 1; return s.map((c, k) => c + sg * x[k]); }, [0, 0, 0]);
  };
  const A = rd(a), B = rd(b), r1 = res(A); let r2 = res(B);
  if (r1[0] * r2[0] + r1[1] * r2[1] + r1[2] * r2[2] < 0) r2 = r2.map((x) => -x);
  const R1 = Math.hypot(...r1), R2 = Math.hypot(...r2), R = Math.hypot(...r1.map((c, k) => c + r2[k])), n1 = A.length, n2 = B.length, N = n1 + n2;
  const kp = (N - 2) / (N - R1 - R2), fm = (N - 2) * (R1 + R2 - R) / (N - R1 - R2) / (1 + 3 / (8 * kp)), num = (n2 - 1) * (n1 - R1), den = (n1 - 1) * (n2 - R2);
  return [fm, Math.max(num / den, den / num)];
}
const rate = (rs, k) => rs.filter((r) => r[k] > 0).length / rs.length;

{   // the statistics against floating point
  const pairs = Array.from({ length: 30 }, () => { const m = pick(); return [draw(m, 10 + 40 * rnd(), 20 + Math.floor(60 * rnd())), draw(turn(m, 30 * rnd()), 10 + 40 * rnd(), 20 + Math.floor(60 * rnd()))]; });
  const rs = engine(pairs);
  const worst = Math.max(...pairs.map(([a, b], i) => { const [fm, fd] = float(a, b); return Math.max(Math.abs(rs[i][0] - fm) / Math.max(1, fm), Math.abs(rs[i][4] - fd) / fd); }));
  check('both statistics = floating point (30 pairs)', worst < 0.01, `largest relative difference ${worst.toFixed(5)}`);
}
{   // under the null: one population
  const pairs = Array.from({ length: 500 }, () => { const m = pick(), k = 20 + 40 * rnd(); return [draw(m, k, 40), draw(m, k, 50)]; });
  const rs = engine(pairs), rm = rate(rs, 3), rd = rate(rs, 7);
  check('one population: "same mean?" rejects at about 5% (an approximation: 5.5-6.5% by Monte Carlo)', rm >= 0.025 && rm <= 0.085, `${(rm * 100).toFixed(1)}% of 500`);
  check('one population: "same spread?" rejects at about 5%', rd >= 0.025 && rd <= 0.08, `${(rd * 100).toFixed(1)}% of 500`);
}
{   // power
  const shift = engine(Array.from({ length: 100 }, () => { const m = pick(); return [draw(m, 30, 40), draw(turn(m, 10), 30, 40)]; }));
  check('means 10 degrees apart (kappa 30, 40 each): told apart', rate(shift, 3) > 0.9, `${(rate(shift, 3) * 100).toFixed(0)}% of 100`);
  const spread = engine(Array.from({ length: 100 }, () => { const m = pick(); return [draw(m, 10, 40), draw(m, 40, 40)]; }));
  check('kappa 10 against 40 (40 each): told apart', rate(spread, 7) > 0.9, `${(rate(spread, 7) * 100).toFixed(0)}% of 100`);
}
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
