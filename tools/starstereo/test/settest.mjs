#!/usr/bin/env node
// The set finder (core/sets.c, integer only) against a floating-point EM written here, on samples drawn from known
// sets: does BIC pick the right number, does each set land on its true axis, and does the integer fit sit where
// the floating-point one converges (started from the engine's answer, the float EM must not move far).
//   node tools/starstereo/test/settest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { TOCHER } from '../../wuffle/src/samples.js';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'settest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'settest.exe' : 'settest');
const core = path.join(root, 'core');
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'settest.c'),
  ...['fixmath.c', 'stereo.c', 'stats.c', 'sets.c'].map((f) => path.join(core, f))], { stdio: 'inherit' });

const R = Math.PI / 180;
const pole = (dd, dip) => { const t = (dd + 180) * R, p = (90 - dip) * R; return [Math.sin(t) * Math.cos(p), Math.cos(t) * Math.cos(p), -Math.sin(p)]; };
const line = (tr, pl) => [Math.sin(tr * R) * Math.cos(pl * R), Math.cos(tr * R) * Math.cos(pl * R), -Math.sin(pl * R)];
const toPlane = (v) => { let [e, n, u] = v; if (u > 0) { e = -e; n = -n; u = -u; } return [((Math.atan2(e, n) / R) + 180 + 360) % 360, 90 - Math.asin(-u) / R]; };
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const angle = (a, b) => Math.acos(Math.min(1, Math.abs(dot(a, b)))) / R;

