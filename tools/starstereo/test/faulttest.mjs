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
const srcs = fs.readdirSync(core).filter((f) => f.endsWith('.c') && f !== 'cmdline.c' && f !== 'command.c').map((f) => path.join(core, f));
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

// ---- the stress inversion (Michael 1984): against bearing's (the same method, floating point), and against the
// stress the faults were made from (faultgen.mjs: each slips on its plane's greatest shear) ----
{
  const { makeFaults, toCsv } = await import(pathToFileURL(path.join(here, 'faultgen.mjs')).href);
  const cases = [
    ['normal faulting, s1 vertical', { s1: [0, 90], s3: [90, 0], phi: 0.5, n: 60, err: 0, seed: 3 }],
    ['thrusting, s1 N-S', { s1: [0, 0], s3: [90, 90], phi: 0.3, n: 60, err: 0, seed: 4 }],
    ['strike-slip, oblique axes', { s1: [30, 10], s3: [125, 25], phi: 0.7, n: 80, err: 0, seed: 5 }],
    ['oblique, measured with 10 degrees of error', { s1: [200, 50], s3: [330, 28], phi: 0.4, n: 120, err: 10, seed: 6 }],
  ];
  for (const [name, opt] of cases) {
    const { rows, axes } = makeFaults(opt);
    const file = path.join(work, 'stress.csv');
    fs.writeFileSync(file, toCsv(rows));
    const out = execFileSync(exe, [file, 's', '300'], { encoding: 'utf8' }).trim();
    if (out.startsWith('refused')) { check(`stress (${name})`, false, out); continue; }
    const [hn, ax, pm, hist, bt] = out.split(' | ');
    const a = ax.split(' ').map(Number), s1 = a.slice(0, 3), s2 = a.slice(3, 6), s3 = a.slice(6, 9);
    const [phi, mean, max] = pm.split(' ').map(Number), H = hist.trim().split(' ').map(Number), B = bt.split(' ').map(Number);
    // bearing, on the same faults as StarStereo reads them (the slip put back on the plane, resolved by the sense)
    const P = [], S = [];
    for (const r of rows) {
      const n = conversions.planeToDcos(r.dd, r.dip), nn = norm(n), l = lower(conversions.lineToDcos(r.tr, r.pl));
      P.push(n); S.push(fault.resolveSense(n, norm(l.map((x, q) => x - nn[q] * dot(nn, l))), r.sense).slip);
    }
    const m = fault.michael(P, S), pr = fault.principalStresses(m.stress), mis = fault.slipMisfit(m.stress, P, S);
    const bAx = [axial(s1, pr.axes[0]), axial(s2, pr.axes[1]), axial(s3, pr.axes[2])];
    check(`stress (${name}): s1 s2 s3 as bearing's`, Math.max(...bAx) < 0.05, bAx.map((x) => x.toFixed(4)).join(' ') + ' deg');
    check(`stress (${name}): phi as bearing's`, Math.abs(phi - fault.stressRatio(m.stress)) < 0.002, `${phi.toFixed(4)} vs ${fault.stressRatio(m.stress).toFixed(4)}`);
    check(`stress (${name}): the misfits (mean, most, the histogram)`, Math.abs(mean - mis.mean) < 0.05 && Math.abs(max - Math.max(...mis.angles)) < 0.05 &&
      H.reduce((x, y) => x + y, 0) === rows.length, `${mean.toFixed(3)} ${max.toFixed(3)} vs ${mis.mean.toFixed(3)} ${Math.max(...mis.angles).toFixed(3)}`);
    const t1 = axial(s1, axes.s1), t3 = axial(s3, axes.s3), tol = opt.err ? 12 : 6;
    check(`stress (${name}): the true s1, s3 recovered (within ${tol} deg; Michael assumes equal shear)`, t1 < tol && t3 < tol, `${t1.toFixed(2)}, ${t3.toFixed(2)} deg off`);
    const bb = fault.bootstrapStress(P, S, { n: 300, seed: 1 });
    check(`stress (${name}): the bootstrap (same draws as bearing's): cones and phi's 95%`, B[0] === bb.n && Math.abs(B[1] - bb.sigma1.cone95) < 0.1 && Math.abs(B[2] - bb.sigma3.cone95) < 0.1 &&
      Math.abs(B[3] - bb.phi.lo) < 0.003 && Math.abs(B[4] - bb.phi.hi) < 0.003,
      `${B[0]} refits, s1 ${B[1].toFixed(2)} s3 ${B[2].toFixed(2)} phi ${B[3].toFixed(3)}..${B[4].toFixed(3)} vs ${bb.n}, ${bb.sigma1.cone95.toFixed(2)} ${bb.sigma3.cone95.toFixed(2)} ${bb.phi.lo.toFixed(3)}..${bb.phi.hi.toFixed(3)}`);
  }
  // the rotational optimisation (Delvaux & Sperner 2003): from Michael's answer, the misfit itself minimised -- on exact
  // data the true stress back (Michael's assumes equal shears and stays a degree or two off); never worse than Michael's
  for (const [name, opt] of cases) {
    const { rows, axes } = makeFaults(opt);
    const file = path.join(work, 'stress.csv');
    fs.writeFileSync(file, toCsv(rows));
    const parse = (o) => { const [, ax, pm] = o.split(' | '); const a = ax.split(' ').map(Number), [phi, mean] = pm.split(' ').map(Number); return { s1: a.slice(0, 3), s3: a.slice(6, 9), phi, mean }; };
    const mi = parse(execFileSync(exe, [file, 's', '0'], { encoding: 'utf8' }).trim()), op = parse(execFileSync(exe, [file, 'o', '0'], { encoding: 'utf8' }).trim());
    const t1 = axial(op.s1, axes.s1), t3 = axial(op.s3, axes.s3), dphi = Math.abs(op.phi - opt.phi);
    if (!opt.err) check(`optimised (${name}): the true stress back -- s1, s3 within 0.3 deg, phi within 0.01`, t1 < 0.3 && t3 < 0.3 && dphi < 0.01,
      `${t1.toFixed(3)}, ${t3.toFixed(3)} deg, phi ${op.phi.toFixed(4)} (true ${opt.phi}); Michael's ${axial(mi.s1, axes.s1).toFixed(2)}, ${axial(mi.s3, axes.s3).toFixed(2)}, ${mi.phi.toFixed(3)}`);
    else check(`optimised (${name}): near the truth, the error notwithstanding`, t1 < 6 && t3 < 6 && dphi < 0.08, `${t1.toFixed(2)}, ${t3.toFixed(2)} deg, phi ${op.phi.toFixed(3)} (true ${opt.phi})`);
    check(`optimised (${name}): its mean misfit no worse than Michael's`, op.mean <= mi.mean + 1e-3, `${op.mean.toFixed(3)} vs ${mi.mean.toFixed(3)} deg`);
  }
  // refusals: too few, and none with a sense
  fs.writeFileSync(path.join(work, 'few.csv'), 'dip dir,dip,trend,plunge,sense\r\n090,60,090,60,normal\r\n270,60,270,60,normal\r\n000,40,000,40,normal\r\n');
  check('stress: 3 faults refused (4 or more)', /refused: 3 faults with a sense of movement: a stress needs 4 or more/.test(execFileSync(exe, [path.join(work, 'few.csv'), 's', '0'], { encoding: 'utf8' })));
  fs.writeFileSync(path.join(work, 'nosense.csv'), 'dip dir,dip,trend,plunge\r\n090,60,090,60\r\n270,60,270,60\r\n000,40,000,40\r\n180,50,180,50\r\n045,70,045,70\r\n');
  check('stress: no senses, refused', /refused: 0 faults with a sense/.test(execFileSync(exe, [path.join(work, 'nosense.csv'), 's', '0'], { encoding: 'utf8' })));
}

