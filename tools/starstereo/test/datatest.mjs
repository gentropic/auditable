#!/usr/bin/env node
// The data model (columns, undo), natively: builds test/datatest.c against core/ with clang and runs it.
//   node tools/starstereo/test/datatest.mjs           the checks
//   node tools/starstereo/test/datatest.mjs --asan    ... under AddressSanitizer (use-after-free, overflows)
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const asan = process.argv.includes('--asan');
const work = path.join(root, 'build', 'datatest');
fs.mkdirSync(work, { recursive: true });
const core = path.join(root, 'core');
const sources = ['fixmath.c', 'stereo.c', 'data.c', 'edit.c', 'entry.c', 'select.c', 'expr.c', 'net.c', 'doc.c', 'ssd.c', 'ocore.c', 'ocdata.c', 'geom.c', 'layerops.c', 'geotool.c', 'stats.c', 'sets.c', 'statdata.c', 'fault.c', 'kin.c', 'rose.c', 'unc.c', 'report.c', 'mdrtf.c', 'export.c', 'deflate.c', 'ttf.c', 'srgb.c', 'lattice.c', 'result.c', 'fileio.c', 'dec.c', 'gcs_val.c', 'gcs_parse.c', 'gcs_run.c', 'gcs_lib.c', 'gcs_ss.c'].map((f) => path.join(core, f));
const exe = path.join(work, (asan ? 'datatest-asan' : 'datatest') + (process.platform === 'win32' ? '.exe' : ''));
execFileSync('clang', ['-std=c89', asan ? '-O1' : '-O2', ...(asan ? ['-g', '-fsanitize=address'] : []), '-Wall', '-Wno-deprecated-declarations', '-Wno-long-long',
  '-I' + core, '-o', exe, path.join(here, 'datatest.c'), ...sources], { stdio: 'inherit' });
const env = { ...process.env };
if (asan && process.platform === 'win32') {          // the sanitizer's runtime DLL lives beside clang's own libraries
  const llvm = path.dirname(path.dirname(execFileSync('where', ['clang'], { encoding: 'utf8' }).split(/\r?\n/)[0]));
  const ver = fs.readdirSync(path.join(llvm, 'lib', 'clang'))[0];
  env.PATH = path.join(llvm, 'lib', 'clang', ver, 'lib', 'windows') + path.delimiter + env.PATH;
}
try {
  process.stdout.write(execFileSync(exe, [path.join(work, 'log.csv'), path.join(work, 'saved.csv')], { encoding: 'latin1', env, cwd: work }));   // (its scratch files land in build/, not wherever it was run from)
} catch (e) {
  process.stdout.write((e.stdout || '') + (e.stderr || ''));
  process.exit(1);
}
