#!/usr/bin/env node
// STARSTER's build: Open Watcom v2 → 32-bit DOS (the DOS/32A extender bound in), and two gates that fail it:
//   no x87 — every object we compile is disassembled and must hold no floating-point instruction
//   no float runtime — the link map must name none of the C library's floating-point support
// So "Math coprocessor NOT required" is checked on every build, not claimed.
//
//   node tools/starstereo/build.mjs              STARSTER.EXE (+ HARNESS.EXE, the engine's test driver)
//   WATCOM=<dir>  where Open Watcom lives (default ~/opt/watcom)
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const W = process.env.WATCOM || path.join(os.homedir(), 'opt', 'watcom');
if (!fs.existsSync(path.join(W, 'h'))) { console.error(`Open Watcom not found at ${W} — set WATCOM`); process.exit(1); }
const host = process.platform === 'win32' ? ['binnt64', 'binnt'] : ['binl64', 'binl'];
const env = { ...process.env, WATCOM: W, INCLUDE: path.join(W, 'h'),
  PATH: [...host.map((b) => path.join(W, b)), path.join(W, 'binw'), process.env.PATH].join(path.delimiter) };
const run = (cmd, args) => execFileSync(cmd, args, { env, cwd: here, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] });
const out = path.join(here, 'build', 'dos');
fs.mkdirSync(out, { recursive: true });

// -3r 386, register calls · -fpc no x87: floating point would be library calls (and the gates refuse those)
// -za strict C89 · -wx -we every warning, as an error · -ox optimise · -bt=dos the target
const CFLAGS = ['-q', '-bt=dos', '-3r', '-fpc', '-za', '-wx', '-we', '-ox', `-i=${path.join(here, 'core')}`, `-i=${path.join(here, 'dos')}`];
// wdis lines read "003A  0F B6 F1<tabs>movzx<tabs>esi,cl": the mnemonic is the first lowercase word after the
// tabs, and every x87 one starts with f (fld, fstp, fninit…), plus wait
const X87 = /^\s*[0-9A-F]{4,8}\s+[0-9A-F ]+\t+(f[a-z0-9]*|wait)\b/;

function compile(src) {
  const obj = path.join(out, path.basename(src, '.c') + '.obj');
  run('wcc386', [...CFLAGS, `-fo=${obj}`, path.join(here, src)]);
  const dis = run('wdis', [obj]);
  const hit = dis.split('\n').find((l) => X87.test(l));
  if (hit) throw new Error(`${src}: an x87 instruction — ${hit.trim()}`);
  return obj;
}
function link(name, objs) {
  const exe = path.join(out, name), map = exe.replace(/\.EXE$/i, '.map');
  run('wlink', ['op', 'q', 'system', 'dos32a', 'name', exe, 'op', `map=${map}`, ...objs.flatMap((o) => ['file', o])]);
  const bad = floatRuntime(map);
  if (bad) throw new Error(`${name}: the floating-point runtime was linked — ${bad}`);
  return exe;
}
// what Watcom's C library links once anything uses floating point (found by diffing the maps of a probe that
// prints a double and one that prints a long): _fltused_, the FPE exception code, the long-double conversions,
// the %e/%f/%g formatter. (Not ___FPE_handler: that is a pointer slot in the startup's data, linked by everyone;
// a float-free link takes noefgfmt.c, the formatter's stub.)
const FLOAT_RT = /\b(_fltused_|__FPE_exception_|__FLDA|__setEFGfmt_|__cvtld_|__LDcvt_|__iLDFD|__Strtold_)\b/;
function floatRuntime(map) { const l = fs.readFileSync(map, 'utf8').split('\n').find((x) => FLOAT_RT.test(x)); return l ? l.trim() : null; }

// the gate checks itself: a program that does use a double must trip it
{
  const probe = path.join(out, 'fpprobe.c');
  fs.writeFileSync(probe, '#include <stdio.h>\nint main(void) { double a = 2.5; printf("%f\\n", a * 3); return 0; }\n');
  run('wcc386', ['-q', '-bt=dos', '-3r', '-fpc', `-fo=${path.join(out, 'fpprobe.obj')}`, probe]);
  run('wlink', ['op', 'q', 'system', 'dos32a', 'name', path.join(out, 'FPPROBE.EXE'), 'op', `map=${path.join(out, 'fpprobe.map')}`, 'file', path.join(out, 'fpprobe.obj')]);
  if (!floatRuntime(path.join(out, 'fpprobe.map'))) throw new Error('the float-runtime gate no longer sees floating point (did the library change?)');
}

const core = ['core/fixmath.c', 'core/stereo.c'].map(compile);
const harness = link('HARNESS.EXE', [...core, compile('test/harness.c')]);
const built = [harness];
{
  const app = ['core/data.c', 'core/net.c', 'dos/gfx.c', 'dos/font8x8.c', 'dos/vga.c', 'dos/view.c', 'dos/ui.c', 'dos/browse.c', 'dos/table.c', 'dos/starster.c'].map(compile);
  built.push(link('STARSTER.EXE', [...core, ...app]));
}
// MORE.COM: DOSBox's shell has no pager. A 16-bit .COM (tiny model) -- a pager needs no extender
{
  const obj = path.join(out, 'more.obj'), com = path.join(out, 'MORE.COM');
  // wcl: the tiny model is the small one linked as a .COM with its own startup, which the driver arranges
  run('wcl', ['-q', '-bt=com', '-mt', '-0', '-os', '-za', '-wx', '-we', `-fo=${obj}`, `-fe=${com}`, `-fm=${com.replace(/\.COM$/, '.map')}`, path.join(here, 'dos/more.c')]);
  const hit = run('wdis', [obj]).split('\n').find((l) => X87.test(l));
  if (hit) throw new Error(`more.c: an x87 instruction — ${hit.trim()}`);
  if (floatRuntime(com.replace(/\.COM$/, '.map'))) throw new Error('MORE.COM: the floating-point runtime was linked');
  built.push(com);
}
for (const f of built) console.log(`built ${path.relative(here, f)} (${(fs.statSync(f).size / 1024).toFixed(1)} KB) — no x87, no float runtime`);
