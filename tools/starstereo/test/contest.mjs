#!/usr/bin/env node
// STAR93's console and STAR30 speak one language (core/command.c, core/cmdline.c): the same script, run through
// both -- STAR30 on a native build (`/RUN script /BATCH`, as cmdtest.mjs does), STAR93.EXE itself (`/RUN script`,
// the console's record written by `diary`) -- must give the same answers, line for line. The script keeps to
// commands that answer in a line (an account goes to a tab in STAR93, to the screen in STAR30).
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
const exe = path.join(work, 'star30.exe');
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

// STAR30: each line's answer printed (nothing for a line that has none)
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
// (the diary goes on after it is asked for -- MATLAB's: the record compared is the one it found, up to its own line)
const upto = (ls) => { const k = ls.findIndex((l) => l.startsWith('> diary')); return k >= 0 ? ls.slice(0, k) : ls; };
const rec = upto(fs.readFileSync(out, 'utf8').replace(/\r\n/g, '\n').split('\n'));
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

// ---- GCS 1: one script, both programs -- the language's own scripts (test/gcs), then the commands' twins, which
// answer in values. STAR93's record is UTF-8 on NT, as STAR30 writes it: compared letter for letter ----
const G = path.join(here, 'gcs');
const body = (f) => fs.readFileSync(path.join(G, f), 'utf8').split(/\r?\n/).filter((l) => !/^\s*gcs 1\s*$/.test(l)).join('\n');
const GSCRIPT = ['gcs 1', body('values.gcs'), body('control.gcs'), body('geology.gcs'), body('random.gcs'),
  'st = stats()', 'print st.n, st.s1, st.s3, st.k, st.shape, st.mean, st.r, st.c',
  'f = fisher()', 'print f.kappa, f.mean, f.a95, f.t63',
  'k = kinematic(plane"135/60", 30, 20)', 'print k.planar, k.topple, k.wedge, k.planar_pct',
  't = rows()', 'print len(t), t[3].attitude, mean(t.dip), sd(t.dipdir)',
  'print len(rose(10)), layers[0].planes, figures()[0].name',
  'sets auto', 'for each s in sets()', '  print s.number, s.pole, s.plane, s.count, s.kappa, s.share', 'next',
  'select dip > {50 + 10}', 'contour kamb', 'net wulff'].join('\n');
fs.writeFileSync(path.join(work, 'G.GCS'), GSCRIPT + '\n');
fs.writeFileSync(path.join(work, 'H.GCS'), GSCRIPT + '\ndiary "OUT2.TXT"\n');
// (the run's warnings come after its last line, so after STAR93's diary: left out here, compared in the /PIPE session below)
const gdos = execFileSync(exe, ['JOINTS.CSV', '/RUN', 'G.GCS', '/BATCH'], { cwd: work, encoding: 'utf8' })
  .replace(/\r\n/g, '\n').split('\n').filter((l) => l.trim() && !l.startsWith('warning: '));
const w2 = spawn(star93, ['JOINTS.CSV', '/RUN', 'H.GCS'], { cwd: work, env: { ...process.env, APPDATA: path.join(work, 'appdata2') }, stdio: 'ignore' });
fs.mkdirSync(path.join(work, 'appdata2'), { recursive: true });
const out2 = path.join(work, 'OUT2.TXT');
const t1 = Date.now();
while (!fs.existsSync(out2) && Date.now() - t1 < 60000) await new Promise((r) => setTimeout(r, 200));
await new Promise((r) => setTimeout(r, 300));
w2.kill();
if (!fs.existsSync(out2)) { console.log('FAIL  STAR93 wrote no diary for the GCS script in 60 s'); process.exit(1); }
const gwin = upto(fs.readFileSync(out2, 'utf8').replace(/\r\n/g, '\n').split('\n')).slice(1).filter((l) => l.trim() && !l.startsWith('> '));
const gn = Math.max(gdos.length, gwin.length);
let gf = 0;
for (let i = 0; i < gn; i++) {
  const ok = gdos[i] === gwin[i];
  if (!ok) { gf++; console.log(`FAIL  GCS: ${gdos[i] ?? '(none)'}\n        STAR93: ${gwin[i] ?? '(none)'}`); }
}
console.log(`${gf ? 'FAIL' : 'ok  '}  GCS 1: ${gn - gf} of ${gn} lines the same in STAR30 and STAR93`);
if (gdos.length < 50) { console.log(`FAIL  the GCS script said only ${gdos.length} lines`); gf++; }
fails += gf;

