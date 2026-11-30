#!/usr/bin/env node
// GCS's numbers (core/dec.c) against Python's decimal module, digit for digit: + - * / mod div, sqrt exp ln log10,
// whole powers; the angles against series of our own in Python at 80 digits (dectest.py). Then the text forms, by
// hand: text (the shortest that reads back), print (10 digits), fmt (n decimals), and the engine's fixed point.
//   node tools/starstereo/test/dectest.mjs [N]      (N cases of each kind, 300 by default)
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'dectest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'dectest.exe' : 'dectest');
const core = path.join(root, 'core');
execFileSync('clang', ['-std=c89', '-pedantic', '-Werror=declaration-after-statement', '-O2', '-Wall', '-Wno-deprecated-declarations', '-I' + core, '-o', exe,
  path.join(here, 'dectest.c'), path.join(core, 'dec.c')], { stdio: 'inherit' });
const drive = (lines) => execFileSync(exe, { input: lines.join('\n') + '\n', encoding: 'utf8', maxBuffer: 1 << 26 }).split(/\r?\n/).slice(0, lines.length);

let fails = 0, n = 0;
const check = (what, ok, detail) => { n++; if (!ok) { fails++; console.log(`FAIL  ${what}`); if (detail) console.log('        | ' + detail); } };

// the oracle's cases
const cases = execFileSync('python', [path.join(here, 'dectest.py'), process.argv[2] || '300'], { encoding: 'utf8', maxBuffer: 1 << 26 })
  .split(/\r?\n/).filter(Boolean).map((l) => l.split('\t'));
const got = drive(cases.map(([q]) => q));
const byOp = {};
cases.forEach(([q, want], i) => {
  const op = q.split(' ')[0];
  byOp[op] = byOp[op] || [0, 0];
  byOp[op][0]++;
  if (got[i] !== want) { byOp[op][1]++; if (byOp[op][1] <= 4) console.log(`FAIL  ${q}: ${got[i]}, Python ${want}`); }
});
for (const [op, [k, bad]] of Object.entries(byOp)) { n++; if (bad) fails++; console.log(`${bad ? 'FAIL' : 'ok  '}  ${op}: ${k - bad} of ${k} the same`); }

// the text forms
const T = [
  ['text 0', '0'], ['text 0.1', '0.1'], ['text 1.50', '1.5'], ['text -0', '0'], ['text 1234567890123456', '1.234567890123456e15'],
  ['text 1e15', '1e15'], ['text 999999999999999', '999999999999999'], ['text 0.000001', '0.000001'], ['text 1.25e-7', '1.25e-7'],
  ['text 12345678901234567', '1.234567890123457e16'], ['text -35.5', '-35.5'], ['text 1e-398', '1e-398'],
  ['print 0.1', '0.1'], ['print 3.14159265358979', '3.141592654'], ['print 2.5e-7', '2.5e-7'], ['print 123456789012', '123456789000'],
  ['print 99999999995', '100000000000'], ['print 0.30000000000000004', '0.3'],
  ['fmt 2.5 0', '2'], ['fmt 3.5 0', '4'], ['fmt -0.001 2', '0.00'], ['fmt 35 1', '35.0'], ['fmt 1.005 2', '1.00'], ['fmt 1.015 2', '1.02'],
  ['fmt 1234.5678 2', '1234.57'], ['fmt 0.00012 3', '0.000'], ['fmt 1e20 0', '100000000000000000000'], ['fmt -2.675 2', '-2.68'],
  ['fix 35', '35e0'], ['fix 35.1', '351e-1'], ['fix 0.0001', '1e-4'], ['fix -120.25', '-12025e-2'], ['fix 40000', 'ERR:OVERFLOW'],
  ['round 1234.5 -2', '12e2'], ['round 2.5 0', '2e0'], ['round -2.5 0', '-2e0'], ['floor -2.5 0', '-3e0'], ['ceil -2.5 0', '-2e0'],
  ['add 0.1 0.2', '3e-1'], ['mod -30 360', '33e1'], ['mod 30 -360', '-33e1'], ['idiv -7 2', '-4e0'], ['mod 7 0', 'ERR:DIVZERO'],
  ['div 1 0', 'ERR:DIVZERO'], ['sqrt -4', 'ERR:DOMAIN'], ['ln 0', 'ERR:DOMAIN'], ['ln -1', 'ERR:DOMAIN'], ['tan 90', 'ERR:DOMAIN'], ['tan -270', 'ERR:DOMAIN'],
  ['pow 0 -1', 'ERR:DIVZERO'], ['pow -8 0.5', 'ERR:DOMAIN'], ['pow 2 0.5', '1414213562373095e-15'], ['pow 10 400', 'ERR:OVERFLOW'], ['pow 0 0', '1e0'],
  ['mul 9e384 10', 'ERR:OVERFLOW'], ['mod 1e300 7', 'ERR:BIG'], ['cmp 1.0 1', '0'], ['cmp -0.5 0.25', '-1'], ['cmp 1e-398 0', '1'],
  ['parse 1e999', 'ERR:OVERFLOW'], ['parse 1e-999', '0'], ['parse 0.1234567890123456789', '1234567890123457e-16'], ['parse .5', '5e-1'],
];
const tg = drive(T.map(([q]) => q));
T.forEach(([q, want], i) => check(`${q} -> ${want}`, tg[i] === want, `got ${tg[i]}`));
{ const bad = T.filter(([q, w], i) => tg[i] !== w).length;
  console.log(`${bad ? 'FAIL' : 'ok  '}  the text forms and the edges: ${T.length - bad} of ${T.length}`); }

console.log(fails ? `${fails} of ${n} FAILED` : `all ${n} passed`);
process.exit(fails ? 1 : 0);
