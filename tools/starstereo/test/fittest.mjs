#!/usr/bin/env node
// Is it Fisher? (core/stats.c stat_fisher_fit). The constants are Stephens's (1974) and FLE's (1987), so they are
// checked here by Monte Carlo rather than trusted: drawn from a Fisher distribution, each test must reject at its
// nominal 5%; drawn from something else (an elliptical cluster, two spreads mixed), it must mostly reject. And
// the integer statistics are set against the same computed in floating point.
//   node tools/starstereo/test/fittest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'fittest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'fittest.exe' : 'fittest');
const core = path.join(root, 'core');
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'fittest.c'),
  ...['fixmath.c', 'stereo.c', 'stats.c'].map((f) => path.join(core, f))], { stdio: 'inherit' });

const R = Math.PI / 180;
const toPlane = (v) => { let [e, n, u] = v; if (u > 0) { e = -e; n = -n; u = -u; } return [((Math.atan2(e, n) / R) + 180 + 360) % 360, 90 - Math.asin(-u) / R]; };
const pole = (dd, dip) => { const t = (dd + 180) * R, p = (90 - dip) * R; return [Math.sin(t) * Math.cos(p), Math.cos(t) * Math.cos(p), -Math.sin(p)]; };
let seed = 2024;
// mulberry32: an LCG mod 2^31 correlates successive draws, and tilted the girdles kbtest makes (a bias that grew with n)
const rnd = () => { seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
const frame = (mu) => {
  const a = Math.abs(mu[2]) < 0.9 ? [0, 0, 1] : [1, 0, 0];
  let u1 = [mu[1] * a[2] - mu[2] * a[1], mu[2] * a[0] - mu[0] * a[2], mu[0] * a[1] - mu[1] * a[0]];
  const l = Math.hypot(...u1); u1 = u1.map((x) => x / l);
  return [u1, [mu[1] * u1[2] - mu[2] * u1[1], mu[2] * u1[0] - mu[0] * u1[2], mu[0] * u1[1] - mu[1] * u1[0]]];
};
// a Fisher draw; stretch > 1 makes it elliptical (the tangent offsets stretched one way)
function draw(mu, kappa, m, stretch = 1) {
  const [u1, u2] = frame(mu), out = [];
  for (let i = 0; i < m; i++) {
    const u = rnd(), w = 1 + Math.log(u + (1 - u) * Math.exp(-2 * kappa)) / kappa, s = Math.sqrt(Math.max(0, 1 - w * w)), th = 2 * Math.PI * rnd();
    let v = [0, 1, 2].map((k) => w * mu[k] + s * (stretch * Math.cos(th) * u1[k] + Math.sin(th) * u2[k]));
    const l = Math.hypot(...v); v = v.map((x) => x / l);
    out.push(v);
  }
  return out;
}
const randomMu = () => { const z = -rnd(), t = 2 * Math.PI * rnd(), s = Math.sqrt(1 - z * z); return [s * Math.cos(t), s * Math.sin(t), z]; };

function engine(samples) {
  const file = path.join(work, 's.txt');
  fs.writeFileSync(file, samples.map((sm) => sm.map(toPlane).map(([a, b]) => `${a.toFixed(3)} ${b.toFixed(3)}`).join('\n')).join('\n\n') + '\n');
  return execFileSync(exe, [file], { encoding: 'utf8' }).trim().split(/\r?\n/).map((l) => l.split(' ').map(Number));
}
// the same, in floating point: S1, the mean folded to it, then the two statistics
function float(d) {
  const T = [[0, 0, 0], [0, 0, 0], [0, 0, 0]];
  for (const x of d) for (let a = 0; a < 3; a++) for (let b = 0; b < 3; b++) T[a][b] += x[a] * x[b];
  let v = [0.577, 0.577, 0.577];
  for (let i = 0; i < 300; i++) { const w = [0, 1, 2].map((r) => T[r][0] * v[0] + T[r][1] * v[1] + T[r][2] * v[2]); const l = Math.hypot(...w); v = w.map((x) => x / l); }
  const f = d.map((x) => (x[0] * v[0] + x[1] * v[1] + x[2] * v[2] < 0 ? x.map((c) => -c) : x));
  let m = f.reduce((s, x) => s.map((c, k) => c + x[k]), [0, 0, 0]); const ml = Math.hypot(...m); m = m.map((c) => c / ml);
  const [a, b] = frame(m), n = d.length;
  const xs = f.map((x) => 1 - (x[0] * m[0] + x[1] * m[1] + x[2] * m[2])).sort((p, q) => p - q);
  const us = f.map((x) => (Math.atan2(x[0] * b[0] + x[1] * b[1] + x[2] * b[2], x[0] * a[0] + x[1] * a[1] + x[2] * a[2]) / (2 * Math.PI) + 0.5)).sort((p, q) => p - q);
  const xbar = xs.reduce((s, x) => s + x, 0) / n;
  let D = 0, Dp = 0, Dm = 0;
  xs.forEach((x, i) => { const F = 1 - Math.exp(-x / xbar); D = Math.max(D, (i + 1) / n - F, F - i / n); });
  us.forEach((u, i) => { Dp = Math.max(Dp, (i + 1) / n - u); Dm = Math.max(Dm, u - i / n); });
  const sq = Math.sqrt(n);
  return [(D - 0.2 / n) * (sq + 0.26 + 0.5 / sq), (Dp + Dm) * (sq - 0.567 + 1.623 / sq)];
}

let fails = 0;
const check = (what, ok, detail) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}${detail ? ': ' + detail : ''}`); if (!ok) fails++; };
const rate = (rs, k) => rs.filter((r) => r[k] > 0).length / rs.length;

for (const n of [30, 100]) {
  const samples = Array.from({ length: 400 }, () => draw(randomMu(), 5 + 45 * rnd(), n));
  const rs = engine(samples);
  const me = rate(rs, 2), mu = rate(rs, 3);
  check(`Fisher, n ${n}: the colatitude test rejects at about 5%`, me >= 0.02 && me <= 0.085, `${(me * 100).toFixed(1)}% of 400`);
  check(`Fisher, n ${n}: the longitude test rejects at about 5%`, mu >= 0.02 && mu <= 0.085, `${(mu * 100).toFixed(1)}% of 400`);
  if (n === 100) {
    const diffs = samples.slice(0, 20).map((s, i) => { const [fm, fu] = float(s); return Math.max(Math.abs(fm - rs[i][0]), Math.abs(fu - rs[i][1])); });
    check('the integer statistics = floating point (20 samples)', Math.max(...diffs) < 0.01, `largest difference ${Math.max(...diffs).toFixed(4)}`);
  }
}
const ell = engine(Array.from({ length: 100 }, () => draw(randomMu(), 30, 100, 3)));
check('an elliptical cluster (stretched 3:1): the longitudes reject it', rate(ell, 3) > 0.8, `${(rate(ell, 3) * 100).toFixed(0)}% of 100`);
const mix = engine(Array.from({ length: 100 }, () => { const m = randomMu(); return [...draw(m, 300, 60), ...draw(m, 4, 40)]; }));
check('two spreads mixed (kappa 300 and 4): the colatitudes reject it', rate(mix, 2) > 0.8, `${(rate(mix, 2) * 100).toFixed(0)}% of 100`);
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
