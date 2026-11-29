#!/usr/bin/env node
// Uncertainty by Monte Carlo (core/unc.c), checked against what the statistics say it must be:
//   the normal deviates (Box-Muller in fixed point): mean 0, sd 1, 95% within 1.96, the tails' weight
//   no error: nothing moves; the same seed: the same answer
//   a cluster of n poles, each moved by a circular normal error of sigma: the mean's 95% cone is sigma/sqrt(n) times
//   sqrt(-2 ln 0.05) = 2.448 (a 2-D normal's 95% radius) -- the az error scaled by sin(dip), as a pole moves
//   the error columns read row by row (a dip error of 0 in a column: only the azimuth's moves them)
//   the kinematic percentages' ranges hold the measured ones
//   node tools/starstereo/test/unctest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'unctest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'unctest.exe' : 'unctest');
const core = path.join(root, 'core');
const srcs = fs.readdirSync(core).filter((f) => f.endsWith('.c') && f !== 'cmdline.c' && f !== 'command.c').map((f) => path.join(core, f));
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'unctest.c'), ...srcs], { stdio: 'inherit' });

let fails = 0;
const check = (what, ok, detail) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}${detail ? ': ' + detail : ''}`); if (!ok) fails++; };
const run = (args) => {
  const o = execFileSync(exe, args.map(String), { encoding: 'utf8' }).trim();
  if (/refused|failed/.test(o)) return { refused: o };
  const v = o.split(' ').map(Number);
  const k = ['n', 'draws', 'caz', 'cdip', 'cMean', 'cE1', 'cE3', 'a95', 'a95lo', 'a95hi', 'k0', 'klo', 'khi', 'kin', 'kp0', 'kt0', 'kplo', 'ktlo', 'kphi', 'kthi'];
  return Object.fromEntries(k.map((x, i) => [x, v[i]]));
};

// ---- the deviates ----
{
  const g = execFileSync(exe, ['n', 40000], { encoding: 'utf8', maxBuffer: 1 << 24 }).trim().split(/\r?\n/).map(Number);
  const N = g.length, mean = g.reduce((s, x) => s + x, 0) / N, sd = Math.sqrt(g.reduce((s, x) => s + (x - mean) ** 2, 0) / (N - 1));
  const in196 = g.filter((x) => Math.abs(x) < 1.96).length / N, in3 = g.filter((x) => Math.abs(x) > 3).length / N;
  check('normal deviates: mean 0, sd 1', Math.abs(mean) < 0.02 && Math.abs(sd - 1) < 0.015, `mean ${mean.toFixed(4)}, sd ${sd.toFixed(4)} (${N})`);
  check('... 95% within 1.96, 0.27% past 3 (the tails there, not clipped)', Math.abs(in196 - 0.95) < 0.006 && in3 > 0.0015 && in3 < 0.004, `${(100 * in196).toFixed(2)}%, ${(100 * in3).toFixed(3)}%`);
}

// ---- a cluster: n poles of planes dipping 30 to 090, compass +/-4 (x sin 30 = 2 deg at the pole), dip +/-2 ----
const R = Math.PI / 180;
let seed = 17;
const rnd = () => { seed |= 0; seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
for (const n of [25, 100]) {
  const file = path.join(work, `c${n}.csv`);
  fs.writeFileSync(file, 'dip dir,dip\r\n' + Array.from({ length: n }, () => `${(90 + (rnd() - 0.5) * 20).toFixed(1)},${(30 + (rnd() - 0.5) * 10).toFixed(1)}`).join('\r\n') + '\r\n');
  const a = run([file, 4, 2, 500]);
  const want = (2 / Math.sqrt(n)) * Math.sqrt(-2 * Math.log(0.05));
  check(`a cluster of ${n}: the mean's 95% cone as the readings' error says (${want.toFixed(3)} deg)`, !a.refused && Math.abs(a.cMean - want) / want < 0.12, a.refused || `${a.cMean} deg`);
  check(`... the same seed, the same answer`, JSON.stringify(run([file, 4, 2, 500])) === JSON.stringify(a));
  if (n === 25) {
    const z = run([file, 0, 0, 50]);
    check('no error: nothing moves (every cone 0, every range the measured)', z.cMean === 0 && z.cE1 === 0 && z.cE3 === 0 && z.a95lo === z.a95 && z.a95hi === z.a95 && z.klo === z.k0 && z.khi === z.k0, JSON.stringify(z));
    // (alpha95 and K are spreads: the readings' error added a second time widens them, so the draws sit HIGH -- real,
    // and why the report gives measured +/- half the draws' width, not their range as an interval)
    check('... alpha95 and K: the draws widen (error added twice), and spread', a.a95lo > a.a95 - 0.01 && a.a95hi > a.a95lo && a.khi > a.klo, JSON.stringify(a));
  }
}

// ---- the error columns: a dip error of 0 and an azimuth error of 4 on every row, the defaults large ----
{
  const n = 25, file = path.join(work, 'cols.csv');
  fs.writeFileSync(file, 'dip dir,dip,azimuth error,dip error\r\n' + Array.from({ length: n }, () => `${(90 + (rnd() - 0.5) * 20).toFixed(1)},${(30 + (rnd() - 0.5) * 10).toFixed(1)},4,0`).join('\r\n') + '\r\n');
  const a = run([file, 20, 20, 500]);
  // only the azimuth moves a pole: 4 x sin 30 = 2 deg, along one direction -- a 1-D normal's 95% is 1.96 sigma
  const want = (2 / Math.sqrt(n)) * 1.96;
  check('error columns read per row (azimuth 4, dip 0; the defaults of 20 unused)', a.caz === 0 && a.cdip === 1 && Math.abs(a.cMean - want) / want < 0.15, `cols ${a.caz} ${a.cdip}, cone ${a.cMean} vs ${want.toFixed(3)}`);
}

// ---- the kinematic percentages ----
{
  const file = path.join(work, 'kin.csv');
  fs.writeFileSync(file, 'dip dir,dip\r\n' + Array.from({ length: 120 }, () => `${(rnd() * 360).toFixed(1)},${(Math.acos(rnd()) / R).toFixed(1)}`).join('\r\n') + '\r\n');
  const a = run([file, 3, 3, 300, 'kin', '135/60']);
  check('kinematic: the planar and toppling percentages\' ranges hold the measured ones', a.kin === 1 && a.kplo <= a.kp0 && a.kphi >= a.kp0 && a.ktlo <= a.kt0 && a.kthi >= a.kt0 && a.kphi > a.kplo,
    `planar ${a.kp0} (${a.kplo}..${a.kphi}), toppling ${a.kt0} (${a.ktlo}..${a.kthi})`);
}

// ---- refusals ----
{
  const file = path.join(work, 'c25.csv');
  check('draws out of range: refused', /refused: the draws/.test(execFileSync(exe, [file, 2, 2, 1], { encoding: 'utf8' })));
  check('an error past 45: refused', /refused: the errors/.test(execFileSync(exe, [file, 50, 2, 100], { encoding: 'utf8' })));
}

console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
