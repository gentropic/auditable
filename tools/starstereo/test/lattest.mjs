#!/usr/bin/env node
// The lattice the contours are counted on (core/lattice.c), checked as a mesh: test/lattest.c built natively with
// clang and run -- Delaunay on every inside edge, every edge paired, the rim whole, Euler's count, the nodes evenly
// spread, for sizes 500 to 16 000.
//   node tools/starstereo/test/lattest.mjs
import fs from 'node:fs';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'lattest');
fs.mkdirSync(work, { recursive: true });
const core = path.join(root, 'core');
const exe = path.join(work, process.platform === 'win32' ? 'lattest.exe' : 'lattest');
execFileSync('clang', ['-std=c99', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'lattest.c'),
  ...['lattice.c', 'stereo.c', 'fixmath.c'].map((f) => path.join(core, f))], { stdio: 'inherit' });
try { process.stdout.write(execFileSync(exe, { encoding: 'utf8' })); }
catch (e) { process.stdout.write(e.stdout || ''); process.exit(1); }