// ---- /PIPE: one session, both programs -- commands, ? values, a refusal, sets, a GCS script, quit ----
{
  const { spawnSync } = await import('node:child_process');
  fs.writeFileSync(path.join(work, 'P.GCS'), 'gcs 1\nfor each s in sets()\n  print s.number, s.plane, s.count\nnext\nprint "ok"\nprint "error: not one"\nprint ".dot"\n');
  fs.writeFileSync(path.join(work, 'W.GCS'), 'gcs 1\nprint 0 / 0, 1 / 0, 1e384 * 10\n');   // (the run's warnings, as it ends)
  const input = ['net wulff', '? angle(plane"120/35", plane"300/40")', '? ".dot"', 'frob', 'sets auto', 'run P.GCS', 'run W.GCS', 'select dip > 60',
    'kinematic 135/60', 'add 045/30', 'list', 'quit'].join('\r\n') + '\r\n';
  const p30 = spawnSync(exe, ['JOINTS.CSV', '/PIPE'], { cwd: work, input, encoding: 'utf8' }).stdout.replace(/\r\n/g, '\n');
  fs.mkdirSync(path.join(work, 'appdata3'), { recursive: true });
  const p93 = spawnSync(star93, ['JOINTS.CSV', '/PIPE'], { cwd: work, input, encoding: 'utf8', timeout: 60000, env: { ...process.env, APPDATA: path.join(work, 'appdata3') } }).stdout.replace(/\r\n/g, '\n');
  // the same session with the switch written -PIPE (what a Unix-style shell on Windows needs: it makes /PIPE a path)
  const d30 = spawnSync(exe, ['JOINTS.CSV', '-PIPE'], { cwd: work, input, encoding: 'utf8' }).stdout.replace(/\r\n/g, '\n');
  const d93 = spawnSync(star93, ['JOINTS.CSV', '-PIPE'], { cwd: work, input, encoding: 'utf8', timeout: 60000, env: { ...process.env, APPDATA: path.join(work, 'appdata3') } }).stdout.replace(/\r\n/g, '\n');
  if (d30 !== p30 || d93 !== p93) { fails++; console.log(`FAIL  -PIPE: not the session /PIPE gives (STAR30 ${d30 === p30 ? 'same' : 'differs'}, STAR93 ${d93 === p93 ? 'same' : 'differs'})`); }
  else console.log('ok    -PIPE: the same session as /PIPE, from both');
  const ok = p30 === p93 && (p30.match(/^ok$/gm) || []).length >= 8 && (p30.match(/^warning: /gm) || []).length === 3;
  if (!ok) {
    fails++;
    const a = p30.split('\n'), b = p93.split('\n');
    let k = 0; while (k < a.length && a[k] === b[k]) k++;
    console.log(`FAIL  /PIPE: first difference at line ${k + 1}\n        STAR30: ${a[k]}\n        STAR93: ${b[k]}`);
  } else console.log(`ok    /PIPE: a session of ${input.split('\n').length - 1} lines, ${p30.split('\n').length - 1} lines back, the same from STAR30 and STAR93`);
}
// ---- the examples that make their own data (docs/manual/scripts): one seed, the same planes -- each run in both, in a
// folder of its own, the same lines printed and the same CSVs written byte for byte; and each finds again what it made ----
{
  const { spawnSync } = await import('node:child_process');
  const EX = [
    { f: 'KAPPA.GCS', args: 'n=150 mean=120/50', found: (o) => [...o.matchAll(/kappa (\d+), counted ([\d.]+)/g)].every((m) => Math.abs(m[2] / m[1] - 1) < 0.25) },
    { f: 'FOLDAXIS.GCS', args: 'axis=15->075 limbs=50 n=120 kappa=60', found: (o) => { const m = o.match(/-- ([\d.]+) degrees apart/); return m && +m[1] < 5; } },
    { f: 'MIXSETS.GCS', args: '',   // (no values: a pipe runs it on its defaults, never a form no one answers)
      found: (o) => (o.match(/^found: J\d/gm) || []).length === 3 },
    { f: 'SAMPLE.GCS', args: 'kappa=30', found: (o) => { const a = [...o.matchAll(/planes: a95 ([\d.]+)/g)].map((m) => +m[1]); return a.length === 4 && a.every((x, i) => !i || x < a[i - 1]); } },
  ];
  for (const e of EX) {
    const outs = [];
    for (const [who, prog] of [['30', exe], ['93', star93]]) {
      const d = path.join(work, 'ex' + who + '-' + e.f.replace('.GCS', ''));
      fs.rmSync(d, { recursive: true, force: true }); fs.mkdirSync(path.join(d, 'appdata'), { recursive: true });
      fs.copyFileSync(path.join(here, '..', 'docs', 'manual', 'scripts', e.f), path.join(d, e.f));
      const r = spawnSync(prog, ['/PIPE'], { cwd: d, input: `run ${e.f} ${e.args}\r\nquit\r\n`, encoding: 'utf8', timeout: 120000, env: { ...process.env, APPDATA: path.join(d, 'appdata') } });
      const csv = fs.readdirSync(d).filter((x) => /\.CSV$/i.test(x)).sort().map((x) => x + ':' + fs.readFileSync(path.join(d, x)).toString('base64')).join('|');
      outs.push({ out: (r.stdout || '').replace(/\r\n/g, '\n'), csv });
    }
    const same = outs[0].out === outs[1].out && outs[0].csv === outs[1].csv;   // (a script may write no CSV: new_layer)
    const ok = same && !/^error: /m.test(outs[0].out) && e.found(outs[0].out);
    if (!ok) { fails++; console.log(`FAIL  ${e.f}: ${!same ? 'STAR30 and STAR93 differ' : 'ran, but didn\'t find again what it made'}\n${outs[0].out.split('\n').slice(0, 8).map((l) => '        ' + l).join('\n')}`); }
    else console.log(`ok    ${e.f}: the same planes and lines from both (${outs[0].csv ? outs[0].csv.split("|").length + " CSV" + (outs[0].csv.split("|").length > 1 ? "s" : "") : "no CSV: new_layer"}), and what it made found again`);
  }
}
console.log(fails ? `contest: ${fails} difference(s)` : `contest: all ${n} answers, and the GCS script's ${gn} lines, the same in STAR30 and STAR93`);
process.exit(fails ? 1 : 0);
