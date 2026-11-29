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

// ---- not faults: a plain planes file, and a lines file (trend/plunge ARE the attitude there) ----
{
  const file = path.join(work, 'lines.csv');
  fs.writeFileSync(file, 'trend,plunge\r\n030,20\r\n200,45\r\n');
  const got = run(file);
  check('a lines file: trend/plunge still the attitude, no faults', got.rows.length === 2 && got.rows.every((r) => r.kind[0] === 1 && !r.v), JSON.stringify(got.rows.map((r) => r.kind)));
}
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
