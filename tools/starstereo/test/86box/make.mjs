#!/usr/bin/env node
// MAKE.MJS -- the benches' little programs, built with Open Watcom into build/86box/: TICK.COM (the DOS bench's clock,
// tick.c), TICKC.COM (the same onto C:\BENCH, tickc.c) and RUNNER.EXE (the Win16 shell that times programs inside
// Windows 3.1, runner.c). bench86.mjs and wfwbench.mjs run this first themselves.
//   node tools/starstereo/test/86box/make.mjs        (WATCOM=<dir>, default ~/opt/watcom, as build.mjs)
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
export const out = path.join(here, '..', '..', 'build', '86box');
const W = process.env.WATCOM || path.join(os.homedir(), 'opt', 'watcom');
const bin = ['binnt64', 'binnt'].map((d) => path.join(W, d));
const env = { ...process.env, WATCOM: W, INCLUDE: [path.join(W, 'h'), path.join(W, 'h', 'win')].join(path.delimiter),
  PATH: [...bin, process.env.PATH].join(path.delimiter) };

export function make() {
  if (!fs.existsSync(path.join(W, 'h'))) throw new Error(`Open Watcom not found at ${W} -- set WATCOM`);
  fs.mkdirSync(out, { recursive: true });
  const wcl = (a) => execFileSync('wcl', ['-q', ...a], { cwd: out, env, stdio: ['ignore', 'pipe', 'inherit'] });
  wcl(['-bt=com', '-mt', '-0', '-os', '-fe=TICK.COM', path.join(here, 'tick.c')]);
  wcl(['-bt=com', '-mt', '-0', '-os', '-fe=TICKC.COM', path.join(here, 'tickc.c')]);
  wcl(['-bt=windows', '-l=windows', '-ms', '-fe=RUNNER.EXE', path.join(here, 'runner.c'), 'toolhelp.lib']);
  return out;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) console.log(`built ${make()}`);
