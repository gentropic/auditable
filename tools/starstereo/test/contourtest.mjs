#!/usr/bin/env node
// The exponential contours (core/stereo.c st_counts_row_exp, core/stats.c stat_kernel_kappa, core/net.c's thresholds)
// against floating point written here: modified Kamb (Vollmer 1995) -- every node's sum of exp(f(|cos|-1)), f = 2(1 +
// n/9), and its sigma levels; the kernel density -- kappa by likelihood cross-validation (Diggle & Fisher 1985: the
// one StarStereo chose must score as well as the best the float search finds), the sums, the levels in multiples of
// uniform -- and those multiples against bearing's own Fisher density field at the same directions.
//   node tools/starstereo/test/contourtest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { writeData } from '../docs/manual/data.mjs';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'contourtest');
fs.rmSync(work, { recursive: true, force: true });
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'contourtest.exe' : 'contourtest');
const core = path.join(root, 'core');
const srcs = fs.readdirSync(core).filter((f) => f.endsWith('.c') && f !== 'cmdline.c' && f !== 'command.c').map((f) => path.join(core, f));
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'contourtest.c'), ...srcs], { stdio: 'inherit' });
writeData(work);
const bearing = await import(pathToFileURL(path.join(root, '..', '..', 'ext', 'bearing', 'index.js')).href);

let fails = 0, n0 = 0;
const check = (what, ok, detail) => { n0++; console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}${!ok && detail ? '\n        | ' + detail : ''}`); if (!ok) fails++; };
const run = (file, method, proj = 0, grid = 0) => {
  const lines = execFileSync(exe, [file, String(method), String(proj), String(grid)], { cwd: work, encoding: 'utf8' }).trim().split(/\r?\n/);
  const [n, kappa] = lines[0].split(' ').map(Number), thr = lines[1].trim().split(/\s+/).map(Number);
  const nodes = [], data = [];
  for (const l of lines.slice(2)) {
    const p = l.split(' ');
    if (p[0] === 'd') data.push(p.slice(1).map(Number)); else nodes.push({ dir: p.slice(2, 5).map(Number), v: Number(p[5]) });   // ('L k ...' as 'i j ...': the same columns)
  }
  return { n, kappa, thr, nodes, data };
};
const absdot = (a, b) => Math.abs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2]);
const sumExp = (node, data, f) => data.reduce((s, d) => s + Math.exp(-f * (1 - absdot(node, d))), 0);
const worst = (r, f) => { let w = 0, at = null; for (const nd of r.nodes) { const e = sumExp(nd.dir, r.data, f), d = Math.abs(nd.v - e) / (0.02 + 1e-3 * e); if (d > w) { w = d; at = `${nd.v} vs ${e.toFixed(4)}`; } } return [w, at]; };

{ // a season's worth, past the cross-validation's 400: three Fisher sets (mulberry32), 1500 joints
  let seed = 77;
  const rnd = () => { seed |= 0; seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
  const rows = ['dipdir,dip'];
  for (const [dd, dip, spread, m] of [[130, 70, 8, 700], [220, 60, 12, 500], [10, 15, 6, 300]])
    for (let i = 0; i < m; i++) rows.push(`${((dd + (rnd() - 0.5) * 2 * spread + 360) % 360).toFixed(0)},${Math.min(90, Math.max(0, dip + (rnd() - 0.5) * 2 * spread)).toFixed(0)}`);
  fs.writeFileSync(path.join(work, 'SEASON.CSV'), rows.join('\r\n') + '\r\n');
}
for (const file of ['JOINTS.CSV', 'FOLD.CSV', 'FAULTS.CSV', 'SEASON.CSV']) {
  // modified Kamb
  const m = run(file, 4), f = 2 * (1 + m.n / 9);
  const [w4, at4] = worst(m, f);
  check(`${file}, modified Kamb: every node's sum (${m.nodes.length} nodes), within 1/50 + 0.1%`, w4 <= 1, at4);
  const sd = 3 * m.n / (2 * (m.n + 9));
  check(`${file}, modified Kamb: the levels at 2 4 6 8 sigma, (L + 3) x 3n / (2 (n + 9))`, [2, 4, 6, 8].every((L, k) => Math.abs(m.thr[k] - (L + 3) * sd) < 1e-3), m.thr.join(' '));
  // ... and its sd as Vollmer has it: sqrt(n (f/2 - 1)) / f
  check(`${file}, modified Kamb: that sd is Vollmer's sqrt(n (f/2 - 1)) / f`, Math.abs(sd - Math.sqrt(m.n * (f / 2 - 1)) / f) < 1e-9);

  // kernel density: kappa by cross-validation
  const k5 = run(file, 5), n = k5.n, mm = Math.min(n, 400);
  const sub = Array.from({ length: mm }, (_, a) => k5.data[Math.floor(a * n / mm)]);
  const score = (kap) => {
    let L = 0;
    for (let a = 0; a < mm; a++) { let s = 0; for (let b = 0; b < mm; b++) if (b !== a) s += Math.exp(-kap * (1 - absdot(sub[a], sub[b]))); L += Math.log2(Math.max(s, 2 ** -16)); }
    return L + mm * Math.log2(kap / (1 - Math.exp(-kap)));
  };
  let best = 2, bestL = -Infinity;
  for (let kap = 2; kap <= 5000; kap *= 1.5) { const L = score(kap); if (L > bestL) { best = kap; bestL = L; } }
  for (let kap = best / 1.5; kap <= best * 1.5; kap *= 1.1) { const L = score(kap); if (L > bestL) { best = kap; bestL = L; } }
  const KMAX = 1 / (1 - Math.cos(3 * Math.PI / 180));    // (never sharper than 3 degrees)
  const want = Math.min(KMAX, n > mm ? best * Math.cbrt(n / mm) : best);
  if (want < KMAX) {
    const kapC = n > mm ? k5.kappa / Math.cbrt(n / mm) : k5.kappa;
    check(`${file}, kernel: StarStereo's kappa ${k5.kappa.toFixed(1)} scores as the best (float: ${want.toFixed(1)}), within 0.05 of log2 likelihood`,
      score(kapC) >= bestL - 0.05, `${score(kapC)} vs ${bestL}`);
  } else check(`${file}, kernel: past 3 degrees (the float search's ${(n > mm ? best * Math.cbrt(n / mm) : best).toFixed(0)}), kappa held at 730`, Math.abs(k5.kappa - KMAX) < 0.01, String(k5.kappa));
  const [w5, at5] = worst(k5, k5.kappa);
  check(`${file}, kernel: every node's sum at that kappa`, w5 <= 1, at5);
  check(`${file}, kernel: the levels at 1 2 4 8 times uniform, L n / kappa`, [1, 2, 4, 8].every((L, k) => Math.abs(k5.thr[k] - L * n / k5.kappa) / (L * n / k5.kappa) < 2e-3), k5.thr.join(' '));
  // ... and in multiples of uniform, as bearing's own Fisher density field gives them (its grid, its interpolation)
  const dcos = k5.data.map(([e, nn, u]) => [e, nn, u]);
  const sigma = Math.acos(1 - 1 / k5.kappa) * 180 / Math.PI;
  const field = bearing.densityField(dcos, { method: 'fisher', sigma, step: 0.5 });
  let bad = 0, worstB = '';
  for (const nd of k5.nodes) {
    const mud = k5.kappa * nd.v / n, b = field.at(nd.dir);
    if (mud > 0.5 && Math.abs(mud - b) / b > 0.05) { bad++; if (!worstB) worstB = `${mud.toFixed(3)} vs bearing ${b.toFixed(3)}`; }
  }
  check(`${file}, kernel: kappa S / n is bearing's Fisher density (multiples of uniform), within 5% wherever above 0.5`, bad === 0, `${bad} nodes; e.g. ${worstB}`);
}

