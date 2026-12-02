#!/usr/bin/env node
// STAR93 ready before a click is over: its start timed from outside (test/starttime.c -- a WinEvent hook for
// "visible", WaitForInputIdle for "ready", nothing polling it), beside the least a Windows program can do
// (test/floor.c, built 32-bit as STAR93 is) on the same machine in the same minute, and held to it:
//   - ready within twice the floor's ready -- with a data file, and 15 ms for reading and drawing it -- and never past 400 ms;
//   - visible no later than ready (it is shown finished, the loop straight after).
// The lower quartiles of 9 runs each, alternated so that a busy moment falls on both. Machines differ and so does their
// load: the floor is measured, not assumed. Opens windows on the desktop, so all.mjs runs this only with --gui
// (STARSTEREO_GUI=1).
//   node tools/starstereo/test/startup.mjs        (Windows; node build.mjs first)
import fs from 'node:fs';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
if (process.platform !== 'win32') { console.log('skip: STAR93 runs on Windows'); process.exit(0); }
if (!process.env.STARSTEREO_GUI) { console.log('skipped (opens windows: all.mjs --gui, or STARSTEREO_GUI=1)'); process.exit(0); }
const exe = path.join(root, 'build', 'win', 'STAR93.EXE');
if (!fs.existsSync(exe)) { console.log('no build/win/STAR93.EXE: node build.mjs first'); process.exit(1); }
const work = path.join(root, 'build', 'startup');
fs.mkdirSync(work, { recursive: true });
const timer = path.join(work, 'starttime.exe'), floor = path.join(work, 'floor.exe');
execFileSync('clang', ['-O2', '-Wno-deprecated-declarations', '-o', timer, path.join(here, 'starttime.c'), '-luser32'], { stdio: ['ignore', 'ignore', 'inherit'] });
execFileSync('clang', ['--target=i686-pc-windows-msvc', '-O2', '-o', floor, path.join(here, 'floor.c'), '-luser32', '-lgdi32', '-Wl,-subsystem:windows'],
  { stdio: ['ignore', 'ignore', 'inherit'] });
const data = path.join(work, 'JOINTS.CSV');
fs.copyFileSync(path.join(root, 'build', 'cmdtest', 'JOINTS.CSV'), data);

const time = (prog, args = []) => {                     // [visible, ready] of each run
  const out = execFileSync(timer, [prog, '1', ...args], { encoding: 'utf8' });
  const m = out.match(/run 1: visible (-?\d+) ms, ready (\d+) ms/);
  return m ? [Number(m[1]), Number(m[2])] : [NaN, NaN];
};
const med = (a) => { const s = [...a].sort((x, y) => x - y); return s[s.length >> 2]; };   // (the lower quartile: what the program can do, not what a busy machine made of it -- under load STAR93, doing more, slows more than a bare window)
time(exe); time(floor);                                  // (first runs: the files read in, not counted)
const F = [], E = [], D = [];
for (let r = 0; r < 9; r++) { F.push(time(floor)); E.push(time(exe)); D.push(time(exe, [data])); }
const f = med(F.map((x) => x[1])), ev = med(E.map((x) => x[0])), er = med(E.map((x) => x[1])), dv = med(D.map((x) => x[0])), dr = med(D.map((x) => x[1]));
let fails = 0;
const check = (what, ok) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}`); if (!ok) fails++; };
check(`the floor (a bare window): ready at ${f} ms`, f > 0);
check(`STAR93, empty: visible ${ev} ms, ready ${er} ms -- within twice the floor (${2 * f} ms) and 400`, er <= 2 * f && er <= 400);
check(`STAR93 with JOINTS.CSV: visible ${dv} ms, ready ${dr} ms -- within twice the floor and 15 ms (${2 * f + 15} ms: a file read, its statistics, its poles drawn -- work a bare window doesn't do), and 400`, dr <= 2 * f + 15 && dr <= 400);
check('shown finished: visible no later than ready, both ways', ev > 0 && dv > 0 && ev <= er && dv <= dr);
console.log(fails ? `${fails} failed` : 'all passed');
process.exit(fails ? 1 : 0);