// ---- several stresses in one dataset: the multiple inverse method (Yamaji 2000) and the faults sorted into phases ----
{
  const { makeFaults, toCsv } = await import(pathToFileURL(path.join(here, 'faultgen.mjs')).href);
  const parsePhases = (o) => {
    const L = o.trim().split(/\r?\n/), [nph, none, subsets] = L[0].split(' ').map(Number);
    const ph = L.slice(1, 1 + nph).map((l) => { const v = l.split(' ').map(Number); return { n: v[0], s1: v.slice(1, 4), s3: v.slice(7, 10), phi: v[10], mean: v[11] }; });
    return { nph, none, subsets, ph, rows: L[1 + nph].trim().split(' ') };
  };
  for (const err of [0, 3]) {
    const A = makeFaults({ s1: [0, 90], s3: [90, 0], phi: 0.5, n: 40, err, seed: 21 }), B = makeFaults({ s1: [160, 5], s3: [70, 85], phi: 0.3, n: 30, err, seed: 22 });
    const file = path.join(work, 'mixed.csv');
    // interleaved, so a phase isn't just "the first rows"
    const rows = [], truth = [];
    for (let i = 0; i < 40; i++) { rows.push(A.rows[i]); truth.push(0); if (i < 30) { rows.push(B.rows[i]); truth.push(1); } }
    fs.writeFileSync(file, toCsv(rows));
    const out = execFileSync(exe, [file, 'p', '0'], { encoding: 'utf8' });
    if (out.startsWith('refused')) { check(`phases (${err} deg error)`, false, out); continue; }
    const P = parsePhases(out);
    // which found phase is which true stress
    const near = (p, t) => axial(p.s1, t.axes.s1) + axial(p.s3, t.axes.s3);
    const pa = P.ph.findIndex((p) => near(p, A) < 6), pb = P.ph.findIndex((p) => near(p, B) < 6);
    check(`phases (${err} deg error): two stresses found, as many as there are`, P.nph === 2 && pa >= 0 && pb >= 0 && pa !== pb,
      `${P.nph} found (${P.subsets} subsets); ${P.ph.map((p) => `s1 off ${Math.min(axial(p.s1, A.axes.s1), axial(p.s1, B.axes.s1)).toFixed(2)}`).join(', ')}`);
    if (pa < 0 || pb < 0) continue;
    const tol = err ? 3 : 1;
    check(`phases (${err} deg error): each stress within ${tol} deg of its truth, phi within 0.05`,
      axial(P.ph[pa].s1, A.axes.s1) < tol && axial(P.ph[pa].s3, A.axes.s3) < tol && axial(P.ph[pb].s1, B.axes.s1) < tol && axial(P.ph[pb].s3, B.axes.s3) < tol &&
      Math.abs(P.ph[pa].phi - 0.5) < 0.05 && Math.abs(P.ph[pb].phi - 0.3) < 0.05,
      `A ${axial(P.ph[pa].s1, A.axes.s1).toFixed(2)}/${axial(P.ph[pa].s3, A.axes.s3).toFixed(2)} phi ${P.ph[pa].phi.toFixed(3)}; B ${axial(P.ph[pb].s1, B.axes.s1).toFixed(2)}/${axial(P.ph[pb].s3, B.axes.s3).toFixed(2)} phi ${P.ph[pb].phi.toFixed(3)}`);
    const right = truth.filter((t, i) => P.rows[i] === String((t === 0 ? pa : pb) + 1)).length;
    check(`phases (${err} deg error): the faults sorted -- the "phase" column right for 95% or more`, right >= 0.95 * truth.length, `${right} of ${truth.length}`);
  }
  // one stress only: one phase; and asked for one, given one
  {
    const file = path.join(work, 'mixed.csv');
    fs.writeFileSync(file, toCsv(makeFaults({ s1: [30, 70], s3: [250, 15], phi: 0.35, n: 50, err: 3, seed: 23 }).rows));
    const P = parsePhases(execFileSync(exe, [file, 'p', '0'], { encoding: 'utf8' }));
    check('phases: a single stress -- one phase, every fault in it', P.nph === 1 && P.none === 0 && P.rows.every((r) => r === '1'), `${P.nph} phases, ${P.none} without`);
  }
}