// on the sphere (core/lattice.c): the same sums at the lattice's own nodes -- every one, rim included -- and the same
// counts whichever projection: counted once, the projection only moves the points
for (const file of ['JOINTS.CSV', 'SEASON.CSV']) {
  const m = run(file, 4, 0, 3000), f = 2 * (1 + m.n / 9);
  const [w4, at4] = worst(m, f);
  check(`${file}, on the lattice (3000 + its rim, ${m.nodes.length} nodes), modified Kamb: every node's sum within 1/50 + 0.1%`, m.nodes.length > 3000 && w4 <= 1, at4);
  const k5 = run(file, 5, 0, 3000), [w5, at5] = worst(k5, k5.kappa);
  check(`${file}, on the lattice, kernel: every node's sum at its kappa`, w5 <= 1, at5);
  const w = run(file, 4, 1, 3000);
  check(`${file}, on the lattice: Wulff's counts are Schmidt's, node for node`, w.nodes.length === m.nodes.length && w.nodes.every((nd, i) => nd.v === m.nodes[i].v));
  const rim = m.nodes.filter((nd) => Math.abs(nd.dir[2]) < 1e-6).length;
  check(`${file}, on the lattice: a ring of nodes on the rim (${rim})`, rim >= 150);
}
console.log(fails ? `${fails} of ${n0} FAILED` : `all ${n0} passed`);
process.exit(fails ? 1 : 0);
