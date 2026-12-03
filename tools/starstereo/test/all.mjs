#!/usr/bin/env node
// ALL.MJS -- every test suite, one summary. Each test/*.mjs is a suite unless it is one of the tools beside them
// (epson, faultgen, pcx2png); a suite added later is run without being listed here, so none can be forgotten. A suite
// passes when it exits 0 and prints no FAIL line; it is skipped when it says so itself (a suite that needs DOSBox,
// Ghostscript or veraPDF skips where they aren't), or when this file knows it can't run here (STAR93 is Windows'; GCS's
// decimal oracle needs Python). Builds the editions first (node build.mjs) on Windows, where the toolchain is.
//   node tools/starstereo/test/all.mjs                 everything
//   node tools/starstereo/test/all.mjs --no-build      without building first
//   node tools/starstereo/test/all.mjs --quick         without the slow ones (DOS emulation, the decimal oracle)
//   node tools/starstereo/test/all.mjs cmdtest gcstest only these (names without .mjs)
//   node tools/starstereo/test/all.mjs --gui           also the checks that open windows (countcancel, tableclip.ps1, scriptsmenu.ps1, turnlive.ps1, tablewheel.ps1, dpichange.ps1, savepic.ps1: its dialog takes the focus)
import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const args = process.argv.slice(2);
const flag = (f) => args.includes(f);
const only = args.filter((a) => !a.startsWith('--'));
const win = process.platform === 'win32';
if (flag('--gui')) process.env.STARSTEREO_GUI = '1';                    // (the suites that open windows: countcancel)

const TOOLS = new Set(['all', 'epson', 'faultgen', 'pcx2png']);       // beside the suites, not suites
const SLOW = new Set(['engine16', 'modtest', 'dectest']);
const FIRST = ['identity'];                                               // builds the native STAR30 others reuse
const on = (cmd) => spawnSync(cmd, ['--version'], { stdio: 'ignore', shell: false }).status === 0;
const star93 = path.join(root, 'build', 'win', 'STAR93.EXE');
const NEEDS = {                                                           // what this file knows a suite needs
  contest: () => (!win ? 'STAR93 runs on Windows' : !fs.existsSync(star93) ? 'no build/win/STAR93.EXE' : null),
  pdftest: () => (!win ? 'STAR93 runs on Windows' : !fs.existsSync(star93) ? 'no build/win/STAR93.EXE' : null),
  dectest: () => (on('python') ? null : 'no python on PATH'),
};

const results = [];
const line = (name, state, secs, note = '') =>
  console.log(`${state.padEnd(4)}  ${name.padEnd(12)} ${secs.toFixed(1).padStart(6)} s  ${note}`.trimEnd());

function run(name, cmd, cmdArgs) {
  const t0 = Date.now();
  const r = spawnSync(cmd, cmdArgs, { cwd: root, encoding: 'utf8', maxBuffer: 1 << 28, env: process.env });
  const secs = (Date.now() - t0) / 1000;
  const out = `${r.stdout || ''}${r.stderr || ''}`;
  const lines = out.split(/\r?\n/).filter((l) => l.trim());
  const fails = lines.filter((l) => /^\s*FAIL\b/.test(l));
  const skippedWhole = r.status === 0 && lines.length > 0 && lines.length <= 2 && lines.some((l) => /\bskip(ped)?\b/i.test(l));
  const partly = lines.filter((l) => /^\s*skip\b/.test(l)).map((l) => l.replace(/^\s*skip:?\s*/, '').split(':')[0].trim());
  let state, note;
  if (r.error) { state = 'FAIL'; note = r.error.message; }
  else if (r.status !== 0 || fails.length) { state = 'FAIL'; note = fails.length ? `${fails.length} FAIL line(s)` : `exit ${r.status}`; }
  else if (skippedWhole) { state = 'skip'; note = lines.join(' ').replace(/\s+/g, ' ').slice(0, 90); }
  else { const said = (r.stdout || '').split(/\r?\n/).filter((l) => l.trim() && !/warning|^\s*\||^\s*\^|generated\.|--trace-warnings/.test(l));
    state = 'ok'; note = (said[said.length - 1] || '').replace(/^\s*/, '').slice(0, 90) + (partly.length ? `  (skipped: ${[...new Set(partly)].join(', ')})` : ''); }
  results.push({ name, state, secs, out });
  line(name, state, secs, note);
}