// ---- slip and dilation tendency (Morris et al. 1996; Ferrill et al. 1999): every plane against the stress the
// inversion holds, recomputed in floating point from that stress; and the cases with a known answer ----
{
  const { makeFaults, toCsv } = await import(pathToFileURL(path.join(here, 'faultgen.mjs')).href);
  const { rows } = makeFaults({ s1: [30, 70], s3: [250, 15], phi: 0.35, n: 150, err: 4, seed: 11 });
  const file = path.join(work, 'tend.csv');
  fs.writeFileSync(file, toCsv(rows));
  const [S1, S3, PF] = [120, 45, 20];
  const out = execFileSync(exe, [file, 't', String(S1), String(S3), String(PF)], { encoding: 'utf8' }).trim().split(/\r?\n/);
  const st = out.shift().split(' ').map(Number), s1 = st.slice(0, 3), s2 = st.slice(3, 6), phi = st[9];
  let wSn = 0, wTau = 0, wTs = 0, wTd = 0, rows2 = 0;
  for (const l of out) {
    const v = l.split(' ').map(Number), p = v.slice(0, 3), [sn, tau, ts, td] = v.slice(3);
    const l1 = dot(p, s1), l2 = dot(p, s2), esn = l1 * l1 + phi * l2 * l2, etau = Math.sqrt(Math.max(0, l1 * l1 + phi * phi * l2 * l2 - esn * esn));
    const nEff = S3 + esn * (S1 - S3) - PF, ets = nEff > 0 ? etau * (S1 - S3) / nEff : 1e9;
    wSn = Math.max(wSn, Math.abs(sn - esn)); wTau = Math.max(wTau, Math.abs(tau - etau)); wTd = Math.max(wTd, Math.abs(td - (1 - esn)));
    wTs = Math.max(wTs, ets > 1e8 ? (ts > 1e8 ? 0 : 99) : Math.abs(ts - ets));
    rows2++;
  }
  check(`tendency: ${rows2} planes, sn and tau (normalised: s1 1, s2 phi, s3 0)`, rows2 === rows.length && wSn < 1e-5 && wTau < 2e-4, `worst ${wSn.toExponential(2)}, ${wTau.toExponential(2)}`);
  check('tendency: slip tendency tau/sn with s1 120, s3 45, pore pressure 20', wTs < 2e-4, `worst ${wTs.toExponential(2)}`);
  check('tendency: dilation tendency 1 - sn', wTd < 1e-5, `worst ${wTd.toExponential(2)}`);
  // known answers: a plane square to s1 (pole = s1) neither slips nor opens (sn 1, tau 0, Td 0); square to s3 opens
  // most (Td 1, tau 0); and tau is greatest on the planes 45 degrees from s1 and s3, tau = 1/2
  const pole = (v) => { const u = norm(v); return u[2] > 0 ? u.map((x) => -x) : u; };
  const s3 = st.slice(6, 9), mid = pole(s1.map((x, k) => x + s3[k]));
  const toRow = (p) => { const dd = ((Math.atan2(-p[0], -p[1]) / Math.PI * 180) + 360) % 360, dip = Math.acos(Math.min(1, Math.abs(p[2]))) * 180 / Math.PI; return `${dd.toFixed(4)},${dip.toFixed(4)}`; };
  // (the known planes appended to the faults, so the same stress is found and read)
  fs.writeFileSync(file, toCsv(rows) + [pole(s1), pole(s3), mid].map((p) => `${toRow(p)},,,`).join('\r\n') + '\r\n');
  const k = execFileSync(exe, [file, 't', String(S1), String(S3), String(PF)], { encoding: 'utf8' }).trim().split(/\r?\n/).slice(-3).map((l) => l.split(' ').map(Number));
  check('tendency: square to s1 -- sn 1, tau 0, dilation 0', Math.abs(k[0][3] - 1) < 2e-3 && k[0][4] < 0.05 && Math.abs(k[0][6]) < 2e-3, k[0].join(' '));
  check('tendency: square to s3 -- sn 0, tau 0, dilation 1', Math.abs(k[1][3]) < 2e-3 && k[1][4] < 0.05 && Math.abs(k[1][6] - 1) < 2e-3, k[1].join(' '));
  check('tendency: 45 degrees from s1 and s3 -- the greatest shear, 1/2', Math.abs(k[2][4] - 0.5) < 2e-3, k[2].join(' '));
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
