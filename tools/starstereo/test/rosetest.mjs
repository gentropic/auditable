#!/usr/bin/env node
// Roses and histograms (core/rose.c) against a floating-point oracle written here: the bins (counted, bidirectional,
// weighted), the circular mean and resultant (doubled angles for axial data), Rayleigh's Z and p (Zar 1999, 27.4), the
// kernel-smoothed rose, the histograms of dip, plunge and rake. Also the refusals.
//   node tools/starstereo/test/rosetest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'rosetest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'rosetest.exe' : 'rosetest');
const core = path.join(root, 'core');
const srcs = fs.readdirSync(core).filter((f) => f.endsWith('.c') && f !== 'cmdline.c' && f !== 'command.c').map((f) => path.join(core, f));
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'rosetest.c'), ...srcs], { stdio: 'inherit' });
const { makeFaults, toCsv } = await import(pathToFileURL(path.join(here, 'faultgen.mjs')).href);

let fails = 0;
const check = (what, ok, detail) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}${detail ? ': ' + detail : ''}`); if (!ok) fails++; };
const R = Math.PI / 180, D = 180 / Math.PI;
let seed = 4242;
const rnd = () => { seed |= 0; seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
const norm360 = (a) => ((a % 360) + 360) % 360;
const run = (file, args) => {
  const o = execFileSync(exe, [file, ...args.map(String)], { encoding: 'utf8' }).trim().split(/\r?\n/);
  if (o[0].startsWith('refused')) return { refused: o[0] };
  const [n, total, nb, top, mean, rbar, z, p, hmean] = o[0].split(' ').map(Number);
  return { n, total, nb, top, mean, rbar, z, p, hmean, bins: o[1].trim().split(' ').map(Number), smooth: o[2] === '-' ? null : o[2].trim().split(' ').map(Number) };
};
// Zar 1999, 27.4
const rayleighP = (Z, n) => Math.min(1, Math.max(0, Math.exp(-Z) * (1 + (2 * Z - Z * Z) / (4 * n) - (24 * Z - 132 * Z * Z + 76 * Z ** 3 - 9 * Z ** 4) / (288 * n * n))));

// the oracle's rose
function oracle(items, { bidir, width, offset, kernel }) {
  const mw = items.reduce((s, x) => s + x.w, 0) / items.length;
  const nb = 360 / width, bins = new Array(nb).fill(0);
  let C = 0, S = 0, total = 0;
  const smooth = new Array(360).fill(0);
  for (const { a, w } of items) {
    const q = w / mw;
    total += q;
    bins[Math.min(nb - 1, Math.floor(norm360(a - offset) / width))] += q;
    if (bidir) bins[Math.min(nb - 1, Math.floor(norm360(a + 180 - offset) / width))] += q;
    const t = (bidir ? 2 * a : a) * R;
    C += q * Math.cos(t); S += q * Math.sin(t);
    if (kernel) for (const th of bidir ? [a, norm360(a + 180)] : [a])
      for (let d = 0; d < 360; d++) { const dl = Math.abs(norm360(d - th + 180) - 180); if (dl < kernel) smooth[d] += w * (1 - (dl / kernel) ** 2); }
  }
  const n = items.length, cb = C / n, sb = S / n, rbar = Math.hypot(cb, sb);
  let mean = norm360(Math.atan2(sb, cb) * D);
  if (bidir) mean /= 2;
  const z = n * rbar * rbar;
  return { n, total, nb, bins, mean, rbar, z, p: rayleighP(z, n), smooth };
}
const close = (a, b, tol) => Math.abs(a - b) <= tol;
const angd = (a, b, per = 360) => Math.abs(((a - b) % per + per * 1.5) % per - per / 2);

// ---- data: planes in two clusters plus scatter, lines, a weight column ----
const rows = [];
for (let i = 0; i < 160; i++) {
  const g = rnd();
  const dd = g < 0.45 ? 40 + (rnd() - 0.5) * 30 : g < 0.8 ? 130 + (rnd() - 0.5) * 24 : rnd() * 360;
  rows.push(['plane', norm360(dd).toFixed(1), (20 + rnd() * 65).toFixed(1), (0.5 + rnd() * 2.5).toFixed(1)]);
}
for (let i = 0; i < 70; i++) rows.push(['line', norm360(300 + (rnd() - 0.5) * 50).toFixed(1), (rnd() * 60).toFixed(1), (0.5 + rnd() * 2.5).toFixed(1)]);
rows.push(['plane', '77.0', '45.0', '']);                    // an empty weight: 1
const file = path.join(work, 'mixed.csv');
fs.writeFileSync(file, 'type,dip_dir_or_trend,dip_or_plunge,w\r\n' + rows.map((r) => r.join(',')).join('\r\n') + '\r\n');
const planes = rows.filter((r) => r[0] === 'plane'), lines = rows.filter((r) => r[0] === 'line');
const wOf = (r, weighted) => (weighted ? (r[3] === '' ? 1 : +r[3]) : 1);

const cases = [
  ['strike, bidirectional, 10 deg', 0, { bidir: 1, width: 10, offset: 0, kernel: 0, weighted: 0 }, planes.map((r) => ({ a: norm360(+r[1] - 90) }))],
  ['dip direction, 15 deg from 5, smoothed (h 20)', 1, { bidir: 0, width: 15, offset: 5, kernel: 20, weighted: 0 }, planes.map((r) => ({ a: +r[1] }))],
  ['trend of the lines, 10 deg, weighted, smoothed', 2, { bidir: 0, width: 10, offset: 0, kernel: 15, weighted: 1 }, lines.map((r) => ({ a: +r[1], r }))],
  ['strike, weighted, bidirectional, 30 deg', 0, { bidir: 1, width: 30, offset: 0, kernel: 0, weighted: 1 }, planes.map((r) => ({ a: norm360(+r[1] - 90), r }))],
];
for (const [what, kind, sp, its] of cases) {
  const items = its.map((x, i) => ({ a: x.a, w: wOf(x.r || (kind === 2 ? lines[i] : planes[i]), sp.weighted) }));
  const o = oracle(items, sp);
  const g = run(file, [0, kind, sp.bidir, 0, sp.weighted, sp.width, sp.offset, sp.kernel, 'w']);
  if (g.refused) { check(what, false, g.refused); continue; }
  const binsOk = g.bins.every((b, i) => close(b, o.bins[i], 1e-3));
  check(`rose (${what}): the bins`, g.n === o.n && g.nb === o.nb && binsOk && close(g.total, o.total, 1e-3), `n ${g.n}/${o.n}, bins ${binsOk ? 'same' : g.bins.join(' ') + ' vs ' + o.bins.map((b) => b.toFixed(3)).join(' ')}`);
  check(`rose (${what}): mean, resultant, Rayleigh`, angd(g.mean, o.mean, sp.bidir ? 180 : 360) < 0.02 && close(g.rbar, o.rbar, 2e-5) && close(g.z, o.z, 2e-3) && close(g.p, o.p, 2e-4),
    `mean ${g.mean} vs ${o.mean.toFixed(4)}, rbar ${g.rbar} vs ${o.rbar.toFixed(6)}, Z ${g.z} vs ${o.z.toFixed(4)}, p ${g.p} vs ${o.p.toFixed(5)}`);
  if (sp.kernel) {
    const top = Math.max(...o.smooth), worst = Math.max(...g.smooth.map((v, i) => Math.abs(v - o.smooth[i])));
    check(`rose (${what}): the smoothed curve, every degree`, worst < top * 2e-4, `worst ${worst.toFixed(5)} of ${top.toFixed(3)}`);
  }
}

// Rayleigh: a uniform sample is uniform, a cluster isn't; p by the formula where it applies
{
  const u = []; for (let i = 0; i < 300; i++) u.push(['line', (rnd() * 360).toFixed(1), '10']);
  const f2 = path.join(work, 'uniform.csv');
  fs.writeFileSync(f2, 'type,dip_dir_or_trend,dip_or_plunge\r\n' + u.map((r) => r.join(',')).join('\r\n') + '\r\n');
  const g = run(f2, [0, 2, 0, 0, 0, 10, 0, 0]);
  const o = oracle(u.map((r) => ({ a: +r[1], w: 1 })), { bidir: 0, width: 10, offset: 0, kernel: 0 });
  check('Rayleigh: 300 trends drawn uniformly -- not rejected (p above 0.05), as the oracle', g.p > 0.05 && close(g.p, o.p, 2e-4), `p ${g.p} vs ${o.p.toFixed(5)}`);
  const g2 = run(file, [0, 2, 0, 0, 0, 10, 0, 0]);
  check('Rayleigh: the lines clustered about 300 -- rejected (p below 0.001)', g2.p < 0.001, `p ${g2.p}`);
}

// histograms: dip of the planes, plunge of the lines, rake of faults
{
  const g = run(file, [1, 0, 0, 0, 0, 10, 0, 0]);
  const hb = new Array(9).fill(0); let hs = 0;
  planes.forEach((r) => { hb[Math.min(8, Math.floor(+r[2] / 10))]++; hs += +r[2]; });
  check('histogram of dip: 9 bins of 10, the mean', g.nb === 9 && g.bins.every((b, i) => b === hb[i]) && close(g.hmean, hs / planes.length, 2e-3), `${g.bins.join(' ')} vs ${hb.join(' ')}; mean ${g.hmean} vs ${(hs / planes.length).toFixed(3)}`);
  const g2 = run(file, [1, 1, 0, 0, 0, 15, 0, 0]);
  const pb = new Array(6).fill(0); lines.forEach((r) => { pb[Math.min(5, Math.floor(+r[2] / 15))]++; });
  check('histogram of plunge: 6 bins of 15', g2.nb === 6 && g2.bins.every((b, i) => b === pb[i]), `${g2.bins.join(' ')} vs ${pb.join(' ')}`);
  const F = makeFaults({ s1: [20, 5], s3: [290, 10], phi: 0.4, n: 80, err: 0, seed: 9 }).rows;
  const ff = path.join(work, 'faults.csv'); fs.writeFileSync(ff, toCsv(F));
  // the rake, the oracle's way: the slip line's angle from the strike (right-hand rule), in the plane, 0..180
  const rk = F.map((f) => {
    const dd = f.dd * R, dip = f.dip * R, s = [Math.sin(dd - Math.PI / 2), Math.cos(dd - Math.PI / 2), 0];
    const l = [Math.sin(f.tr * R) * Math.cos(f.pl * R), Math.cos(f.tr * R) * Math.cos(f.pl * R), -Math.sin(f.pl * R)];
    const c = Math.abs(s[0] * l[0] + s[1] * l[1] + s[2] * l[2]) > 1 ? 1 : (s[0] * l[0] + s[1] * l[1] + s[2] * l[2]);
    let a = Math.acos(Math.max(-1, Math.min(1, c))) * D;
    return a;
  });
  const g3 = run(ff, [1, 2, 0, 0, 0, 30, 0, 0]);
  const rb = new Array(6).fill(0); rk.forEach((a) => { rb[Math.min(5, Math.floor(a / 30))]++; });
  const near = rk.filter((a) => Math.abs(a / 30 - Math.round(a / 30)) < 0.01).length;
  check('histogram of rake (faults): 6 bins of 30 over 0..180', g3.nb === 6 && g3.n === 80 && g3.bins.reduce((s, b, i) => s + Math.abs(b - rb[i]), 0) <= 2 * near, `${g3.bins.join(' ')} vs ${rb.join(' ')}`);
}

// refusals
{
  check('a bin width not dividing 360: refused', /refused: the bins: a whole number of degrees dividing 360/.test(execFileSync(exe, [file, 0, 0, 0, 0, 0, 7, 0, 0].map(String), { encoding: 'utf8' })));
  const pf = path.join(work, 'planes.csv'); fs.writeFileSync(pf, 'dip dir,dip\r\n10,20\r\n30,40\r\n');
  check('a rose of trends with no lines: refused', /refused: no lines/.test(execFileSync(exe, [pf, 0, 2, 0, 0, 0, 10, 0, 0].map(String), { encoding: 'utf8' })));
  check('a rake histogram with no faults: refused', /refused: no faults here/.test(execFileSync(exe, [pf, 1, 2, 0, 0, 0, 10, 0, 0].map(String), { encoding: 'utf8' })));
}

console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