// the editions first, where they can be built
if (!flag('--no-build') && win && !only.length) run('build', process.execPath, [path.join(root, 'build.mjs')]);
else if (!flag('--no-build') && !only.length) { results.push({ name: 'build', state: 'skip', secs: 0 }); line('build', 'skip', 0, 'the editions are built on Windows (Open Watcom)'); }

let suites = fs.readdirSync(here).filter((f) => f.endsWith('.mjs')).map((f) => f.slice(0, -4)).filter((n) => !TOOLS.has(n));
suites.sort((a, b) => (FIRST.includes(b) - FIRST.includes(a)) || a.localeCompare(b));
if (only.length) {
  const unknown = only.filter((n) => !suites.includes(n));
  if (unknown.length) { console.log(`no such suite: ${unknown.join(', ')}`); process.exit(2); }
  suites = suites.filter((n) => only.includes(n));
}
for (const name of suites) {
  if (flag('--quick') && SLOW.has(name)) { results.push({ name, state: 'skip', secs: 0 }); line(name, 'skip', 0, '--quick'); continue; }
  const why = NEEDS[name] && NEEDS[name]();
  if (why) { results.push({ name, state: 'skip', secs: 0 }); line(name, 'skip', 0, why); continue; }
  run(name, process.execPath, [path.join(here, `${name}.mjs`)]);
}
if (flag('--gui')) {
  if (!win) line('tableclip', 'skip', 0, 'drives the Windows desktop');
  else run('tableclip', 'pwsh', ['-NoProfile', '-File', path.join(here, 'tableclip.ps1'), '-Exe', star93, '-Dir', path.join(root, 'build', 'cmdtest')]);
  if (!win) line('scriptsmenu', 'skip', 0, 'drives the Windows desktop');
  else run('scriptsmenu', 'pwsh', ['-NoProfile', '-File', path.join(here, 'scriptsmenu.ps1'), '-Exe', star93, '-Repo', root, '-Work', path.join(root, 'build', 'scriptsmenu')]);
  if (!win) line('tablewheel', 'skip', 0, 'drives the Windows desktop');
  else run('tablewheel', 'pwsh', ['-NoProfile', '-File', path.join(here, 'tablewheel.ps1'), '-Exe', star93, '-Data', path.join(root, 'build', 'cmdtest', 'JOINTS.CSV')]);
  if (!win) line('dpichange', 'skip', 0, 'drives the Windows desktop');
  else run('dpichange', 'pwsh', ['-NoProfile', '-File', path.join(here, 'dpichange.ps1'), '-Exe', star93, '-Dir', path.join(root, 'build', 'cmdtest')]);
  if (!win) line('turnlive', 'skip', 0, 'drives the Windows desktop');
  else run('turnlive', 'pwsh', ['-NoProfile', '-File', path.join(here, 'turnlive.ps1'), '-Exe', star93, '-Data', path.join(root, 'build', 'cmdtest', 'JOINTS.CSV'), '-Work', path.join(root, 'build', 'turnlive')]);
  if (!win) line('savepic', 'skip', 0, 'drives the Windows desktop');
  else run('savepic', 'pwsh', ['-NoProfile', '-File', path.join(here, 'savepic.ps1'), '-Exe', star93, '-Data', path.join(root, 'build', 'cmdtest', 'JOINTS.CSV'), '-Work', path.join(root, 'build', 'savepic')]);
}

// the summary, and each failure's output in full
const n = (s) => results.filter((r) => r.state === s).length;
const total = results.reduce((t, r) => t + r.secs, 0);
console.log(`\n${n('ok')} passed, ${n('FAIL')} failed, ${n('skip')} skipped -- ${(total / 60).toFixed(1)} min`);
for (const r of results.filter((r) => r.state === 'FAIL')) {
  console.log(`\n==== ${r.name} ====`);
  console.log(r.out.split(/\r?\n/).filter((l) => !/^\s*ok\b/.test(l)).slice(-60).join('\n'));
}
process.exit(n('FAIL') ? 1 : 0);
