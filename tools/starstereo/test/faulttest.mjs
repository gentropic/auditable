#!/usr/bin/env node
// Faults (core/fault.c): the slip columns found by name in a file read as StarStereo reads one, the sense in its
// notations, the hanging wall's movement, the line's distance off its plane, and the P, T, B axes -- against
// @gcu/bearing's fault module (floating point, an independent implementation: wuffle's). Random faults with a
// measurement error, as trend/plunge files and as rake files.
//   node tools/starstereo/test/faulttest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const { fault, conversions } = await import(pathToFileURL(path.join(root, '..', '..', 'ext', 'bearing', 'index.js')).href);
const work = path.join(root, 'build', 'faulttest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'faulttest.exe' : 'faulttest');
const core = path.join(root, 'core');
const srcs = fs.readdirSync(core).filter((f) => f.endsWith('.c') && f !== 'cmdline.c').map((f) => path.join(core, f));
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'faulttest.c'), ...srcs], { stdio: 'inherit' });

let fails = 0;
const check = (what, ok, detail) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}${detail ? ': ' + detail : ''}`); if (!ok) fails++; };
const D = 180 / Math.PI;
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const norm = (v) => { const l = Math.hypot(...v); return v.map((x) => x / l); };
const lower = (v) => (v[2] > 0 ? v.map((x) => -x) : v);
const axial = (a, b) => Math.acos(Math.min(1, Math.abs(dot(norm(a), norm(b))))) * D;        // degrees, either way round
const directed = (a, b) => Math.acos(Math.max(-1, Math.min(1, dot(norm(a), norm(b))))) * D;
// mulberry32
let seed = 20261129;
const rnd = () => { seed |= 0; seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
const SENSES = [['normal', 'normal'], ['N', 'normal'], ['2', 'normal'], ['-', 'normal'], ['reverse', 'reverse'], ['thrust', 'reverse'], ['I', 'reverse'], ['+', 'reverse'],
  ['dextral', 'dextral'], ['D', 'dextral'], ['right-lateral', 'dextral'], ['sinistral', 'sinistral'], ['L', 'sinistral'], ['4', 'sinistral'], ['', null], ['?', null]];
const CODE = { normal: 1, reverse: 2, dextral: 3, sinistral: 4 };

function run(file) {
  const out = execFileSync(exe, [file], { encoding: 'utf8' }).trim().split(/\r?\n/);
  const head = out.shift().split(' ');
  return { cols: head.slice(1, 5).map(Number), rows: out.map((l) => { const [a, b] = l.split(' | '); return { kind: a.split(' ').map(Number), v: b === '-' ? null : b.split(' ').map(Number) }; }) };
}
function compare(name, faults, got, offTol) {
  let worstLine = 0, worstOff = 0, worstSlip = 0, worstPT = 0, senses = 0, wrongSense = 0, missing = 0;
  faults.forEach((f, i) => {
    const r = got.rows[i];
    if (!r || !r.v) { missing++; return; }
    const v = r.v, line = v.slice(0, 3), off = v[3], code = v[4], slip = v.slice(5, 8);
    const n = conversions.planeToDcos(f.dd, f.dip);
    worstLine = Math.max(worstLine, axial(line, f.line));
    worstOff = Math.max(worstOff, Math.abs(off - Math.asin(Math.min(1, Math.abs(dot(norm(n), norm(f.line))))) * D));
    if (code !== (f.kind ? CODE[f.kind] : 0)) wrongSense++;
    if (!f.kind) return;
    senses++;
    // bearing's slip, from the line put back on the plane as StarStereo does (bearing resolves the line as given)
    const nn = norm(n), on = f.line.map((x, k) => x - nn[k] * dot(nn, f.line));
    const want = fault.resolveSense(n, norm(on), f.sense).slip;
    worstSlip = Math.max(worstSlip, directed(slip, want));
    const pt = fault.ptAxes(n, want), b = [nn[1] * want[2] - nn[2] * want[1], nn[2] * want[0] - nn[0] * want[2], nn[0] * want[1] - nn[1] * want[0]];
    worstPT = Math.max(worstPT, axial(v.slice(8, 11), pt.p), axial(v.slice(11, 14), pt.t), axial(v.slice(14, 17), b));
    if (v[10] > 1e-9 || v[13] > 1e-9 || v[16] > 1e-9) worstPT = 99;   // lower hemisphere
  });
  check(`${name}: every row a fault`, missing === 0, `${missing} not`);
  check(`${name}: the sense read in every notation`, wrongSense === 0, `${wrongSense} wrong of ${faults.length}`);
  check(`${name}: the slip line`, worstLine < 0.01, `worst ${worstLine.toFixed(4)} deg`);
  check(`${name}: its distance off the plane`, worstOff < offTol, `worst ${worstOff.toFixed(4)} deg`);
  check(`${name}: the hanging wall's movement (${senses} with a sense)`, worstSlip < 0.01, `worst ${worstSlip.toFixed(4)} deg`);
  check(`${name}: P, T, B (Marrett & Allmendinger), lower hemisphere`, worstPT < 0.01, `worst ${worstPT.toFixed(4)} deg`);
}

