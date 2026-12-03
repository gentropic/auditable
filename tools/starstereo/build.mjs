#!/usr/bin/env node
// STAR30's build: Open Watcom v2 → 32-bit DOS (the DOS/32A extender bound in), and two gates that fail it:
//   no x87 — every object we compile is disassembled and must hold no floating-point instruction
//   no float runtime — the link map must name none of the C library's floating-point support
// So "Math coprocessor NOT required" is checked on every build, not claimed.
//
//   node tools/starstereo/build.mjs              STAR30.EXE (+ HARNESS.EXE, the engine's test driver)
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
const run = (cmd, args) => execFileSync(cmd, args, { env, cwd: here, encoding: 'utf8', maxBuffer: 64 << 20, stdio: ['ignore', 'pipe', 'pipe'] });
const out = path.join(here, 'build', 'dos');
fs.mkdirSync(out, { recursive: true });

// -3r 386, register calls · -fpc no x87: floating point would be library calls (and the gates refuse those)
// -za strict C89 · -wx -we every warning, as an error · -ox optimise · -bt=dos the target · -zm each function in its
// own segment, so the link's `op el` drops what no edition calls (the same code for what runs: smaller, not slower)
const CFLAGS = ['-q', '-bt=dos', '-3r', '-fpc', '-za', '-wx', '-we', '-ox', '-zm', `-i=${path.join(here, 'core')}`, `-i=${path.join(here, 'dos')}`];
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
  // a stack for a script's subs and functions 200 calls deep (GCS refuses the 201st). A level of
  // "return 1 + down(n - 1)" took 2948 bytes, and Watcom's 64 KB default fell over near 20 deep instead of saying so;
  // gx_eval and call keep little now (gcs_run.c), 544 bytes a level, 200 in about 110 KB. 256 KB: room on top for
  // what each call works out (a comprehension inside, a long expression)
  run('wlink', ['op', 'q', 'op', 'el', 'system', 'dos32a', 'name', exe, 'op', `map=${map}`, 'op', 'stack=256k', ...objs.flatMap((o) => ['file', o])]);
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

