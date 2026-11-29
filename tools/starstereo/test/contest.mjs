#!/usr/bin/env node
// STAR93's console and STARSTER speak one language (core/command.c, core/cmdline.c): the same script, run through
// both -- STARSTER on a native build (`/RUN script /BATCH`, as cmdtest.mjs does), STAR93.EXE itself (`/RUN script`,
// the console's record written by `diary`) -- must give the same answers, line for line. The script keeps to
// commands that answer in a line (an account goes to a tab in STAR93, to the screen in STARSTER).
//   node tools/starstereo/test/contest.mjs        (Windows: it runs build/win/STAR93.EXE)
import { execFileSync, spawn } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { writeData } from '../docs/manual/data.mjs';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'contest');
fs.rmSync(work, { recursive: true, force: true });
fs.mkdirSync(path.join(work, 'appdata'), { recursive: true });
const dirs = ['core', 'dos'].map((d) => path.join(root, d));
const sources = dirs.flatMap((d) => fs.readdirSync(d).filter((f) => f.endsWith('.c') && f !== 'more.c').map((f) => path.join(d, f)));
const exe = path.join(work, 'starster.exe');
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', ...dirs.map((d) => '-I' + d), '-o', exe, ...sources], { stdio: 'inherit' });
writeData(work);
const star93 = path.join(root, 'build', 'win', 'STAR93.EXE');
if (!fs.existsSync(star93)) { console.log('no build/win/STAR93.EXE: node build.mjs first'); process.exit(1); }

// answers in a line: the shared verbs, abbreviations, the calculator, selections, mistakes
const SCRIPT = `
  sel dip > 60
  se none
  select invert
  select dip > 30 and dip < 50
  add 045/30 120/60 l 30->090
  del 9999
  d 1
  undo
  redo
  net wulff
  n schmidt
  contour kamb
  contour sideways
  poles off
  circles on
  of lines
  of planes
  cone
  kent
  bingham
  clear
  angle 045/30 120/60
  meet 045/30 120/60
  plane 30->090 10->180
  truedip 30->090 10->180
  apparent 045/30 090
  rake 045/30 40
  blind 000/60 15
  weights none
  weights terzaghi 90->000
  kinematic
  kinematic 135/60 sideways
  rose sideways
  uncertainty 2
  result 99 show
  frobnicate
  gcs 2
`;
const lines = SCRIPT.trim().split('\n').map((l) => l.trim());
fs.writeFileSync(path.join(work, 'T.SCR'), lines.join('\r\n') + '\r\n');
fs.writeFileSync(path.join(work, 'U.SCR'), [...lines, 'diary OUT.TXT'].join('\r\n') + '\r\n');

// STARSTER: each line's answer printed (nothing for a line that has none)
const dos = execFileSync(exe, ['JOINTS.CSV', '/RUN', 'T.SCR', '/BATCH'], { cwd: work, encoding: 'latin1' })
  .replace(/\r\n/g, '\n').split('\n').filter((l) => l.trim());

// STAR93: its console's record, after the script ran
const w = spawn(star93, ['JOINTS.CSV', '/RUN', 'U.SCR'], { cwd: work, env: { ...process.env, APPDATA: path.join(work, 'appdata') }, stdio: 'ignore' });
const out = path.join(work, 'OUT.TXT');
const t0 = Date.now();
while (!fs.existsSync(out) && Date.now() - t0 < 30000) await new Promise((r) => setTimeout(r, 200));
await new Promise((r) => setTimeout(r, 300));
w.kill();                                         // (the one this test started)
if (!fs.existsSync(out)) { console.log('FAIL  STAR93 wrote no diary in 30 s'); process.exit(1); }
const rec = fs.readFileSync(out, 'latin1').replace(/\r\n/g, '\n').split('\n');
// the answers: the record's lines that aren't a prompt's, the banner, or the script's own echo
const win = rec.slice(1).filter((l) => l.trim() && !l.startsWith('> '));

let fails = 0;
const n = Math.max(dos.length, win.length);
for (let i = 0; i < n; i++) {
  const ok = dos[i] === win[i];
  if (!ok) fails++;
  console.log(`${ok ? 'ok  ' : 'FAIL'}  ${dos[i] ?? '(none)'}${ok ? '' : `\n        STAR93: ${win[i] ?? '(none)'}`}`);
}
if (dos.length < 20) { console.log(`FAIL  only ${dos.length} answers: the script isn't saying much`); fails++; }
console.log(fails ? `contest: ${fails} difference(s) in ${n} answers` : `contest: all ${n} answers the same in STARSTER and STAR93`);
process.exit(fails ? 1 : 0);