// ---- trend/plunge: a line on the plane, then up to 3 degrees off it (a compass's error) ----
const N = 400, faults = [];
for (let i = 0; i < N; i++) {
  const dd = Math.round(rnd() * 3600) / 10, dip = 5 + Math.round(rnd() * 830) / 10;   // (5..88: a steep plane's strike still clear)
  const rake = 5 + rnd() * 170;                                                       // (not along the strike: normal/reverse clear)
  let line = conversions.rakeToDcos(dd, dip, rake);
  const err = rnd() * 3 / D, az = rnd() * 2 * Math.PI, nn = norm(conversions.planeToDcos(dd, dip));
  const a = norm([nn[1] * line[2] - nn[2] * line[1], nn[2] * line[0] - nn[0] * line[2], nn[0] * line[1] - nn[1] * line[0]]);
  line = norm(line.map((x, k) => x * Math.cos(err) + (a[k] * Math.cos(az) + nn[k] * Math.sin(az)) * Math.sin(err)));
  const [tr, pl] = conversions.dcosToLine(line), [s, kind] = SENSES[Math.floor(rnd() * SENSES.length)];
  faults.push({ dd, dip, tr: Math.round(tr * 100) / 100, pl: Math.round(pl * 100) / 100, sense: s, kind });
}
for (const f of faults) f.line = lower(conversions.lineToDcos(f.tr, f.pl));
{
  const file = path.join(work, 'tp.csv');
  fs.writeFileSync(file, 'dip dir,dip,trend,plunge,sense,label\r\n' + faults.map((f, i) => `${f.dd},${f.dip},${f.tr},${f.pl},${f.sense},f${i}`).join('\r\n') + '\r\n');
  const got = run(file);
  check('trend/plunge file: the slip columns found by name', got.cols[0] >= 0 && got.cols[1] >= 0 && got.cols[3] >= 0, got.cols.join(' '));
  check('trend/plunge file: the planes are the attitude (not the slip lines)', got.rows.every((r, i) => r.kind[0] === 0 && Math.abs(r.kind[1] - faults[i].dd) < 1e-3 && Math.abs(r.kind[2] - faults[i].dip) < 1e-3));
  compare('trend/plunge', faults, got, 0.01);
}

// ---- rake: on the plane by definition (0-180 from the strike, right-hand rule); a number sense column 1..4 ----
const rk = [];
for (let i = 0; i < N; i++) {
  const dd = Math.round(rnd() * 3600) / 10, dip = 5 + Math.round(rnd() * 830) / 10, rake = 5 + Math.round(rnd() * 1700) / 10;
  const kind = ['normal', 'reverse', 'dextral', 'sinistral'][Math.floor(rnd() * 4)];
  rk.push({ dd, dip, rake, sense: String(CODE[kind] === 1 ? 2 : CODE[kind] === 2 ? 1 : CODE[kind]), kind, line: lower(conversions.rakeToDcos(dd, dip, rake)) });
}
{
  const file = path.join(work, 'rake.csv');
  fs.writeFileSync(file, 'dipdir,dip,rake,sense\r\n' + rk.map((f) => `${f.dd},${f.dip},${f.rake},${f.sense}`).join('\r\n') + '\r\n');
  const got = run(file);
  check('rake file: the rake column found', got.cols[2] >= 0 && got.cols[0] < 0, got.cols.join(' '));
  compare('rake', rk, got, 0.01);
}