let seed = 11;
// mulberry32: an LCG mod 2^31 correlates successive draws, and tilted the girdles kbtest makes (a bias that grew with n)
const rnd = () => { seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
// a Fisher sample about mu (Wood's method), axial (either sign)
function fisher(mu, kappa, m) {
  const out = [];
  const a = Math.abs(mu[2]) < 0.9 ? [0, 0, 1] : [1, 0, 0];
  let u1 = [mu[1] * a[2] - mu[2] * a[1], mu[2] * a[0] - mu[0] * a[2], mu[0] * a[1] - mu[1] * a[0]];
  const l = Math.hypot(...u1); u1 = u1.map((x) => x / l);
  const u2 = [mu[1] * u1[2] - mu[2] * u1[1], mu[2] * u1[0] - mu[0] * u1[2], mu[0] * u1[1] - mu[1] * u1[0]];
  for (let i = 0; i < m; i++) {
    const u = rnd(), w = 1 + Math.log(u + (1 - u) * Math.exp(-2 * kappa)) / kappa, s = Math.sqrt(Math.max(0, 1 - w * w)), th = 2 * Math.PI * rnd();
    const v = [0, 1, 2].map((k) => w * mu[k] + s * (Math.cos(th) * u1[k] + Math.sin(th) * u2[k]));
    out.push(rnd() < 0.5 ? v : v.map((x) => -x));
  }
  return out;
}
function uniform(m) {
  return Array.from({ length: m }, () => { const z = 2 * rnd() - 1, t = 2 * Math.PI * rnd(), s = Math.sqrt(1 - z * z); return [s * Math.cos(t), s * Math.sin(t), z]; });
}
const truth3 = [pole(130, 70), pole(220, 60), pole(10, 15)];
const samples = {
  three: { att: [...fisher(truth3[0], 40, 80), ...fisher(truth3[1], 25, 60), ...fisher(truth3[2], 60, 40), ...uniform(15)].map(toPlane), k: 3, truth: truth3 },
  one: { att: fisher(pole(300, 45), 30, 80).map(toPlane), k: 1, truth: [pole(300, 45)] },
  uniform: { att: uniform(150).map(toPlane), k: 0 },
  tocher: { att: TOCHER.split('\n').filter((l) => /^\d/.test(l)).map((l) => l.split(',').slice(0, 2).map(Number)) },
};

// ---- the floating-point reference: the same model, the same steps ----
const logsinh = (k) => k + Math.log1p(-Math.exp(-2 * k)) - Math.LN2;
const logcosh = (y) => y + Math.log1p(Math.exp(-2 * y)) - Math.LN2;
const kappaOf = (r) => {
  const g = (k) => 1 - Math.tanh(k / 2) / k;
  let lo = 0.05, hi = 400;
  if (r <= g(lo)) return lo; if (r >= g(hi)) return hi;
  for (let i = 0; i < 100; i++) { const m = (lo + hi) / 2; if (g(m) < r) lo = m; else hi = m; }
  return lo;
};
function s1(T) {     // the top eigenvector of a symmetric 3x3 (power iteration, shifted to be safe)
  let v = [0.577, 0.577, 0.577];
  for (let i = 0; i < 500; i++) {
    const w = [0, 1, 2].map((r) => T[r][0] * v[0] + T[r][1] * v[1] + T[r][2] * v[2] + v[r]);
    const l = Math.hypot(...w); v = w.map((x) => x / l);
  }
  return v;
}
function loglik(d, sets, noise) {
  let ll = 0;
  const resp = d.map((x) => {
    const L = sets.map((s) => Math.log(s.pi) + Math.log(s.kappa) - Math.log(4 * Math.PI) - logsinh(s.kappa) + logcosh(s.kappa * Math.abs(dot(x, s.axis))));
    if (noise > 0) L.push(Math.log(noise) - Math.log(4 * Math.PI));      // the uniform background, last
    const m = Math.max(...L), e = L.map((l) => Math.exp(l - m)), sum = e.reduce((a, b) => a + b, 0);
    ll += m + Math.log(sum);
    return e.map((v) => v / sum);
  });
  return { ll, resp };
}
function emFrom(d, sets, noise) {
  let prev = -Infinity, cur = loglik(d, sets, noise);
  for (let it = 0; it < 2000 && cur.ll - prev > 1e-9; it++) {
    sets = sets.map((s, j) => {
      const T = [[0, 0, 0], [0, 0, 0], [0, 0, 0]];
      let q = 0;
      d.forEach((x, i) => { const r = cur.resp[i][j]; q += r; for (let a = 0; a < 3; a++) for (let b = 0; b < 3; b++) T[a][b] += r * x[a] * x[b]; });
      const axis = s1(T);
      let rb = 0; d.forEach((x, i) => { rb += cur.resp[i][j] * Math.abs(dot(x, axis)); });
      return { axis, pi: q / d.length, kappa: kappaOf(rb / q) };
    });
    noise = d.reduce((a, _, i) => a + cur.resp[i][sets.length], 0) / d.length;
    prev = cur.ll; cur = loglik(d, sets, noise);
  }
  return { sets, ll: cur.ll, noise };
}

let fails = 0;
const check = (what, ok, detail) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}${detail ? ': ' + detail : ''}`); if (!ok) fails++; };
for (const [name, s] of Object.entries(samples)) {
  const file = path.join(work, name + '.txt');
  fs.writeFileSync(file, s.att.map(([a, b]) => `${a.toFixed(2)} ${b.toFixed(2)}`).join('\n') + '\n');
  const t0 = Date.now();
  const got = JSON.parse(execFileSync(exe, [file, String(s.k || 2)], { encoding: 'utf8' }));
  const ms = Date.now() - t0;
  const d = s.att.map(([a, b]) => pole(Math.round(a * 100) / 100, Math.round(b * 100) / 100));
  console.log(`-- ${name} (${d.length}): BIC ${got.bics.map((b) => b < 0 ? '-' : b.toFixed(1)).join(' ')}  -> ${got.chosen} sets (${ms} ms)`);
  if (s.k !== undefined) check(`BIC chooses ${s.k}`, got.chosen === s.k, `chose ${got.chosen}`);
  if (!got.em) continue;
  const eng = got.em.sets.map((e) => ({ axis: line(e.trend, e.plunge), kappa: e.kappa, pi: e.pi }));
  if (s.truth) {
    for (const t of s.truth) {
      const best = Math.min(...eng.map((e) => angle(e.axis, t)));
      const [dd, dip] = toPlane(t);
      check(`a set found near ${dd.toFixed(0).padStart(3, '0')}/${dip.toFixed(0)}`, best < 4, `${best.toFixed(2)} degrees off`);
    }
  }
  // the engine's likelihood, recomputed in floating point at the engine's own parameters
  const at = loglik(d, eng, got.em.noise).ll;
  check('ln L at the engine\'s fit, engine vs floating point', Math.abs(at - got.em.ll) < 0.05 * Math.max(1, d.length / 100), `${got.em.ll.toFixed(3)} vs ${at.toFixed(3)}`);
  // and the float EM, started there, must stay put
  const ref = emFrom(d, eng, got.em.noise);
  const moved = Math.max(...ref.sets.map((r, j) => angle(r.axis, eng[j].axis)));
  const dk = Math.max(...ref.sets.map((r, j) => Math.abs(r.kappa / eng[j].kappa - 1)));
  const dp = Math.max(...ref.sets.map((r, j) => Math.abs(r.pi - eng[j].pi)));
  check('the float EM from the engine\'s fit: axes stay', moved < 0.1, `${moved.toFixed(4)} degrees`);
  check('... kappas stay (relative)', dk < 0.01, dk.toFixed(5));
  check('... shares stay', dp < 0.002 && Math.abs(ref.noise - got.em.noise) < 0.002, `${dp.toFixed(5)}, background ${got.em.noise.toFixed(4)} -> ${ref.noise.toFixed(4)}`);
  check('... ln L gains little', ref.ll - at < 0.05 * Math.max(1, d.length / 100), `+${(ref.ll - at).toFixed(4)}`);
  console.log('      ' + got.em.sets.map((e, j) => `set ${j + 1}: ${e.n} (axis ${e.trend.toFixed(1)}->${e.plunge.toFixed(1)}, kappa ${e.kappa.toFixed(1)})`).join('; ')
    + `; background ${(got.em.noise * 100).toFixed(1)}%, outliers ${got.em.outliers}; ${got.em.iters} iterations`);
  if (got.kmeans) console.log('      k-means k=' + got.kmeans.k + ': ' + got.kmeans.sets.map((e) => `${e.n} @ ${e.trend.toFixed(1)}->${e.plunge.toFixed(1)}`).join('; '));
}
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
