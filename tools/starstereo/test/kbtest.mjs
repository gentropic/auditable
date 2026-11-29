#!/usr/bin/env node
// Kent and Bingham (core/stats.c stat_kent, stat_bingham): the integral Bingham's estimator solves, against a fine
// floating-point integration; the estimates, the fitted moments equal to the sample's; and the confidence cones'
// coverage by Monte Carlo -- the true axis or mean inside the 95% cone about 95% of the time.
//   node tools/starstereo/test/kbtest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'kbtest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'kbtest.exe' : 'kbtest');
const core = path.join(root, 'core');
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'kbtest.c'),
  ...['fixmath.c', 'stereo.c', 'stats.c'].map((f) => path.join(core, f))], { stdio: 'inherit' });

let fails = 0;
const check = (what, ok, detail) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}${detail ? ': ' + detail : ''}`); if (!ok) fails++; };
const R = Math.PI / 180;
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const norm = (v) => { const l = Math.hypot(...v); return v.map((x) => x / l); };
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];

// ---- Bingham's expectations, in floating point: a fine midpoint rule over the hemisphere about e1 ----
function moments(k2, k3) {
  const NT = 1500, NP = 300; let Z = 0, A2 = 0, A3 = 0;
  for (let i = 0; i < NT; i++) {
    const th = (i + 0.5) / NT * Math.PI / 2, s2 = Math.sin(th) ** 2, w0 = Math.sin(th);
    for (let j = 0; j < NP; j++) {
      const ph = (j + 0.5) / NP * Math.PI / 2, x2 = s2 * Math.cos(ph) ** 2, x3 = s2 - x2, w = w0 * Math.exp(k2 * x2 + k3 * x3);
      Z += w; A2 += w * x2; A3 += w * x3;
    }
  }
  return [A2 / Z, A3 / Z];
}
{
  const ks = [[0, 0], [-1, -2], [-5, -5], [-3, -40], [-20, -60], [-100, -300], [-0.5, -800], [-1500, -3000]];
  const file = path.join(work, 'm.txt');
  fs.writeFileSync(file, ks.map(([a, b]) => `${a} ${b}`).join('\n') + '\n');
  const got = execFileSync(exe, ['m', file], { encoding: 'utf8' }).trim().split(/\r?\n/).map((l) => l.split(' ').map(Number));
  const worst = Math.max(...ks.map(([a, b], i) => { const [t2, t3] = moments(a, b); return Math.max(Math.abs(got[i][0] / t2 - 1), Math.abs(got[i][1] / t3 - 1)); }));
  check(`Bingham's expectations = a fine integration (${ks.length} pairs, k from 0 to -3000)`, worst < 0.01, `largest relative difference ${(worst * 100).toFixed(3)}%`);
}

