#!/usr/bin/env node
// The density bins (core/stereo.c) against the plain loop: built natively, run on generated planes -- three
// sets of different spreads, a girdle, a scatter; 30 000 plain and weighted, and 160 000, past where modified Kamb's f
// fits Q16.16 -- for every density method on both nets; every
// grid node must be the same number both ways (test/bintest.c says which differ). Also the times, for the record.
//   node tools/starstereo/test/bintest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), core = path.join(here, '..', 'core');
const work = path.join(here, '..', 'build', 'bintest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'bintest.exe' : 'bintest');
const srcs = fs.readdirSync(core).filter((f) => f.endsWith('.c') && f !== 'cmdline.c' && f !== 'command.c').map((f) => path.join(core, f));
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'bintest.c'), ...srcs], { stdio: 'inherit' });

// the planes: a fixed generator (so the file is the same every time), Box-Muller for the spreads
let seed = 1993;
const rnd = () => ((seed = (seed * 1103515245 + 12345) >>> 0) / 4294967296);
const gauss = () => Math.sqrt(-2 * Math.log(1 - rnd())) * Math.cos(2 * Math.PI * rnd());
const rad = Math.PI / 180;
const pole = (dd, dip) => { const t = ((dd + 180) % 360) * rad, p = (90 - dip) * rad; return [Math.cos(p) * Math.sin(t), Math.cos(p) * Math.cos(t), -Math.sin(p)]; };
const sets = [[[130, 69], 12], [[218, 60], 18], [[13, 17], 9]];
const lines = ['dipdir,dip'];
for (let i = 0; i < 160000; i++) {
  const k = rnd();
  let x;
  if (k < 0.75) { const [[dd, dip], s] = sets[i % 3]; x = pole(dd, dip).map((c) => c + gauss() * s * rad); }
  else if (k < 0.85) { const a = rnd() * 2 * Math.PI; x = [Math.cos(a), Math.sin(a), gauss() * 0.1]; }
  else x = [gauss(), gauss(), gauss()];
  const m = Math.hypot(...x) || 1;
  let [e, n, u] = x.map((c) => c / m);
  if (u > 0) { e = -e; n = -n; u = -u; }
  const pl = Math.asin(-u) / rad, tr = ((Math.atan2(e, n) / rad) % 360 + 360) % 360;
  lines.push(`${((tr + 180) % 360).toFixed(1)},${(90 - pl).toFixed(1)}`);
}
const csv = path.join(work, 'BIG.CSV'), small = path.join(work, 'SMALL.CSV');
fs.writeFileSync(csv, lines.join('\n') + '\n');
fs.writeFileSync(small, lines.slice(0, 30001).join('\n') + '\n');   // (30 000: modified Kamb's usual f)

let fails = 0;
for (const [file, weighted] of [[small, '0'], [small, '1'], [csv, '0']]) {
  try { process.stdout.write(execFileSync(exe, [file, weighted], { encoding: 'utf8' })); }
  catch (e) { process.stdout.write(e.stdout || ''); fails++; }
}
console.log(fails ? 'bintest: the bins and the plain loop DIFFER' : 'bintest: the bins give the plain loop\'s counts, node for node');
process.exit(fails ? 1 : 0);
