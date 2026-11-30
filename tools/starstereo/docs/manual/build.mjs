// Builds the StarStereo 93 User's Guide: screenshots from the programs themselves, their greyscale print copies,
// then the book.
//
//   node tools/starstereo/docs/manual/build.mjs              everything (shots · print · pdf)
//   node tools/starstereo/docs/manual/build.mjs pdf          only the book
//   node tools/starstereo/docs/manual/build.mjs shots --only star93-sets-report,star30-sets-report
//
// shots -- every scene in scenes.mjs: STAR93.EXE run on this Windows (test/wincap.ps1), STAR30.EXE in js-dos
//          (shot-dos.mjs, from $SHOT_DOS or ~/opt/jsdos), each on fresh copies of the manual's data (data.mjs)
//          and, for STAR93, a fresh STAR93.INI -> figures/shots/<name>.png. Build the programs first
//          (node tools/starstereo/build.mjs).
// texts -- each of scenes.mjs's TEXTS: the native STAR30 (clang, as the tests build it) runs its script on fresh
//          data -> figures/texts/<name>.txt, folded to the page
// print -- each shot's greyscale copy (grey.py) -> figures/print/<name>.png
// pdf   -- latexmk (LuaLaTeX) -> build/starstereo-manual.pdf. A shot not taken prints as a labelled box.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { SCENES, TEXTS, FOLD } from './scenes.mjs';
import { writeData } from './data.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const SS = path.resolve(HERE, '../..');                  // tools/starstereo
const SHOTS = path.join(HERE, 'figures', 'shots'), PRINT = path.join(HERE, 'figures', 'print'), WORK = path.join(HERE, 'build');
const argv = process.argv.slice(2);
const oi = argv.indexOf('--only');
const ONLY = oi >= 0 ? argv[oi + 1].split(',') : null;
const PHASES = argv.filter((a, i) => !a.startsWith('--') && !(oi >= 0 && i === oi + 1));
const want = (ph) => !PHASES.length || PHASES.includes(ph);
const wanted = (name) => !name.startsWith('_') && (!ONLY || ONLY.includes(name));
const run = (cmd, args, opts = {}) => { const r = spawnSync(cmd, args, { stdio: 'inherit', ...opts }); if (r.status) throw new Error(`${cmd} failed (${r.status})`); };

function fresh(name) {
  const dir = path.join(WORK, 'scenes', name);
  fs.rmSync(dir, { recursive: true, force: true });
  writeData(dir);
  return dir;
}

function shots() {
  fs.mkdirSync(SHOTS, { recursive: true });
  const shotDos = process.env.SHOT_DOS || path.join(os.homedir(), 'opt', 'jsdos', 'shot-dos.mjs');
  SCENES.forEach((sc, i) => {
    const names = sc.edition === 'win' ? sc.steps.map(([n]) => n) : Object.values(sc.keep);
    if (!names.some(wanted)) return;
    const dir = fresh(`scene${i}`), out = dir + '-out';   // (beside, not inside: shot-dos mounts every file in dir)
    if (sc.edition === 'prn') {                           // the Field Edition's printout: its Epson codes, as the paper shows them
      const runDos = path.join(path.dirname(shotDos), 'run-dos.mjs'), [[file, n]] = Object.entries(sc.keep);
      if (!fs.existsSync(runDos)) { console.log(`shots: no run-dos.mjs -- scene ${i} skipped`); return; }
      fs.copyFileSync(path.join(SS, 'build', 'field', 'STAR19.EXE'), path.join(dir, 'STAR19.EXE'));
      const r = spawnSync(process.execPath, [runDos, dir, sc.cmd, file, '120000'], { maxBuffer: 1 << 26 });
      if (r.status) { console.log(`shots: scene ${i}: ${r.stderr}`); return; }
      fs.mkdirSync(out, { recursive: true });
      fs.writeFileSync(path.join(out, file), r.stdout);
      run(process.execPath, [path.join(SS, 'test', 'epson.mjs'), path.join(out, file), path.join(SHOTS, n + '.png')]);
      console.log(`shots: ${n}`);
      return;
    }
    if (sc.edition === 'win') {
      if (process.platform !== 'win32') { console.log(`shots: scene ${i} needs Windows -- skipped`); return; }
      const appdata = path.join(dir, 'appdata');                  // a fresh STAR93.INI: no recent files, no last settings
      fs.mkdirSync(appdata, { recursive: true });
      run('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', path.join(SS, 'test', 'wincap.ps1'),
        '-Exe', path.join(SS, 'build', 'win', 'STAR93.EXE'), ...(sc.argline ? ['-ArgLine', sc.argline] : ['-File', sc.file]), '-Out', out,
        '-Steps', sc.steps.map(([n, s]) => `${n}:${s}`).join(','), ...(sc.width ? ['-Width', String(sc.width), '-Height', String(sc.height)] : [])], { cwd: dir, env: { ...process.env, APPDATA: appdata, STAR93_CLASSIC: '1' } });   // (the 1993 look: a 1993 guide)
      for (const n of names) if (wanted(n)) fs.copyFileSync(path.join(out, n + '.png'), path.join(SHOTS, n + '.png'));
    } else {
      if (!fs.existsSync(shotDos)) { console.log(`shots: no shot-dos.mjs at ${shotDos} -- scene ${i} skipped`); return; }
      const exe = sc.edition === 'field' ? 'STAR19.EXE' : 'STAR30.EXE';   // (the Field Edition's own machine: sc.machine, e.g. cga)
      fs.copyFileSync(path.join(SS, 'build', sc.edition === 'field' ? 'field' : 'dos', exe), path.join(dir, exe));      fs.mkdirSync(out, { recursive: true });
      run(process.execPath, [shotDos, dir, sc.cmd, path.join(out, 's'), ...sc.keys.map(String)], { env: { ...process.env, MACHINE: sc.machine || 'vgaonly' } });
      for (const [k, n] of Object.entries(sc.keep)) {
        if (!wanted(n)) continue;
        const to = path.join(SHOTS, n + '.png');
        fs.copyFileSync(path.join(out, `s-${k}.png`), to);
        // a screen whose pixels aren't square (CGA's 640x200, which DOSBox doubles to 400): as a 4:3 monitor shows it
        if (sc.aspect === '4:3') run('python', ['-c', 'import sys; from PIL import Image; p = sys.argv[1]; im = Image.open(p); w = im.size[0]; im.resize((w, w * 3 // 4), Image.LANCZOS).save(p)', to]);
      }
    }
    console.log(`shots: ${names.filter(wanted).join(', ')}`);
  });
}

