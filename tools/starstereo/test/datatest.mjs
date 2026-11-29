#!/usr/bin/env node
// The data model's columns, natively: builds test/datatest.c against core/ with clang and runs it.
//   node tools/starstereo/test/datatest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'datatest');
fs.mkdirSync(work, { recursive: true });
const core = path.join(root, 'core');
const sources = ['fixmath.c', 'stereo.c', 'data.c'].map((f) => path.join(core, f));
const exe = path.join(work, process.platform === 'win32' ? 'datatest.exe' : 'datatest');
execFileSync('clang', ['-std=c89', '-O2', '-Wall', '-Wno-deprecated-declarations', '-Wno-long-long', '-I' + core, '-o', exe, path.join(here, 'datatest.c'), ...sources], { stdio: 'inherit' });
try {
  process.stdout.write(execFileSync(exe, [path.join(work, 'log.csv'), path.join(work, 'saved.csv')], { encoding: 'latin1' }));
} catch (e) {
  process.stdout.write(e.stdout || '');
  process.exit(1);
}
