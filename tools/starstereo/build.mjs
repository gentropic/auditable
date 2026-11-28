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
  const app = ['core/data.c', 'core/net.c', 'core/doc.c', 'core/export.c', 'dos/gfx.c', 'dos/font8x8.c', 'dos/vga.c', 'dos/view.c', 'dos/ui.c', 'dos/browse.c', 'dos/table.c', 'dos/starster.c'].map(compile);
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

// ---- StarStereo 93 for Windows: STAR93.EXE, one 32-bit program for Windows 3.1 + Win32s and every Windows after.
// The shared engine is compiled again for it (strict C89, the same x87 gate); main.c needs windows.h's extensions.
// Linked for subsystem version 3.10, relocations kept (Win32s loads programs wherever it can), and two more gates:
//   imports — every function STAR93.EXE imports must be one Win32s exports (else Windows 3.1 won't load it at
//             all). Checked against the export names taken from the Win32s 1.30c DLLs, when they are on this
//             machine (WIN32S_EXPORTS, default ~/Documents/retro-pc/work/win32s/exports.txt; never in the repo)
//   stubs   — and none of the functions Win32s exports but doesn't implement (threads, Unicode, ...)
{
  const wout = path.join(here, 'build', 'win');
  fs.mkdirSync(wout, { recursive: true });
  const WFLAGS = ['-q', '-bt=nt', '-3r', '-fpc', '-wx', '-we', '-ox', `-i=${path.join(W, 'h')}`, `-i=${path.join(W, 'h', 'nt')}`,
    `-i=${path.join(here, 'core')}`, `-i=${path.join(here, 'win')}`];
  const wcompile = (src, strict) => {
    const obj = path.join(wout, path.basename(src, '.c') + '.obj');
    run('wcc386', [...WFLAGS, ...(strict ? ['-za'] : []), `-fo=${obj}`, path.join(here, src)]);
    const hit = run('wdis', [obj]).split('\n').find((l) => X87.test(l));
    if (hit) throw new Error(`${src} (Windows): an x87 instruction — ${hit.trim()}`);
    return obj;
  };
  const objs = [...['core/fixmath.c', 'core/stereo.c', 'core/data.c', 'core/net.c', 'core/doc.c', 'core/export.c'].map((s) => wcompile(s, true)), wcompile('win/main.c', false)];
  const { makeIcon } = await import('./win/icon.mjs');
  fs.writeFileSync(path.join(wout, 'star93.ico'), makeIcon());
  const res = path.join(wout, 'star93.res');
  run('wrc', ['-q', '-r', '-bt=nt', `-i=${path.join(W, 'h')}`, `-i=${path.join(W, 'h', 'nt')}`, `-i=${path.join(here, 'win')}`, `-i=${wout}`, `-fo=${res}`, path.join(here, 'win', 'star93.rc')]);
  const exe = path.join(wout, 'STAR93.EXE'), map = path.join(wout, 'star93.map');
  run('wlink', ['op', 'q', 'system', 'nt_win', 'name', exe, 'op', `map=${map}`, 'runtime', 'windows=3.10', 'op', `resource=${res}`,
    ...objs.flatMap((o) => ['file', o]), 'library', 'comdlg32.lib']);
  const bad = floatRuntime(map);
  if (bad) throw new Error(`STAR93.EXE: the floating-point runtime was linked — ${bad}`);
  // the imports, as wdump -a lists them: "DLL name = <KERNEL32.DLL>", then "  0000E464   1   CloseHandle" rows
  const imports = [];
  let dll = null;
  for (const l of run('wdump', ['-a', exe]).split('\n')) {
    const d = l.match(/DLL name = <([^>]+)>/);
    if (d) { dll = d[1].toUpperCase(); continue; }
    const f = l.match(/^\s+[0-9A-F]{8}\s+\d+\s+([A-Za-z_][A-Za-z0-9_]*)\s*$/);
    if (dll && f) imports.push([dll, f[1]]);
  }
  fs.writeFileSync(path.join(wout, 'imports.txt'), imports.map((x) => x.join(' ')).join('\n') + '\n');
  // Win32s exports these but doesn't implement them: a program that calls one fails on 3.1 only. (Watcom's own C
  // runtime imports a few Unicode ...W functions and calls them only where Windows has them: listed, not refused.)
  const STUBS = /^(CreateThread|ExitThread|TerminateThread|SuspendThread|ResumeThread|CreateEnhMetaFileA|CloseEnhMetaFile|PlayEnhMetaFile|SetEnhMetaFileBits|GetEnhMetaFileBits)$/;
  const stub = imports.find(([, f]) => STUBS.test(f));
  if (stub) throw new Error(`STAR93.EXE imports ${stub[1]}, which Win32s does not implement`);
  const wide = imports.filter(([, f]) => /[a-z]W$/.test(f)).map(([, f]) => f);
  const expFile = process.env.WIN32S_EXPORTS || path.join(os.homedir(), 'Documents', 'retro-pc', 'work', 'win32s', 'exports.txt');
  let note = 'imports not checked against Win32s (no export list on this machine)';
  if (fs.existsSync(expFile)) {
    const have = new Set(fs.readFileSync(expFile, 'utf8').split(/\r?\n/).map((l) => l.split(' ')[1]).filter(Boolean));
    const missing = imports.filter(([, f]) => !have.has(f));
    if (missing.length) throw new Error(`STAR93.EXE imports what Win32s 1.30c doesn't export: ${missing.map((x) => x.join(' ')).join(', ')}`);
    note = `all ${imports.length} imports exported by Win32s 1.30c` + (wide.length ? ` (the C runtime's Unicode ones: ${wide.join(', ')})` : '');
  }
  if (!imports.length) throw new Error('STAR93.EXE: no imports read (did wdump change its format?)');
  console.log(`built ${path.relative(here, exe)} (${(fs.statSync(exe).size / 1024).toFixed(1)} KB) — no x87, no float runtime; ${note}`);
}