function texts() {
  const TEXTDIR = path.join(HERE, 'figures', 'texts'), nat = path.join(WORK, 'native');
  const which = TEXTS.filter((t) => !ONLY || ONLY.includes(t.name));
  if (!which.length) return;
  fs.mkdirSync(TEXTDIR, { recursive: true }); fs.mkdirSync(nat, { recursive: true });
  const dirs = ['core', 'dos'].map((d) => path.join(SS, d));
  const srcs = dirs.flatMap((d) => fs.readdirSync(d).filter((f) => f.endsWith('.c') && f !== 'more.c').map((f) => path.join(d, f)));
  const exe = path.join(nat, process.platform === 'win32' ? 'star30.exe' : 'star30');
  const cc = spawnSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', ...dirs.map((d) => '-I' + d), '-o', exe, ...srcs], { stdio: 'inherit' });
  if (cc.status) { console.log('texts: no clang (or it failed) -- the texts print as labelled boxes'); return; }
  // (a folded line continues under its own text, as Markdown has it: under a "- " item's words, a paragraph's margin)
  const fold = (line) => { const o = [], ind = ' '.repeat(/^(\s*(- )?)/.exec(line)[1].length); let l = line; while (l.length > FOLD) { let k = l.lastIndexOf(' ', FOLD); if (k <= ind.length + FOLD / 2) k = FOLD; o.push(l.slice(0, k)); l = ind + l.slice(k).trimStart(); } o.push(l); return o; };
  for (const t of which) {
    const dir = fresh('text-' + t.name);
    fs.writeFileSync(path.join(dir, 'T.SCR'), t.script.join('\r\n') + '\r\n');
    run(exe, [t.file, '/RUN', 'T.SCR', '/BATCH'], { cwd: dir, stdio: 'ignore', env: { ...process.env, STARSTEREO_DATE: t.date || '' } });
    // (keep: files the script wrote, kept as they are -- a PDF the program exported, shown as the program drew it)
    for (const [from, to] of Object.entries(t.keep || {})) { fs.mkdirSync(path.join(HERE, 'figures', 'vector'), { recursive: true }); fs.copyFileSync(path.join(dir, from), path.join(HERE, 'figures', 'vector', to)); }
    if (!t.out) { console.log(`texts: ${t.name}`); continue; }
    const body = fs.readFileSync(path.join(dir, t.out), 'latin1').replace(/\r\n/g, '\n').split('\n').flatMap(fold).join('\n');
    fs.writeFileSync(path.join(TEXTDIR, t.name + '.txt'), body);
    console.log(`texts: ${t.name}`);
  }
}

function print() {
  fs.mkdirSync(PRINT, { recursive: true });
  const greyOf = {};
  for (const sc of SCENES) Object.assign(greyOf, sc.grey || {});
  for (const f of fs.readdirSync(SHOTS).filter((x) => x.endsWith('.png'))) {
    const n = f.slice(0, -4);
    if (ONLY && !ONLY.includes(n)) continue;
    run('python', [path.join(HERE, 'grey.py'), path.join(SHOTS, f), path.join(PRINT, f), greyOf[n] || 'ink']);
  }
  console.log('print: greyscale copies in figures/print');
}

function pdf() {
  fs.mkdirSync(WORK, { recursive: true });
  const ist = path.join(HERE, 'ssindex.ist').replace(/\\/g, '/');   // (the index's style: makeindex as latexmk runs it)
  run('latexmk', ['-lualatex', '-interaction=nonstopmode', '-halt-on-error', `-outdir=${WORK}`,
    '-e', `$makeindex=q{makeindex -s "${ist}" %O -o %D %S}`, 'starstereo-manual.tex'], { cwd: HERE });
  console.log(`pdf: ${path.join(WORK, 'starstereo-manual.pdf')}`);
}

if (want('shots') && fs.existsSync(path.join(SS, 'build'))) shots();
if (want('texts')) texts();
if (want('print') && fs.existsSync(SHOTS)) print();
if (want('pdf')) pdf();
