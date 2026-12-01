#!/usr/bin/env node
// Kinematic slope analysis (core/kin.c) against an independent oracle written the textbook way: angles, apparent
// dips and lateral angles (Hoek & Bray; Wyllie & Mah), where kin.c works with dot products only. Two parts:
//   zones   random directions in every mode, the zone from both (directions within 0.02 deg of a boundary are
//           left out: fixed point and floating point may round them either way)
//   data    random datasets: the counts and each row's "kinematic" cell, the near-boundary rows excused
//   node tools/starstereo/test/kintest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'kintest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'kintest.exe' : 'kintest');
const core = path.join(root, 'core');
const srcs = fs.readdirSync(core).filter((f) => f.endsWith('.c') && f !== 'cmdline.c' && f !== 'command.c').map((f) => path.join(core, f));
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'kintest.c'), ...srcs], { stdio: 'inherit' });

let fails = 0;
const check = (what, ok, detail) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}${detail ? ': ' + detail : ''}`); if (!ok) fails++; };
const R = Math.PI / 180, D = 180 / Math.PI;
let seed = 20261130;
const rnd = () => { seed |= 0; seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
const adiff = (a, b) => Math.abs((((a - b) % 360) + 540) % 360 - 180);            // 0..180
const appDip = (dip, rel) => Math.atan(Math.tan(dip * R) * Math.cos(rel * R)) * D;   // a plane's apparent dip, rel degrees off its dip direction
const EPS = 0.02;

// The oracle: zone and a "margin" -- how close the direction came to any boundary that decided it (degrees).
// Planar and toppling take the POLE as trend/plunge; wedge the LINE.
function zone(mode, tr, pl, K) {
  const { dd, dip, phi, lat, nolim } = K;
  let m = Infinity;
  const near = (x) => { m = Math.min(m, Math.abs(x)); };
  if (mode === 1) {                                         // planar: the pole's plane
    const pdd = (tr + 180) % 360, pdip = 90 - pl, rel = adiff(pdd, dd);
    if (pdip < 0.05) return { z: 0, m: 0 };
    near(rel - 90); if (rel >= 90) return { z: 0, m };
    const a = appDip(dip, rel); near(pdip - a); if (!(pdip < a)) return { z: 0, m };
    near(pdip - phi); if (!(pdip > phi)) return { z: 0, m };
    if (!nolim) { near(rel - lat); if (rel > lat) return { z: 0, m }; }
    return { z: 1, m };
  }
  if (mode === 3) {                                         // flexural toppling: the pole itself
    if (!(dip > phi)) return { z: 0, m: Infinity };
    const rel = adiff(tr, dd);
    if (pl > 89.95) return { z: 0, m: 0 };
    const tl = K.tlat || 30;                                // (toppling's own lateral limits, Goodman's 30: not planar's)
    near(rel - tl); if (rel > tl) return { z: 0, m };
    const a = appDip(dip - phi, rel); near(pl - a); return { z: pl < a ? 1 : 0, m };
  }
  const rel = adiff(tr, dd);                                // wedge: the line
  near(rel - 90); if (rel >= 90) return { z: 0, m };
  const a = appDip(dip, rel); near(pl - a); if (!(pl < a)) return { z: 0, m };
  near(pl - phi); if (pl > phi) return { z: 1, m };
  const b = appDip(phi, rel); near(pl - b); return { z: pl > b ? 2 : 0, m };
}
const args = (K) => [K.dd, K.dip, K.phi, K.lat, K.nolim ? 1 : 0, K.tlat || 30].map(String);

// ---- zones: every mode, many slopes, random directions ----
for (const K of [{ dd: 135, dip: 60, phi: 30, lat: 20, nolim: 0 }, { dd: 135, dip: 60, phi: 30, lat: 20, nolim: 1 }, { dd: 350, dip: 75, phi: 35, lat: 30, nolim: 0 },
  { dd: 10, dip: 45, phi: 25, lat: 20, nolim: 0 }, { dd: 270, dip: 85, phi: 40, lat: 15, nolim: 0 }, { dd: 200, dip: 30, phi: 35, lat: 20, nolim: 0 }]) {
  const q = [];
  for (let i = 0; i < 3000; i++) q.push([1 + (i % 3), +(rnd() * 360).toFixed(2), +(Math.asin(rnd()) * D).toFixed(2)]);
  const out = execFileSync(exe, ['-', ...args(K)], { input: q.map((x) => x.join(' ')).join('\n') + '\n', encoding: 'utf8' }).trim().split(/\r?\n/).map(Number);
  let bad = 0, skipped = 0, inz = [0, 0, 0, 0];
  const eg = [];
  q.forEach(([mode, tr, pl], i) => {
    const o = zone(mode, tr, pl, K);
    if (o.m < EPS) { skipped++; return; }
    if (o.z) inz[mode]++;
    if (o.z !== out[i]) { bad++; if (eg.length < 4) eg.push(`mode ${mode} ${tr}/${pl}: ${out[i]} vs ${o.z}`); }
  });
  const gentle = K.dip <= K.phi;                            // (a face gentler than phi: nothing can slide or topple)
  check(`zones (face ${K.dd}/${K.dip}, phi ${K.phi}, lat ${K.nolim ? 'none' : K.lat}): every mode as the oracle${gentle ? ' -- gentler than phi, so nothing' : ''}`,
    bad === 0 && (gentle ? inz[1] + inz[2] + inz[3] === 0 : inz[1] + inz[2] + inz[3] > 50), `${3000 - skipped} compared (${inz[1]} planar, ${inz[2]} wedge, ${inz[3]} toppling in a zone), ${bad} differ ${eg.join('; ')}`);
}

// ---- data: random datasets of planes, the whole analysis ----
for (const [K, n] of [[{ dd: 135, dip: 60, phi: 30, lat: 20, nolim: 0 }, 120], [{ dd: 45, dip: 70, phi: 32, lat: 25, nolim: 0 }, 300], [{ dd: 300, dip: 55, phi: 28, lat: 20, nolim: 1 }, 80]]) {
  const planes = [];
  for (let i = 0; i < n; i++) planes.push([+(rnd() * 360).toFixed(1), +(Math.acos(rnd()) * D).toFixed(1)]);
  const file = path.join(work, 'planes.csv');
  fs.writeFileSync(file, 'dip dir,dip\r\n' + planes.map((p) => p.join(',')).join('\r\n') + '\r\n');
  const out = execFileSync(exe, [file, ...args(K)], { encoding: 'utf8' }).trim().split(/\r?\n/);
  const [np, cp, ct, pairs, w1, w2] = out[0].split(' ').map(Number), cells = out.slice(1);
  // the oracle's own analysis
  const pole = ([dd, dip]) => [(dd + 180) % 360, 90 - dip];
  const vec = ([tr, pl]) => [Math.sin(tr * R) * Math.cos(pl * R), Math.cos(tr * R) * Math.cos(pl * R), -Math.sin(pl * R)];
  const flags = planes.map(() => ({ f: 0, unsure: false }));
  let P = 0, T = 0, W1 = 0, W2 = 0, PR = 0, unsureCount = 0;
  planes.forEach((p, i) => {
    const [tr, pl] = pole(p);
    const a = zone(1, tr, pl, K), b = zone(3, tr, pl, K);
    if (a.m < EPS || b.m < EPS) { flags[i].unsure = true; unsureCount++; }
    if (a.z) { P++; flags[i].f |= 1; }
    if (b.z) { T++; flags[i].f |= 2; }
  });
  for (let i = 0; i < n; i++) for (let j = i + 1; j < n; j++) {
    const a = vec(pole(planes[i])), b = vec(pole(planes[j]));
    let x = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
    const L = Math.hypot(...x); if (L < 1e-3) continue;
    x = x.map((v) => v / L); if (x[2] > 0) x = x.map((v) => -v);
    PR++;
    const tr = ((Math.atan2(x[0], x[1]) * D) + 360) % 360, pl = Math.asin(-x[2]) * D, o = zone(2, tr, pl, K);
    if (o.m < EPS) { flags[i].unsure = flags[j].unsure = true; }
    if (o.z === 1) { W1++; flags[i].f |= 4; flags[j].f |= 4; } else if (o.z === 2) { W2++; flags[i].f |= 8; flags[j].f |= 8; }
  }
  const word = (f) => [f & 1 ? 'planar' : '', f & 2 ? 'toppling' : '', f & 4 ? 'wedge' : f & 8 ? 'wedge2' : ''].filter(Boolean).join(' ') || '-';
  let rowBad = 0, sure = 0;
  const eg = [];
  flags.forEach((g, i) => { if (g.unsure) return; sure++; if (word(g.f) !== cells[i]) { rowBad++; if (eg.length < 3) eg.push(`row ${i + 1} ${planes[i].join('/')}: ${cells[i]} vs ${word(g.f)}`); } });
  const slack = unsureCount + 3;
  check(`data (${n} planes, face ${K.dd}/${K.dip}): counts as the oracle's`, np === n && pairs === PR && Math.abs(cp - P) <= slack && Math.abs(ct - T) <= slack && Math.abs(w1 - W1) <= 3 && Math.abs(w2 - W2) <= 3,
    `planes ${np}, pairs ${pairs}/${PR}, planar ${cp}/${P}, toppling ${ct}/${T}, wedge ${w1}/${W1}, secondary ${w2}/${W2}`);
  check(`data (${n} planes): each row's "kinematic" cell as the oracle's`, rowBad === 0 && sure > n * 0.6, `${sure} rows compared, ${rowBad} differ ${eg.join('; ')}`);
}

// ---- refusals ----
{
  const file = path.join(work, 'planes.csv');
  const many = [];
  for (let i = 0; i < 400; i++) many.push(`${(rnd() * 360).toFixed(1)},${(rnd() * 90).toFixed(1)}`);
  fs.writeFileSync(file, 'dip dir,dip\r\n' + many.join('\r\n') + '\r\n');
  const o = execFileSync(exe, [file, '135', '60', '30', '20', '0'], { encoding: 'utf8' });
  check('400 planes: refused, too many pairs, saying what to do', /refused: 400 planes make 79800 pairs.*set means/.test(o), o.trim());
  const o2 = execFileSync(exe, [file, '135', '0', '30', '20', '0'], { encoding: 'utf8' });
  check('a face dipping 0: refused', /refused: the slope face/.test(o2), o2.trim());
}

console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
