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
  ['add 0.1 0.2', '3e-1'], ['mod -30 360', '33e1'], ['mod 30 -360', '-33e1'], ['idiv -7 2', '-4e0'], ['mod 7 0', 'nan!DOMAIN'],
  ['div 1 0', 'inf!DIVZERO'], ['div -1 0', '-inf!DIVZERO'], ['div 0 0', 'nan!DOMAIN'], ['sqrt -4', 'nan!DOMAIN'], ['ln 0', '-inf'],
  ['ln -1', 'nan!DOMAIN'], ['tan 90', 'nan!DOMAIN'], ['tan -270', 'nan!DOMAIN'],
  ['pow 0 -1', 'inf'], ['pow -8 0.5', 'nan!DOMAIN'], ['pow 2 0.5', '1414213562373095e-15'], ['pow 10 400', 'inf!OVERFLOW'], ['pow 0 0', 'nan!DOMAIN'],
  ['mul 9e384 10', 'inf!OVERFLOW'], ['mul -9e384 10', '-inf!OVERFLOW'], ['mod 1e300 7', 'ERR:BIG'], ['cmp 1.0 1', '0'], ['cmp -0.5 0.25', '-1'], ['cmp 1e-398 0', '1'],
  ['parse 1e999', 'inf!OVERFLOW'], ['parse 1e-999', '0'], ['parse 0.1234567890123456789', '1234567890123457e-16'], ['parse .5', '5e-1'],
  // the special values: the floor division and remainder (GCS's own: as a float's // and % have them), the angles
  ['idiv 5 inf', '0'], ['idiv -5 inf', '-1e0'], ['idiv 5 -inf', '-1e0'], ['idiv -5 -inf', '0'], ['idiv inf 3', 'nan!DOMAIN'],
  ['idiv 7 0', 'inf!DIVZERO'], ['idiv -7 0', '-inf!DIVZERO'], ['idiv 0 0', 'nan!DOMAIN'], ['idiv nan 2', 'nan'],
  ['mod 5 inf', '5e0'], ['mod -5 inf', 'inf'], ['mod 5 -inf', '-inf'], ['mod -5 -inf', '-5e0'], ['mod 0 inf', '0'], ['mod inf 3', 'nan!DOMAIN'], ['mod nan 3', 'nan'],
  ['sin inf', 'nan!DOMAIN'], ['cos -inf', 'nan!DOMAIN'], ['tan nan', 'nan'], ['asin inf', 'nan!DOMAIN'], ['acos nan', 'nan'], ['asin 2', 'nan!DOMAIN'],
  ['atan2 inf 1', '9e1'], ['atan2 -inf 1', '-9e1'], ['atan2 inf inf', '45e0'], ['atan2 inf -inf', '135e0'], ['atan2 -inf -inf', '-135e0'],
  ['atan2 1 inf', '0'], ['atan2 1 -inf', '18e1'], ['atan2 -1 -inf', '18e1'], ['atan2 nan 1', 'nan'], ['atan2 0 0', 'nan!DOMAIN'],
  ['floor inf 0', 'inf'], ['ceil -inf 0', '-inf'], ['round nan 2', 'nan'], ['floor nan 0', 'nan'],
  // the total order (sort's): -inf < finite < inf < nan
  ['cmp -inf -1e384', '-1'], ['cmp inf 1e384', '1'], ['cmp nan inf', '1'], ['cmp nan nan', '0'], ['cmp inf inf', '0'], ['cmp -inf inf', '-1'],
  // the words, in and out
  ['text inf', 'inf'], ['text -inf', '-inf'], ['text nan', 'nan'], ['print -inf', '-inf'], ['fmt inf 2', 'inf'], ['fmt nan 0', 'nan'],
  ['parse Infinity', 'inf'], ['parse -INF', '-inf'], ['parse +inf', 'inf'], ['parse NaN', 'nan'], ['parse NAN', 'nan'],
  ['fix inf', 'ERR:OVERFLOW'], ['fix nan', 'ERR:DOMAIN'],
];
const tg = drive(T.map(([q]) => q));
T.forEach(([q, want], i) => check(`${q} -> ${want}`, tg[i] === want, `got ${tg[i]}`));
{ const bad = T.filter(([q, w], i) => tg[i] !== w).length;
  console.log(`${bad ? 'FAIL' : 'ok  '}  the text forms and the edges: ${T.length - bad} of ${T.length}`); }

console.log(fails ? `${fails} of ${n} FAILED` : `all ${n} passed`);
process.exit(fails ? 1 : 0);
