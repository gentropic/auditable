#!/usr/bin/env node
// Assemble gentropic.org/wuffle/1993/ — STARSTER in DOSBox — into a folder (the wuffle site's 1993/):
//   index.html, app.js, machine.js   the page: a GCU workbench of DOS machines (tools/starstereo/web/)
//   lib/                  its GCU components, as built in ext/: @gcu/rails, menu, dialog, vfs (+ their CSS)
//   dos/STARSTER.EXE      the build (node tools/starstereo/build.mjs first), and MORE.COM
//   dos/FIELD94.DAT       the sample: Tocher (1979), from wuffle's samples, DOS line ends
//   dos/README.TXT        the disk's readme, DOS line ends
//   emulators/            js-dos's emulators (DOSBox, GPL-2.0), only with --emulators <its dist dir>;
//                         otherwise the folder's copy stays as it is (vendored there, pinned)
//
//   node tools/starstereo/web/publish.mjs ../wuffle/1993 [--emulators <node_modules/emulators/dist>]
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { TOCHER } from '../../wuffle/src/samples.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2);
const out = args[0];
if (!out) { console.error('publish.mjs <target folder> [--emulators <dist dir>]'); process.exit(1); }
const ei = args.indexOf('--emulators'), emu = ei >= 0 ? args[ei + 1] : null;
const exe = path.join(here, '..', 'build', 'dos', 'STARSTER.EXE');
if (!fs.existsSync(exe)) { console.error('no STARSTER.EXE — run node tools/starstereo/build.mjs'); process.exit(1); }

const dos = (s) => s.replace(/\r?\n/g, '\r\n');
fs.mkdirSync(path.join(out, 'dos'), { recursive: true });
for (const f of ['index.html', 'app.js', 'machine.js']) fs.copyFileSync(path.join(here, f), path.join(out, f));
const ext = path.join(here, '..', '..', '..', 'ext');
fs.mkdirSync(path.join(out, 'lib'), { recursive: true });
for (const [from, to] of [['rails/index.js', 'rails.js'], ['rails/rails.css', 'rails.css'], ['rails/rails-default.css', 'rails-default.css'],
  ['menu/index.js', 'menu.js'], ['menu/menu.css', 'menu.css'], ['menu/menu-default.css', 'menu-default.css'],
  ['dialog/index.js', 'dialog.js'], ['dialog/dialog.css', 'dialog.css'], ['dialog/dialog-default.css', 'dialog-default.css'],
  ['vfs/index.js', 'vfs.js']]) fs.copyFileSync(path.join(ext, from), path.join(out, 'lib', to));
fs.copyFileSync(exe, path.join(out, 'dos', 'STARSTER.EXE'));
fs.copyFileSync(path.join(path.dirname(exe), 'MORE.COM'), path.join(out, 'dos', 'MORE.COM'));      // DOSBox's shell has no pager
const field = ['# FIELD94.DAT - 200 joints, dip direction / dip', '# Tocher, F. E. (1979), Computers & Geosciences 5, 73-126',
  ...TOCHER.split('\n').filter((l) => /^\d/.test(l)).map((l) => { const [dd, dip] = l.split(',').map(Number); return `${dd.toFixed(1).padStart(5, '0')} ${dip.toFixed(1).padStart(4)}`; }), ''].join('\n');
fs.writeFileSync(path.join(out, 'dos', 'FIELD94.DAT'), dos(field));
fs.writeFileSync(path.join(out, 'dos', 'README.TXT'), dos(fs.readFileSync(path.join(here, 'README.TXT'), 'utf8')));
if (emu) {
  const dir = path.join(out, 'emulators');
  fs.mkdirSync(dir, { recursive: true });
  for (const f of ['emulators.js', 'wdosbox.js', 'wdosbox.wasm', 'wlibzip.js', 'wlibzip.wasm']) fs.copyFileSync(path.join(emu, f), path.join(dir, f));
  fs.copyFileSync(path.join(emu, '..', 'LICENSE'), path.join(dir, 'LICENSE'));                 // GPL-2.0: the text travels with it
  const pkg = JSON.parse(fs.readFileSync(path.join(emu, '..', 'package.json'), 'utf8'));
  fs.writeFileSync(path.join(dir, 'README.md'), `# emulators ${pkg.version}\n\njs-dos's emulators package (DOSBox compiled to WebAssembly), vendored as published on npm — five files of its dist/, unmodified, and its LICENSE.\nGPL-2.0 — (c) Alexander Guryanov and contributors; DOSBox (c) the DOSBox Team. Source: https://github.com/js-dos/emulators\n`);
}
const size = (p) => (fs.statSync(p).size / 1024).toFixed(1) + ' KB';
console.log(`1993 → ${out}: index.html, app.js, machine.js, lib/, dos/STARSTER.EXE (${size(exe)}), FIELD94.DAT, README.TXT${emu ? ', emulators/' : ''}`);