// ---- the summary: Marrett & Allmendinger's moment-tensor sum, and the lines off their planes ----
function jacobi(A) {                                              // symmetric 3x3 -> [[value, vector] x3], largest first
  const a = A.map((r) => r.slice()), v = [[1, 0, 0], [0, 1, 0], [0, 0, 1]];
  for (let sweep = 0; sweep < 60; sweep++) for (let p = 0; p < 2; p++) for (let q = p + 1; q < 3; q++) {
    if (Math.abs(a[p][q]) < 1e-15) continue;
    const th = (a[q][q] - a[p][p]) / (2 * a[p][q]), t = Math.sign(th || 1) / (Math.abs(th) + Math.sqrt(th * th + 1)), c = 1 / Math.sqrt(t * t + 1), s = t * c;
    for (let k = 0; k < 3; k++) { const x = a[k][p], y = a[k][q]; a[k][p] = c * x - s * y; a[k][q] = s * x + c * y; }
    for (let k = 0; k < 3; k++) { const x = a[p][k], y = a[q][k]; a[p][k] = c * x - s * y; a[q][k] = s * x + c * y; }
    for (let k = 0; k < 3; k++) { const x = v[k][p], y = v[k][q]; v[k][p] = c * x - s * y; v[k][q] = s * x + c * y; }
  }
  return [0, 1, 2].map((i) => [a[i][i], [v[0][i], v[1][i], v[2][i]]]).sort((x, y) => y[0] - x[0]);
}
{
  const file = path.join(work, 'tp.csv');
  const k = execFileSync(exe, [file, 'k'], { encoding: 'utf8' }).trim().split(' | ').map((s) => s.split(' ').map(Number));
  const M = [[0, 0, 0], [0, 0, 0], [0, 0, 0]];
  let sensed = 0, offSum = 0, offMax = 0;
  for (const f of faults) {
    const n = conversions.planeToDcos(f.dd, f.dip), nn = norm(n), off = Math.asin(Math.min(1, Math.abs(dot(nn, f.line)))) * D;
    offSum += off; offMax = Math.max(offMax, off);
    if (!f.kind) continue;
    sensed++;
    const on = norm(f.line.map((x, q) => x - nn[q] * dot(nn, f.line))), s = fault.resolveSense(n, on, f.sense).slip, u = fault.upwardNormal(n);
    for (let a = 0; a < 3; a++) for (let b = 0; b < 3; b++) M[a][b] += (u[a] * s[b] + s[a] * u[b]) / 2;
  }
  for (const r of M) for (let b = 0; b < 3; b++) r[b] /= sensed;
  const eig = jacobi(M);
  check('summary: the faults and those with a sense counted', k[0][0] === faults.length && k[0][1] === sensed && k[0][4] === 1, `${k[0][0]}, ${k[0][1]} vs ${faults.length}, ${sensed}`);
  check('summary: the lines off their planes (mean, most)', Math.abs(k[0][2] - offSum / faults.length) < 0.01 && Math.abs(k[0][3] - offMax) < 0.01,
    `${k[0][2]} ${k[0][3]} vs ${(offSum / faults.length).toFixed(5)} ${offMax.toFixed(5)}`);
  check('summary: the tensor\'s eigenvalues', eig.every(([val], i) => Math.abs(k[1][i] - val) < 2e-5), `${k[1].map((x) => x.toFixed(5))} vs ${eig.map(([x]) => x.toFixed(5))}`);
  const P = k[2].slice(0, 3), B = k[2].slice(3, 6), T = k[2].slice(6, 9);
  const worst = Math.max(axial(T, eig[0][1]), axial(B, eig[1][1]), axial(P, eig[2][1]));
  check('summary: the kinematic P, B, T (moment-tensor summation)', worst < 0.05, `worst ${worst.toFixed(4)} deg`);
}

// ---- right dihedra (Angelier & Mechler 1977), node by node against bearing's grid, on both nets ----
{
  const file = path.join(work, 'tp.csv');
  const sensedF = faults.filter((f) => f.kind);
  const planes = sensedF.map((f) => conversions.planeToDcos(f.dd, f.dip));
  const slips = sensedF.map((f, i) => { const nn = norm(planes[i]); return fault.resolveSense(planes[i], norm(f.line.map((x, q) => x - nn[q] * dot(nn, f.line))), f.sense).slip; });
  for (const [pj, name] of [[0, 'equal-area'], [1, 'equal-angle']]) {
    const out = execFileSync(exe, [file, 'd', String(pj)], { encoding: 'utf8' }).trim().split(/\r?\n/);
    const m = +out.shift(), got = out.map((l) => l.trim().split(' ').map(Number));
    const want = fault.dihedraCountGrid(planes, slips, { projection: name, gridSize: 40 });
    let nodes = 0, off = 0, offBy = 0, rim = 0;
    for (let j = 0; j < 40; j++) for (let i = 0; i < 40; i++) {
      const w = want.grid[j * 40 + i], g = got[j][i];
      if (Number.isNaN(w) || g < 0) { if (Number.isNaN(w) !== (g < 0)) rim++; continue; }
      nodes++;
      const d = Math.abs(g - Math.round(w * m / 100));
      if (d) { off++; offBy = Math.max(offBy, d); }
    }
    check(`right dihedra (${name}): ${m} faults counted`, m === sensedF.length, `${m} vs ${sensedF.length}`);
    check(`right dihedra (${name}): ${nodes} nodes as bearing's`, off <= 3 && offBy <= 1, `${off} differ, by at most ${offBy} (a direction on a plane: a sign either way)`);
    if (rim) console.log(`      (${rim} rim nodes on the net in one and not the other)`);
  }
}

// ---- not faults: a plain planes file, and a lines file (trend/plunge ARE the attitude there) ----
{
  const file = path.join(work, 'lines.csv');
  fs.writeFileSync(file, 'trend,plunge\r\n030,20\r\n200,45\r\n');
  const got = run(file);
  check('a lines file: trend/plunge still the attitude, no faults', got.rows.length === 2 && got.rows.every((r) => r.kind[0] === 1 && !r.v), JSON.stringify(got.rows.map((r) => r.kind)));
}
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
