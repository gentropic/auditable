#!/usr/bin/env node
// The engine on an 8086: test/harness.c built as a 16-bit real-mode DOS program (Open Watcom wcl, large model,
// -0 = 8086 instructions only), run in DOSBox (js-dos's emulators, ~/opt/jsdos), its output compared with the
// native build's -- CORDIC tables, directions, projections, eigenvectors, K, the mean, Kamb and 1% counts.
// They must be identical: StarStereo 1.9 (the 16-bit stub) computes what STARSTER and STAR93 compute.
//   node tools/starstereo/test/engine16.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const W = process.env.WATCOM || path.join(os.homedir(), 'opt', 'watcom');
const runDos = path.join(os.homedir(), 'opt', 'jsdos', 'run-dos.mjs');
if (!fs.existsSync(runDos)) { console.log('engine16: skipped (no ~/opt/jsdos/run-dos.mjs)'); process.exit(0); }
const out = path.join(root, 'build', 'engine16'), dos = path.join(out, 'dos');
fs.rmSync(out, { recursive: true, force: true });
fs.mkdirSync(dos, { recursive: true });
const env = { ...process.env, WATCOM: W, INCLUDE: path.join(W, 'h'), PATH: [path.join(W, 'binnt64'), path.join(W, 'binnt'), process.env.PATH].join(path.delimiter) };
execFileSync('wcl', ['-q', '-bt=dos', '-ml', '-0', '-za', '-wx', '-DMAXN=1000L', '-DGMAX=40', `-i=${path.join(root, 'core')}`, '-fe=HARN16.EXE',
  path.join(root, 'test/harness.c'), path.join(root, 'core/stereo.c'), path.join(root, 'core/fixmath.c')], { cwd: dos, env, stdio: 'inherit' });
execFileSync('clang', ['-std=c89', '-O2', '-Wno-long-long', '-o', path.join(out, process.platform === 'win32' ? 'hn.exe' : 'hn'),
  path.join(root, 'test/harness.c'), path.join(root, 'core/stereo.c'), path.join(root, 'core/fixmath.c')], { stdio: 'inherit' });
const planes = fs.readFileSync(path.join(root, 'build', 'identity', 'PLANES.DAT'), 'latin1');
fs.writeFileSync(path.join(dos, 'IN.TXT'), planes);
const native = path.join(out, process.platform === 'win32' ? 'hn.exe' : 'hn');
const trim = (s) => s.replace(/\s+$/, '');
let bad = 0;
for (const [name, cmd, args] of [['cordic', 'HARN16 cordic > O.TXT', ['cordic']], ['200 planes', 'HARN16 data P 40 < IN.TXT > O.TXT', ['data', 'P', '40']]]) {
  const d16 = execFileSync('node', [runDos, dos, cmd, 'O.TXT', '150000'], { maxBuffer: 1 << 26 }).toString('latin1');
  const dn = execFileSync(native, args, { input: planes, maxBuffer: 1 << 26 }).toString('latin1');
  const same = trim(d16) === trim(dn);
  console.log(`${same ? 'ok  ' : 'FAIL'}  ${name}: 8086 build ${same ? '==' : '!='} native (${trim(dn).length} chars)`);
  if (!same) bad++;
}
process.exit(bad ? 1 : 0);
