// STAR93 ready before a click is over -- and no slower than the last release. Its start timed from outside
// (test/starttime.c -- a WinEvent hook for "visible", WaitForInputIdle for "ready", nothing polling it), side by side
// with the STAR93 of the last release, built from the source it was built from, on the same machine in the same
// minute, the runs alternated so that a busy moment falls on both:
//   - ready no later than the release's and an eighth (and 8 ms: a timer's grain), empty and with a data file;
//   - never past 400 ms;
//   - visible no later than ready (it is shown finished, the loop straight after).
// The last release: the newest commit of the sibling repository that publishes it (../starstereo beside this one:
// "built from gentropic/auditable <hash>"), or STARTUP_REF=<commit>. Its STAR93 is built once, in a worktree of its
// own, and kept (build/startup/ref-<hash>.exe). A bare window's start (test/floor.c) is still said, for the record --
// a machine's speed -- but holds nothing: it swings with the machine's state more than STAR93 does, and "twice the
// floor" failed an unchanged program on a morning the floor ran fast. The lower quartiles of 9 runs each.
// Opens windows on the desktop, so all.mjs runs this only with --gui (STARSTEREO_GUI=1).
//   node tools/starstereo/test/startup.mjs        (Windows; node build.mjs first)
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..'), repo = path.join(root, '..', '..');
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

// ---- the last release's STAR93: its source commit, built once ----
let ref = process.env.STARTUP_REF || '';
if (!ref) {
  const site = path.join(repo, '..', 'starstereo');
  try {
    const msg = execFileSync('git', ['log', '-1', '--format=%B'], { cwd: site, encoding: 'utf8' });
    const m = msg.match(/built from gentropic\/auditable ([0-9a-f]{7,40})/);
    if (m) ref = m[1];
  } catch { /* (no sibling repository: said below) */ }
}
if (!ref) { console.log('skip: no last release to time against (../starstereo beside this repository, or STARTUP_REF=<commit>)'); process.exit(0); }
const full = execFileSync('git', ['rev-parse', ref], { cwd: repo, encoding: 'utf8' }).trim();
const refExe = path.join(work, `ref-${full.slice(0, 12)}.exe`);
if (!fs.existsSync(refExe)) {
  const wt = fs.mkdtempSync(path.join(os.tmpdir(), 'star93-ref-'));
  console.log(`building the release's STAR93 (auditable ${full.slice(0, 8)}), once...`);
  try {
    execFileSync('git', ['worktree', 'add', '--detach', wt, full], { cwd: repo, stdio: 'ignore' });
    execFileSync('node', [path.join(wt, 'tools', 'starstereo', 'build.mjs')], { cwd: path.join(wt, 'tools', 'starstereo'), stdio: 'ignore' });
    fs.copyFileSync(path.join(wt, 'tools', 'starstereo', 'build', 'win', 'STAR93.EXE'), refExe);
  } finally {
    try { execFileSync('git', ['worktree', 'remove', '--force', wt], { cwd: repo, stdio: 'ignore' }); } catch { fs.rmSync(wt, { recursive: true, force: true }); }
  }
}

const time = (prog, args = []) => {                     // [visible, ready] of each run
  const out = execFileSync(timer, [prog, '1', ...args], { encoding: 'utf8' });
  const m = out.match(/run 1: visible (-?\d+) ms, ready (\d+) ms/);
  return m ? [Number(m[1]), Number(m[2])] : [NaN, NaN];
};
const lq = (a) => { const s = [...a].sort((x, y) => x - y); return s[s.length >> 2]; };   // (the lower quartile: what the program can do, not what a busy machine made of it)
time(exe); time(refExe); time(floor);                    // (first runs: the files read in, not counted)
const F = [], E = [], D = [], RE = [], RD = [];
for (let r = 0; r < 9; r++) { F.push(time(floor)); RE.push(time(refExe)); E.push(time(exe)); RD.push(time(refExe, [data])); D.push(time(exe, [data])); }
const f = lq(F.map((x) => x[1]));
const ev = lq(E.map((x) => x[0])), er = lq(E.map((x) => x[1])), dv = lq(D.map((x) => x[0])), dr = lq(D.map((x) => x[1]));
const rer = lq(RE.map((x) => x[1])), rdr = lq(RD.map((x) => x[1]));
const lim = (r) => Math.round(r * 1.125 + 8);
let fails = 0;
const check = (what, ok) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}`); if (!ok) fails++; };
console.log(`      (a bare window here and now: ready at ${f} ms; the release: auditable ${full.slice(0, 8)})`);
check(`STAR93, empty: ready ${er} ms beside the release's ${rer} ms -- within ${lim(rer)} ms, and 400`, er <= lim(rer) && er <= 400);
check(`STAR93 with JOINTS.CSV: ready ${dr} ms beside the release's ${rdr} ms -- within ${lim(rdr)} ms, and 400`, dr <= lim(rdr) && dr <= 400);
check(`shown finished: visible no later than ready, both ways (${ev}/${er}, ${dv}/${dr} ms)`, ev > 0 && dv > 0 && ev <= er && dv <= dr);
console.log(fails ? `${fails} failed` : 'all passed');
process.exit(fails ? 1 : 0);