// ---- samples ----
let seed = 31;
// mulberry32: an LCG mod 2^31 correlates successive draws, and tilted the girdles kbtest makes (a bias that grew with n)
const rnd = () => { seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
const gauss = () => Math.sqrt(-2 * Math.log(rnd() + 1e-12)) * Math.cos(2 * Math.PI * rnd());
const frame = () => {
  const z = -rnd(), t = 2 * Math.PI * rnd(), s = Math.sqrt(1 - z * z), e1 = [s * Math.cos(t), s * Math.sin(t), z];
  const e2 = norm(cross(e1, Math.abs(e1[2]) < 0.9 ? [0, 0, 1] : [1, 0, 0])), e3 = cross(e1, e2);
  const a = 2 * Math.PI * rnd(), c = Math.cos(a), sn = Math.sin(a);       // the axes turned a random amount about e1
  return [e1, e2.map((x, k) => c * x + sn * e3[k]), e3.map((x, k) => -sn * e2[k] + c * x)];
};
const flip = (v) => (rnd() < 0.5 ? v : v.map((x) => -x));
const cluster = ([e1, e2, e3], s2, s3, n) => Array.from({ length: n }, () => { const a = gauss() * s2 * R, b = gauss() * s3 * R; return flip(norm(e1.map((x, k) => x + a * e2[k] + b * e3[k]))); });
const girdle = ([e1, e2, e3], s, n) => Array.from({ length: n }, () => { const t = 2 * Math.PI * rnd(), c = gauss() * s * R; return flip(norm(e1.map((x, k) => Math.cos(t) * x + Math.sin(t) * e2[k] + c * e3[k]))); });
function fisher(mu, kappa, n, stretch = 1) {
  const e2 = norm(cross(mu, Math.abs(mu[2]) < 0.9 ? [0, 0, 1] : [1, 0, 0])), e3 = cross(mu, e2);
  return Array.from({ length: n }, () => {
    const u = rnd(), w = 1 + Math.log(u + (1 - u) * Math.exp(-2 * kappa)) / kappa, s = Math.sqrt(Math.max(0, 1 - w * w)), th = 2 * Math.PI * rnd();
    return flip(norm(mu.map((x, k) => w * x + s * (stretch * Math.cos(th) * e2[k] + Math.sin(th) * e3[k]))));
  });
}
function engine(samples) {
  const file = path.join(work, 's.txt');
  fs.writeFileSync(file, samples.map((s) => s.map((v) => v.map((x) => x.toFixed(9)).join(' ')).join('\n')).join('\n\n') + '\n');
  return execFileSync(exe, ['s', file], { encoding: 'utf8', maxBuffer: 64 << 20 }).trim().split(/\r?\n/).map((l) => {
    const [k, b] = l.split(' | ');
    const K = k.split(' ').map(Number), B = b.split(' ').map(Number);
    return { kent: k.trim() !== '' && !k.startsWith('- ') ? { g1: K.slice(0, 3), g2: K.slice(3, 6), kappa: K[6], beta: K[7], e2: K[8], e3: K[9] } : null,
      bing: b.trim() !== '-' ? { e: [B.slice(0, 3), B.slice(3, 6), B.slice(6, 9)], k2: B[9], k3: B[10], c01: B[11], c02: B[12], c20: B[13], c21: B[14], S2: B[15], S3: B[16], iters: B[17] } : null };
  });
}
// is t inside the elliptical cone about c (semi-angles a along u, b along u x c)? (axial: either sign)
function inside(t, c, u, a, b) {
  const v = cross(c, u), z = Math.abs(dot(t, c)), sg = dot(t, c) < 0 ? -1 : 1;
  const x = sg * dot(t, u) / z, y = sg * dot(t, v) / z;
  return (x / Math.tan(a * R)) ** 2 + (y / Math.tan(b * R)) ** 2 <= 1;
}
const cover = (hits) => hits.filter(Boolean).length / hits.length;

{   // Bingham on clusters: the fit, then e1's cone
  const fr = Array.from({ length: 400 }, frame), samples = fr.map((f) => cluster(f, 5 + 8 * rnd(), 3 + 3 * rnd(), 60));
  const rs = engine(samples);
  const worst = Math.max(...rs.slice(0, 15).map((r) => { const [t2, t3] = moments(r.bing.k2, r.bing.k3); return Math.max(Math.abs(t2 / r.bing.S2 - 1), Math.abs(t3 / r.bing.S3 - 1)); }));
  check('Bingham: the fitted k give back the sample\'s S2, S3 (15 clusters)', worst < 0.01, `largest relative difference ${(worst * 100).toFixed(3)}%`);
  const c = cover(rs.map((r, i) => inside(fr[i][0], r.bing.e[0], r.bing.e[1], r.bing.c01, r.bing.c02)));
  check('Bingham on clusters: e1\'s 95% cone holds the true axis about 95% of the time', c >= 0.92 && c <= 0.98, `${(c * 100).toFixed(1)}% of 400`);
  const maxit = Math.max(...rs.map((r) => r.bing.iters));
  check('... and the fit converges', maxit < 80, `at most ${maxit} iterations`);
}
{   // Bingham on girdles: e3, the girdle's pole (a fold axis from its pi diagram)
  const fr = Array.from({ length: 400 }, frame), samples = fr.map((f) => girdle(f, 4 + 8 * rnd(), 60));
  const rs = engine(samples);
  const c = cover(rs.map((r, i) => inside(fr[i][2], r.bing.e[2], r.bing.e[0], r.bing.c20, r.bing.c21)));
  check('Bingham on girdles: e3\'s 95% cone holds the true pole about 95% of the time', c >= 0.92 && c <= 0.98, `${(c * 100).toFixed(1)}% of 400`);
}
{   // Kent: Fisher samples and stretched ones; the mean's cone
  const mus = Array.from({ length: 400 }, () => frame()[0]);
  for (const [name, st] of [['Fisher', 1], ['stretched 2:1', 2]]) {
    const rs = engine(mus.map((m) => fisher(m, 20 + 40 * rnd(), 50, st)));
    const ok = rs.filter((r) => r.kent);
    const c = cover(rs.map((r, i) => r.kent && inside(mus[i], r.kent.g1, r.kent.g2, r.kent.e2, r.kent.e3)));
    check(`Kent on ${name} samples: the 95% cone holds the true mean about 95% of the time`, c >= 0.92 && c <= 0.98, `${(c * 100).toFixed(1)}% of 400 (${ok.length} fitted)`);
    if (st === 2) {
      const ov = ok.map((r) => r.kent.beta / r.kent.kappa).reduce((a, b) => a + b, 0) / ok.length;
      check('... stretched: an oval (beta/kappa well above a Fisher\'s)', ov > 0.15, `mean beta/kappa ${ov.toFixed(3)}`);
    }
  }
}
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