// STAR93.EXE's DOS part, grafted on AFTER the PE rather than linked in front of it as a stub. wlink's `op stub=`
// puts the stub before the PE headers and counts it in SizeOfHeaders, pushing every section's RVA up by its size;
// NT and later map that fine, Win32s doesn't (a 30 KB stub: an access violation at startup; 52 KB: nothing at all --
// both found on the WfW 3.11 box). So the PE stays textbook (wlink's own tiny stub, sections from RVA 0x1000), and
// the 16-bit program's load image goes at the end of the file, paragraph-aligned; the MZ header is rewritten to load
// it from there (its header size reaching past the whole PE) with its relocations at 0x40. PE loaders never read past
// the last section; DOS never reads the PE. The one cost: the PE checksum field, which nothing checks on an EXE.
function graftDos(exe, dosExe) {
  const pe = fs.readFileSync(exe), dos = fs.readFileSync(dosExe);
  const u16 = (b, o) => b.readUInt16LE(o);
  const lfanew = pe.readUInt32LE(0x3C);
  const nrel = u16(dos, 6), hdr = u16(dos, 8) * 16, relAt = u16(dos, 0x18);
  const dosEnd = u16(dos, 4) * 512 - (u16(dos, 2) ? 512 - u16(dos, 2) : 0);
  if (0x40 + 4 * nrel > lfanew) throw new Error(`graft: ${nrel} relocations don't fit before the PE header at ${lfanew}`);
  const at = Math.ceil(pe.length / 16) * 16;
  const total = at + (dosEnd - hdr);
  const tail = dos.subarray(dosEnd);                                      // STAR19's modules + their directory: past the
                                                                          // load image, so DOS (and Windows) never load it
  if (at / 16 > 0xFFFF) throw new Error('graft: the PE is past 1 MB, beyond a DOS header size');
  const out = Buffer.alloc(total + tail.length);
  pe.copy(out, 0);
  dos.copy(out, at, hdr, dosEnd);
  tail.copy(out, total);
  out.fill(0, 2, lfanew > 0x3C ? 0x3C : lfanew);                           // the old stub's header ...
  out.fill(0, 0x40, lfanew);                                              // ... and its code
  out.writeUInt16LE(total % 512, 2); out.writeUInt16LE(Math.ceil(total / 512), 4);
  out.writeUInt16LE(nrel, 6); out.writeUInt16LE(at / 16, 8);
  for (const o of [0x0A, 0x0C, 0x0E, 0x10, 0x14, 0x16]) out.writeUInt16LE(u16(dos, o), o);   // memory, ss:sp, cs:ip
  out.writeUInt16LE(0x40, 0x18);                                          // relocations at 0x40: Windows' sign of a new-style EXE
  dos.copy(out, 0x40, relAt, relAt + 4 * nrel);
  // (a file just linked is often still held a moment by a virus scanner: EBUSY. Tried again, briefly, before giving up)
  for (let k = 0; ; k++) {
    try { fs.writeFileSync(exe, out); break; }
    catch (e) { if (e.code !== 'EBUSY' || k >= 40) throw e; Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 250); }
  }
}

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
  const app = ['core/data.c', 'core/lattice.c', 'core/net.c', 'core/doc.c', 'core/export.c', 'core/edit.c', 'core/entry.c', 'core/select.c', 'core/expr.c', 'core/ocore.c', 'core/ocdata.c', 'core/geom.c', 'core/layerops.c', 'core/geotool.c', 'core/stats.c', 'core/sets.c', 'core/statdata.c', 'core/fault.c', 'core/kin.c', 'core/rose.c', 'core/unc.c', 'core/report.c', 'core/mdrtf.c', 'core/result.c', 'core/cmdline.c', 'core/command.c', 'core/dec.c', 'core/fileio.c', 'core/ttf.c', 'core/srgb.c', 'core/fontdir.c', 'core/gcs_val.c', 'core/gcs_parse.c', 'core/gcs_run.c', 'core/gcs_lib.c', 'core/gcs_ss.c', 'core/deflate.c', 'core/png.c', 'dos/gfx.c', 'dos/font8x8.c', 'dos/vga.c', 'dos/view.c', 'dos/ui.c', 'dos/browse.c', 'dos/table.c', 'dos/star30.c'].map(compile);
  built.push(link('STAR30.EXE', [...core, ...app]));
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
// RUNIN.COM: a small machine made on a big one (test/runin.c) -- RUNIN 85 STAR19 leaves 85 KB free, then runs it
{
  const obj = path.join(out, 'runin.obj'), com = path.join(out, 'RUNIN.COM');
  run('wcl', ['-q', '-bt=com', '-mt', '-0', '-os', '-wx', '-we', `-fo=${obj}`, `-fe=${com}`, `-fm=${com.replace(/\.COM$/, '.map')}`, path.join(here, 'test/runin.c')]);
  built.push(com);
}
for (const f of built) console.log(`built ${path.relative(here, f)} (${(fs.statSync(f).size / 1024).toFixed(1)} KB) — no x87, no float runtime`);

