#!/usr/bin/env node
// The statistics engine (core/stats.c, integer only) set against bearing (ext/bearing, floating point, the library
// wuffle computes with): Fisher's mean, kappa and a95; the eigenvalues; Bingham's uniformity statistic. Three
// samples: Tocher's 200 planes (wuffle's sample), a tight synthetic cluster, five planes.
//   node tools/starstereo/test/stattest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { statistics } from '../../../ext/bearing/index.js';
import { TOCHER } from '../../wuffle/src/samples.js';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'stattest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'stattest.exe' : 'stattest');
const core = path.join(root, 'core');
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'stattest.c'),
  ...['fixmath.c', 'stereo.c', 'stats.c'].map((f) => path.join(core, f))], { stdio: 'inherit' });

const R = Math.PI / 180;
const pole = (dd, dip) => { const t = (dd + 180) * R, p = (90 - dip) * R; return [Math.sin(t) * Math.cos(p), Math.cos(t) * Math.cos(p), -Math.sin(p)]; };
const toLine = (v) => { let [e, n, u] = v; if (u > 0) { e = -e; n = -n; u = -u; } return [((Math.atan2(e, n) / R) + 360) % 360, Math.asin(-u) / R]; };

let seed = 7;
const rnd = () => ((seed = (seed * 1103515245 + 12345) % 2147483648) / 2147483648);
const samples = {
  tocher: TOCHER.split('\n').filter((l) => /^\d/.test(l)).map((l) => l.split(',').slice(0, 2).map(Number)),
  cluster: Array.from({ length: 60 }, () => [(130 + (rnd() - 0.5) * 24 + 360) % 360, Math.min(89.5, 55 + (rnd() - 0.5) * 18)]),
  five: [[40, 30], [52, 35], [47, 28], [35, 33], [44, 40]],
  // uniform on the sphere (dip from arccos of a uniform number): Bingham's p anywhere -- the test's middle, not its tail
  uniform40: Array.from({ length: 40 }, () => [rnd() * 360, Math.acos(rnd()) / R]),
  uniform300: Array.from({ length: 300 }, () => [rnd() * 360, Math.acos(rnd()) / R]),
  // a weak preference: half of them loosely about one pole -- p near the 5% line
  weak: Array.from({ length: 60 }, (_, i) => i % 2 ? [(200 + (rnd() - 0.5) * 120 + 360) % 360, Math.min(89.5, 40 + (rnd() - 0.5) * 70)] : [rnd() * 360, Math.acos(rnd()) / R]),
};

let fails = 0;
const close = (what, a, b, tol) => {
  const ok = Math.abs(a - b) <= tol;
  console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}: engine ${a.toFixed(4)}  bearing ${b.toFixed(4)}  (within ${tol})`);
  if (!ok) fails++;
};
for (const [name, att] of Object.entries(samples)) {
  const file = path.join(work, name + '.txt');
  fs.writeFileSync(file, att.map(([a, b]) => `${a.toFixed(2)} ${b.toFixed(2)}`).join('\n') + '\n');
  const got = JSON.parse(execFileSync(exe, [file], { encoding: 'utf8' }));
  const dc = att.map(([a, b]) => pole(Math.round(a * 100) / 100, Math.round(b * 100) / 100));
  const fs_ = statistics.fisherStats(dc, { axial: true });
  const ut = statistics.uniformityTest(dc), ev = ut.eigenvalues;
  const [mt, mp] = toLine(fs_.mean);
  const dAng = Math.acos(Math.min(1, Math.abs(Math.sin(mt * R) * Math.cos(mp * R) * Math.sin(got.meanTrend * R) * Math.cos(got.meanPlunge * R)
    + Math.cos(mt * R) * Math.cos(mp * R) * Math.cos(got.meanTrend * R) * Math.cos(got.meanPlunge * R) + Math.sin(mp * R) * Math.sin(got.meanPlunge * R)))) / R;
  console.log(`-- ${name} (${att.length})`);
  close('mean direction, degrees apart', dAng, 0, 0.02);
  close('R bar', got.rbar, fs_.Rbar, 2e-6);
  close('kappa (relative)', got.kappa / fs_.kappa, 1, 2e-4);
  close('a95', got.a95, fs_.alpha95, 0.002);
  close('t63 (cos = 1 + ln 0.37 / kappa)', got.t63, fs_.kappa > 0.5 ? Math.acos(1 + Math.log(0.37) / fs_.kappa) / R : 180, 0.01);
  close('S1', got.l1, ev[0], 1e-5); close('S2', got.l2, ev[1], 1e-5); close('S3', got.l3, ev[2], 1e-5);
  close('Bingham statistic (relative)', got.bingham / ut.statistic, 1, 2e-3);
  close('Bingham p (chi-square, 5 degrees; bearing\'s survival function)', got.p, ut.p, 3e-4);
  close('... its level from p: 1 below 0.01, 5 below 0.05', got.level, ut.p < 0.01 ? 1 : ut.p < 0.05 ? 5 : 0, 0);
  close('Vollmer P', got.P, ev[0] - ev[1], 2e-4); close('G', got.G, 2 * (ev[1] - ev[2]), 2e-4); close('R', got.R, 3 * ev[2], 2e-4);
  close('Woodcock C', got.C, Math.log(ev[0] / ev[2]), 2e-3);
  close('Lisle I = 7.5 sum (S - 1/3)^2', got.I, 7.5 * ev.reduce((a, l) => a + (l - 1 / 3) ** 2, 0), 5e-4);   // (dI/dS = 15(S - 1/3): the S tolerance, times ~9)
  console.log(`      t63 ${got.t63.toFixed(2)}, bootstrap cone ${got.boot.toFixed(2)} (a95 ${got.a95.toFixed(2)}), uniformity rejected at ${got.level || 'neither'}%`);
}
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