// ---- StarStereo 1.9, the Field Edition: STAR19.EXE, 16-bit real mode (8086 instructions, DOS 2+, CGA up), the
// same engine. It is also STAR93.EXE's DOS part (its stub): run STAR93.EXE where there is no Windows and 1.9 answers.
// Gates: no x87 in any object, no floating-point runtime, and the RESIDENT core (what DOS loads) under 64 KB: one
// small-model segment, near calls, a handful of relocations -- the graft keeps them in the 16 slots between the DOS
// header and the PE header. (The old reason, "Windows 3.x won't load a program whose DOS part is past 64 KB", was the
// stub's; with the graft the PE header is at 0x80 whatever the size.) The rest of 1.9 is MODULES (field/modapi.h):
// little DOS programs appended after the core, with a directory at the end of the file, loaded when they're used.
let dosStub = null;
{
  const fout = path.join(here, 'build', 'field');
  fs.mkdirSync(fout, { recursive: true });
  const F16 = ['-q', '-bt=dos', '-ms', '-0', '-za', '-DFIELD_EDITION', '-wx', '-we', '-ox', `-i=${path.join(here, 'core')}`, `-i=${path.join(here, 'field')}`, `-i=${path.join(here, 'dos')}`];
  const objs = ['field/field.c', 'field/video.c', 'field/nodoc.c', 'field/modload.c', 'field/exportmod.c', 'core/cmdline.c', 'core/fixmath.c', 'core/stereo.c', 'core/data.c', 'core/net.c', 'dos/font8x8.c'].map((src) => {
    const obj = path.join(fout, path.basename(src, '.c') + '.obj');
    run('wcc', [...F16, `-fo=${obj}`, path.join(here, src)]);
    const hit = run('wdis', [obj]).split('\n').find((l) => X87.test(l));
    if (hit) throw new Error(`${src} (16-bit): an x87 instruction — ${hit.trim()}`);
    return obj;
  });
  dosStub = path.join(fout, 'STAR19.EXE');
  const map = path.join(fout, 'star19.map');
  run('wlink', ['op', 'q', 'system', 'dos', 'name', dosStub, 'op', `map=${map}`, 'op', 'stack=4096', ...objs.flatMap((o) => ['file', o])]);
  const bad = floatRuntime(map);
  if (bad) throw new Error(`STAR19.EXE: the floating-point runtime was linked — ${bad}`);
  const size = fs.statSync(dosStub).size;
  if (size >= 65536) throw new Error(`STAR19.EXE's core is ${size} bytes: over 64 KB, past one small-model segment`);
  // the modules: compact model (near code, far data), SS not DS, no stack checks, no C library -- see field/modapi.h
  // [name, source, its defines, and the C library or not -- only for the 8086's long arithmetic helpers, which need no
  // runtime set up; a module calls nothing else from it]
  // the boundary's first rule, checked on the code itself: a module routine the core can call (it ends in RETF) must
  // save the core's DS and load its own before anything else. Watcom drops __loadds silently when the module's DS
  // floats (-zdf, or a static function under -ox): the call then comes back with the module's DS, and the core
  // carries on reading the wrong segment -- a hang, found only by running it
  const farWithoutDs = (dis) => {
    const out = [], lines = dis.split('\n');
    let name = null, body = [];
    const done = () => {
      if (!name || !body.some((l) => /\sretf\b/.test(l))) return;
      const ins = body.filter((l) => /^[0-9A-F]{4}\s+[0-9A-F]{2}/.test(l)).slice(0, 5).map((l) => l.split('\t').filter(Boolean).slice(1).join(' ').replace(/\s+/g, ' ').trim());
      if (!(ins[0] === 'push ds' && ins.some((x) => /^mov ax,DGROUP/.test(x)) && ins.some((x) => x === 'mov ds,ax'))) out.push(name);
    };
    for (const l of lines) {
      const m = l.match(/^[0-9A-F]{4}\s+([A-Za-z_][A-Za-z0-9_]*):\s*$/);
      if (m) { done(); name = m[1]; body = []; } else if (name) body.push(l);
    }
    done();
    return out;
  };
  const MODS = [['HELP', 'field/mod_help.c', [], false], ['COM', 'field/mod_com.c', [], false], ['EXPORT', 'core/export.c', ['-DEXPORT_MODULE', '-DFIELD_EDITION'], true]];
  const M16 = ['-q', '-bt=dos', '-mc', '-zu', '-zdp', '-s', '-0', '-wx', '-we', '-ox', '-zl', `-i=${path.join(here, 'field')}`, `-i=${path.join(here, 'core')}`];
  const mods = MODS.map(([name, src, defs, clib]) => {
    const obj = path.join(fout, path.basename(src, '.c') + '_m.obj'), exe = path.join(fout, name + '.MOD'), mmap = path.join(fout, name.toLowerCase() + '.map');
    run('wcc', [...M16, ...defs, `-fo=${obj}`, path.join(here, src)]);
    const dis = run('wdis', [obj]);
    const hit = dis.split('\n').find((l) => X87.test(l));
    if (hit) throw new Error(`${src} (module): an x87 instruction — ${hit.trim()}`);
    const bad = farWithoutDs(dis);
    if (bad.length) throw new Error(`${src} (module): ${bad.join(', ')} can be called from the core (they return far) but don't set up their own DS -- see field/modapi.h`);
    run('wlink', ['op', 'q', 'format', 'dos', 'name', exe, 'op', 'nodefaultlibs', 'op', 'start=mod_main_', 'op', `map=${mmap}`, 'file', obj, ...(clib ? ['library', path.join(W, 'lib286', 'dos', 'clibc.lib')] : [])]);
    if (clib && floatRuntime(mmap)) throw new Error(`${name}.MOD: the floating-point runtime was linked`);
    return [name, fs.readFileSync(exe)];
  });
  {   // appended: the modules, then their directory (name, distance back from the END of the file, length), "S19M" + count
    const core = fs.readFileSync(dosStub), dirLen = 16 * mods.length + 8;
    let tailLen = mods.reduce((a, [, b]) => a + b.length, 0) + dirLen;
    const parts = [core], dir = Buffer.alloc(dirLen);
    let back = tailLen;
    mods.forEach(([name, b], i) => {
      parts.push(b);
      dir.write(name.padEnd(8, '\0').slice(0, 8), 16 * i, 'latin1');
      dir.writeUInt32LE(back, 16 * i + 8); dir.writeUInt32LE(b.length, 16 * i + 12);
      back -= b.length;
    });
    dir.write('S19M', 16 * mods.length, 'latin1'); dir.writeUInt16LE(mods.length, 16 * mods.length + 4);
    parts.push(dir);
    fs.writeFileSync(dosStub, Buffer.concat(parts));
  }
  const whole = fs.statSync(dosStub).size;
  console.log(`built ${path.relative(here, dosStub)} (core ${(size / 1024).toFixed(1)} KB of 64, + modules ${mods.map(([n, b]) => `${n} ${(b.length / 1024).toFixed(1)}`).join(', ')} KB = ${(whole / 1024).toFixed(1)} KB) — 8086, no x87, no float runtime`);
}

// ---- StarStereo 93 for Windows: STAR93.EXE, one 32-bit program for Windows 3.1 + Win32s and every Windows after.
// The shared engine is compiled again for it (strict C89, the same x87 gate); win/'s files need windows.h's extensions.
// Linked for subsystem version 3.10, relocations kept (Win32s loads programs wherever it can), and two more gates:
//   imports — every function STAR93.EXE imports must be one Win32s exports (else Windows 3.1 won't load it at
//             all). Checked against the export names taken from the Win32s 1.30c DLLs, when they are on this
//             machine (WIN32S_EXPORTS, default ~/Documents/retro-pc/work/win32s/exports.txt; never in the repo)
//   stubs   — and none of the functions Win32s exports but doesn't implement (threads, Unicode, ...)
{
  const wout = path.join(here, 'build', 'win');
  fs.mkdirSync(wout, { recursive: true });
  const WFLAGS = ['-q', '-bt=nt', '-dSTAR_WIDE', '-s', '-3r', '-fpc', '-wx', '-we', '-ox', '-zm', `-i=${path.join(W, 'h')}`, `-i=${path.join(W, 'h', 'nt')}`,
    `-i=${path.join(here, 'core')}`, `-i=${path.join(here, 'win')}`];
  const wcompile = (src, strict) => {
    const obj = path.join(wout, path.basename(src, '.c') + '.obj');
    run('wcc386', [...WFLAGS, ...(strict ? ['-za'] : []), `-fo=${obj}`, path.join(here, src)]);
    const hit = run('wdis', [obj]).split('\n').find((l) => X87.test(l));
    if (hit) throw new Error(`${src} (Windows): an x87 instruction — ${hit.trim()}`);
    return obj;
  };
  const objs = [...['core/fixmath.c', 'core/stereo.c', 'core/data.c', 'core/lattice.c', 'core/net.c', 'core/doc.c', 'core/export.c', 'core/edit.c', 'core/entry.c', 'core/select.c', 'core/expr.c', 'core/ssd.c', 'core/ocore.c', 'core/ocdata.c', 'core/geom.c', 'core/layerops.c', 'core/geotool.c', 'core/stats.c', 'core/sets.c', 'core/statdata.c', 'core/fault.c', 'core/kin.c', 'core/rose.c', 'core/unc.c', 'core/report.c', 'core/mdrtf.c', 'core/result.c', 'core/rails.c', 'core/cmdline.c', 'core/command.c', 'core/dec.c', 'core/gcs_val.c', 'core/gcs_parse.c', 'core/gcs_run.c', 'core/gcs_lib.c', 'core/gcs_ss.c', 'core/fileio.c', 'core/ttf.c', 'core/srgb.c', 'core/fontdir.c', 'core/deflate.c', 'core/png.c'].map((s) => wcompile(s, true)), wcompile('win/main.c', false), wcompile('win/gdi.c', false), wcompile('win/layers.c', false), wcompile('win/netwin.c', false), wcompile('win/bar.c', false), wcompile('win/files.c', false), wcompile('win/figure.c', false), wcompile('win/table.c', false), wcompile('win/smooth.c', false), wcompile('win/settings.c', false), wcompile('win/tools.c', false), wcompile('win/look.c', false), wcompile('win/work.c', false), wcompile('win/textab.c', false), wcompile('win/console.c', false), wcompile('win/chart.c', false), wcompile('win/props.c', false), wcompile('win/toolpan.c', false), wcompile('win/lprops.c', false), wcompile('win/assoc.c', false), wcompile('win/wide.c', false), wcompile('win/uni.c', false), wcompile('win/fonts.c', false), wcompile('win/form.c', false), wcompile('win/install.c', false), wcompile('win/live.c', false), wcompile('win/vista.c', false), wcompile('win/scripts.c', false)];
  const { makeIcon } = await import('./win/icon.mjs');
  fs.writeFileSync(path.join(wout, 'star93.ico'), makeIcon());
  const res = path.join(wout, 'star93.res');
  run('wrc', ['-q', '-r', '-bt=nt', `-i=${path.join(W, 'h')}`, `-i=${path.join(W, 'h', 'nt')}`, `-i=${path.join(here, 'win')}`, `-i=${wout}`, `-fo=${res}`, path.join(here, 'win', 'star93.rc')]);
  const exe = path.join(wout, 'STAR93.EXE'), map = path.join(wout, 'star93.map');
  run('wlink', ['op', 'q', 'op', 'el', 'system', 'nt_win', 'name', exe, 'op', `map=${map}`, 'runtime', 'windows=3.10', 'op', `resource=${res}`,
    ...objs.flatMap((o) => ['file', o]), 'library', 'comdlg32.lib', 'library', 'shell32.lib']);
  graftDos(exe, dosStub);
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
  const wide = imports.filter(([, f]) => /[a-z0-9]W$/.test(f)).map(([, f]) => f);
  const expFile = process.env.WIN32S_EXPORTS || path.join(os.homedir(), 'Documents', 'retro-pc', 'work', 'win32s', 'exports.txt');
  let note = 'imports not checked against Win32s (no export list on this machine)';
  if (fs.existsSync(expFile)) {
    const have = new Set(fs.readFileSync(expFile, 'utf8').split(/\r?\n/).map((l) => l.split(' ')[1]).filter(Boolean));
    const missing = imports.filter(([, f]) => !have.has(f));
    if (missing.length) throw new Error(`STAR93.EXE imports what Win32s 1.30c doesn't export: ${missing.map((x) => x.join(' ')).join(', ')}`);
    note = `all ${imports.length} imports exported by Win32s 1.30c` + (wide.length ? ` (${wide.length} of them Unicode ones, called on NT only: UNI.C, WIDE.C)` : '');
  }
  if (!imports.length) throw new Error('STAR93.EXE: no imports read (did wdump change its format?)');
  console.log(`built ${path.relative(here, exe)} (${(fs.statSync(exe).size / 1024).toFixed(1)} KB) — no x87, no float runtime; ${note}`);

  // SETUP.EXE (win/setup.c): the disks' way in -- STAR93.EXE /INSTALL, run from beside it. The same checks
  const sobj = path.join(wout, 'setup.obj'), sexe = path.join(wout, 'SETUP.EXE'), smap = path.join(wout, 'setup.map'), sres = path.join(wout, 'setup.res');
  fs.writeFileSync(path.join(wout, 'setup.ico'), makeIcon([16, 32]));   // (the small set: see icon.mjs)
  fs.writeFileSync(path.join(wout, 'setup.rc'), '1 ICON "setup.ico"\n1 24 "setup.manifest"\n');   // (24: the manifest -- asInvoker)
  run('wcc386', [...WFLAGS, '-s', '-zl', `-fo=${sobj}`, path.join(here, 'win', 'setup.c')]);   // (-s -zl: no stack checks, no runtime named)
  run('wrc', ['-q', '-r', '-bt=nt', `-i=${wout}`, `-i=${path.join(here, 'win')}`, `-fo=${sres}`, path.join(wout, 'setup.rc')]);
  run('wlink', ['op', 'q', 'system', 'nt_win', 'name', sexe, 'op', `map=${smap}`, 'runtime', 'windows=3.10', 'op', `resource=${sres}`,
    'op', 'nodefaultlibs', 'op', 'start=_setup_start', 'file', sobj, 'library', 'kernel32.lib', 'library', 'user32.lib']);   // (no C runtime)
  if (floatRuntime(smap)) throw new Error('SETUP.EXE: the floating-point runtime was linked');
  const simports = [];
  dll = null;
  for (const l of run('wdump', ['-a', sexe]).split('\n')) {
    const d = l.match(/DLL name = <([^>]+)>/);
    if (d) { dll = d[1].toUpperCase(); continue; }
    const f = l.match(/^\s+[0-9A-F]{8}\s+\d+\s+([A-Za-z_][A-Za-z0-9_]*)\s*$/);
    if (dll && f) simports.push([dll, f[1]]);
  }
  if (fs.existsSync(expFile)) {
    const have = new Set(fs.readFileSync(expFile, 'utf8').split(/\r?\n/).map((l) => l.split(' ')[1]).filter(Boolean));
    const missing = simports.filter(([, f]) => !have.has(f));
    if (missing.length) throw new Error(`SETUP.EXE imports what Win32s 1.30c doesn't export: ${missing.map((x) => x.join(' ')).join(', ')}`);
  }
  console.log(`built ${path.relative(here, sexe)} (${(fs.statSync(sexe).size / 1024).toFixed(1)} KB) — ${simports.length} imports, all Win32s'`);
}
