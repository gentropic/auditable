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
// pdf-a5 -- the A5 print edition, the same chapters (ssmanual's [a5]) -> build/starstereo-manual-a5.pdf
// cover -- opt-in (`node build.mjs cover`, never in "everything": it needs Blender and ~20 min): cover/data.mjs asks
//          StarStereo for the road cut's planes and sets -> cover.json; Blender renders cover/hemisphere.py ->
//          cover/hemisphere-cover.jpg, which the book's first page takes (without it, the book starts at its title
//          page). Blender is $BLENDER, else Blender Foundation's default Windows install, else on PATH.
//          --res= (2250: 300 dpi) --samples= (512)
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
const want = (ph) => !PHASES.length || PHASES.includes(ph);   // (cover: only when named)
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
    for (const s of sc.scripts || []) fs.copyFileSync(path.join(HERE, 'scripts', s), path.join(dir, s));   // (GCS scripts it runs)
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

// the exported PDFs' colours as greys: the contour levels (teal, blue, orange, red: 1, 2, 4, 8) light to dark, the
// constructions (purple) a mid-dark grey, the rose's petals (red) dark
const PDF_GREY = { '0.000 0.627 0.627': 0.82, '0.000 0.470 0.784': 0.64, '0.901 0.509 0.000': 0.46, '0.784 0.000 0.000': 0.27,
  '0.588 0.000 0.588': 0.35 };

function texts() {
  const TEXTDIR = path.join(HERE, 'figures', 'texts'), nat = path.join(WORK, 'native');
  const which = TEXTS.filter((t) => !ONLY || ONLY.includes(t.name));
  if (!which.length && ONLY && !ONLY.includes('gcs-functions') && !ONLY.includes('trig-table')) return;
  fs.mkdirSync(TEXTDIR, { recursive: true }); fs.mkdirSync(nat, { recursive: true });
  const dirs = ['core', 'dos'].map((d) => path.join(SS, d));
  const srcs = dirs.flatMap((d) => fs.readdirSync(d).filter((f) => f.endsWith('.c') && f !== 'more.c').map((f) => path.join(d, f)));
  const exe = path.join(nat, process.platform === 'win32' ? 'star30.exe' : 'star30');
  const cc = spawnSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', ...dirs.map((d) => '-I' + d), '-o', exe, ...srcs], { stdio: 'inherit' });
  if (cc.status) { console.log('texts: no clang (or it failed) -- the texts print as labelled boxes'); return; }
  // GCS's functions, from the program's own table (`help functions`): Appendix B's list, never typed a second time
  if (!ONLY || ONLY.includes('gcs-functions')) {
    const d = fresh('text-gcs-functions');
    fs.writeFileSync(path.join(d, 'H.SCR'), 'help functions\r\n');
    const out = spawnSync(exe, ['/RUN', 'H.SCR', '/BATCH'], { cwd: d, encoding: 'utf8' }).stdout.replace(/\r\n/g, '\n');
    const items = [];
    for (const l of out.split('\n')) { if (!l.trim()) continue; if (!l.startsWith('  ')) items.push([l]); else if (items.length) items[items.length - 1].push(l.trim()); }
    const tex = (s) => s.replace(/\\/g, '\u0000').replace(/([#$%&_{}])/g, '\\$1').replace(/\^/g, '\\^{}').replace(/~/g, '\\~{}')
      .replace(/"/g, '\\textquotedbl{}').replace(/\u0000/g, '\\textbackslash{}');
    const rows = items.filter((it) => it.length === 3).map(([sig, what, ex]) => `\\typed{${tex(sig)}} & ${tex(what)}\\newline {\\footnotesize\\typed{${tex(ex)}}} \\\\`);
    fs.writeFileSync(path.join(TEXTDIR, 'gcs-functions.tex'), rows.join('\n') + '\n');
    console.log(`texts: gcs-functions (${rows.length})`);
  }
  // the trig table (Appendix: How StarStereo Computes): CORDIC's own output, every degree, from tables/tables.c
  if (!ONLY || ONLY.includes('trig-table')) {
    const tx = path.join(nat, process.platform === 'win32' ? 'tables.exe' : 'tables');
    const tc = spawnSync('clang', ['-std=c89', '-O2', '-w', '-I' + path.join(SS, 'core'), '-o', tx, path.join(HERE, 'tables', 'tables.c'),
      path.join(SS, 'core', 'fixmath.c')], { stdio: 'inherit' });
    if (!tc.status) {
      const L = spawnSync(tx, [], { encoding: 'utf8' }).stdout.split(/\r?\n/);
      const trig = L.slice(L.indexOf('trig') + 1, L.indexOf('half')).filter(Boolean).map((r) => r.split(' ').map(Number));
      const f4 = (v) => (v / 1e4).toFixed(4);
      const tan = (v) => v < 0 ? '$\\infty$' : v >= 1e6 ? (v / 1e4).toFixed(1) : f4(v);
      // two pages, each two blocks side by side: 0-22 | 23-45, then 46-68 | 69-90 (an A5 page holds 23 rows easily)
      const page = (from, half) => {
        const rows = [];
        for (let k = 0; k < half; k++) {
          const a = trig[from + k], b = trig[from + half + k];
          let row = a ? `${a[0]} & ${f4(a[1])} & ${f4(a[2])} & ${tan(a[3])} & ` : ' & & & & ';
          row += b && b[0] <= (from ? 90 : 45) ? `${b[0]} & ${f4(b[1])} & ${f4(b[2])} & ${tan(b[3])}` : ' & & & ';
          rows.push(row + ' \\\\' + (k % 5 === 4 ? '[2pt]' : ''));
        }
        return '\\begin{tabular}{@{}rrrr@{\\hspace{14pt}}rrrr@{}}\\toprule\n\\textbf{deg} & \\textbf{sin} & \\textbf{cos} & \\textbf{tan} & '
          + '\\textbf{deg} & \\textbf{sin} & \\textbf{cos} & \\textbf{tan} \\\\ \\midrule\n' + rows.join('\n') + '\n\\bottomrule\\end{tabular}\n';
      };
      // (whole floats: a test round a tabular's rows breaks its rules)
      fs.writeFileSync(path.join(TEXTDIR, 'trig-table.tex'),
        '\\begin{table}[p]\\centering\\sffamily\\footnotesize\\setlength{\\tabcolsep}{4pt}\n' + page(0, 23)
        + '\\caption{Sines, cosines and tangents, every degree, as StarStereo computes them: $0$ to $45^\\circ$.}\\label{tab:trig}\\end{table}\n'
        + '\\begin{table}[p]\\centering\\sffamily\\footnotesize\\setlength{\\tabcolsep}{4pt}\n' + page(46, 23)
        + '\\caption*{Table~\\ref{tab:trig}, continued: $46$ to $90^\\circ$.}\\end{table}\n');
      console.log('texts: trig-table');
    }
  }
  // (a folded line continues under its own text, as Markdown has it: under a "- " item's words, a paragraph's margin)
  const fold = (line) => { const o = [], ind = ' '.repeat(/^(\s*(- )?)/.exec(line)[1].length); let l = line; while (l.length > FOLD) { let k = l.lastIndexOf(' ', FOLD); if (k <= ind.length + FOLD / 2) k = FOLD; o.push(l.slice(0, k)); l = ind + l.slice(k).trimStart(); } o.push(l); return o; };
  for (const t of which) {
    const dir = fresh('text-' + t.name);
    // (a GCS script from docs/manual/scripts -- the book prints the same file -- and what it printed, when stdout)
    let printed = '';
    for (const s of t.files || []) fs.copyFileSync(path.join(HERE, 'scripts', s), path.join(dir, s));   // (templates it uses)
    if (t.scriptFile) {
      fs.copyFileSync(path.join(HERE, 'scripts', t.scriptFile), path.join(dir, t.scriptFile));
      const r = spawnSync(exe, [...(t.file ? [t.file] : []), '/RUN', t.scriptFile, ...(t.args || []), '/BATCH'], { cwd: dir, encoding: 'utf8', env: { ...process.env, STARSTEREO_DATE: t.date || '' } });
      printed = r.stdout.replace(/\r\n/g, '\n');
    } else {
      fs.writeFileSync(path.join(dir, 'T.SCR'), t.script.join('\r\n') + '\r\n');
      run(exe, [t.file, '/RUN', 'T.SCR', '/BATCH'], { cwd: dir, stdio: 'ignore', env: { ...process.env, STARSTEREO_DATE: t.date || '' } });
    }
    if (t.stdout) {
      fs.writeFileSync(path.join(TEXTDIR, t.name + '.txt'), printed.replace(/\n+$/, '').split('\n').flatMap(fold).join('\n') + '\n');
      console.log(`texts: ${t.name}`);
      continue;
    }
    // (keep: files the script wrote, kept as they are -- a PDF the program exported, shown as the program drew it)
    // (a PDF goes in grey, as the shots' print copies do -- but not by luminance, which gives the four contour levels
    // two greys: each of the program's colours (its "r g b rg"/"RG", uncompressed) is given its own grey, the levels
    // light to dark as they rise; same length, so the file's offsets hold)
    for (const [from, to] of Object.entries(t.keep || {})) {
      const dest = path.join(HERE, 'figures', 'vector', to);
      fs.mkdirSync(path.dirname(dest), { recursive: true });
      let b = fs.readFileSync(path.join(dir, from));
      if (/\.pdf$/i.test(to)) b = Buffer.from(b.toString('latin1').replace(/(\d\.\d{3}) (\d\.\d{3}) (\d\.\d{3}) (rg|RG)/g, (m, r, g, bl, op) => {
        const k = `${r} ${g} ${bl}`, v = PDF_GREY[k] ?? (r === g && g === bl ? +r : 0.299 * r + 0.587 * g + 0.114 * bl);
        const s = v.toFixed(3);
        return `${s} ${s} ${s} ${op}`;
      }), 'latin1');
      fs.writeFileSync(dest, b);
    }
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

function pdf(tex = 'starstereo-manual.tex') {
  fs.mkdirSync(WORK, { recursive: true });
  const ist = path.join(HERE, 'ssindex.ist').replace(/\\/g, '/');   // (the index's style: makeindex as latexmk runs it)
  run('latexmk', ['-lualatex', '-interaction=nonstopmode', '-halt-on-error', `-outdir=${WORK}`,
    '-e', `$makeindex=q{makeindex -s "${ist}" %O -o %D %S}`, tex], { cwd: HERE });
  console.log(`pdf: ${path.join(WORK, tex.replace(/\.tex$/, '.pdf'))}`);
}

async function cover() {
  const dir = path.join(HERE, 'cover');
  const hdri = path.join(dir, 'assets', 'studio_small_09_2k.hdr');                  // Poly Haven, CC0
  if (!fs.existsSync(hdri)) {
    fs.mkdirSync(path.dirname(hdri), { recursive: true });
    const res = await fetch('https://dl.polyhaven.org/file/ph-assets/HDRIs/hdr/2k/studio_small_09_2k.hdr');
    if (res.ok) fs.writeFileSync(hdri, Buffer.from(await res.arrayBuffer()));
    else console.log(`cover: no HDRI (${res.status}): a plain dim room instead`);
  }
  run('node', [path.join(dir, 'data.mjs')]);
  const pf = 'C:/Program Files/Blender Foundation';
  const blender = process.env.BLENDER || (fs.existsSync(pf) && fs.readdirSync(pf).map((v) => path.join(pf, v, 'blender.exe'))
    .find((p) => fs.existsSync(p))) || 'blender';
  const opt = (k, d) => (argv.find((a) => a.startsWith(`--${k}=`)) || `=${d}`).split('=')[1];
  run(blender, ['-b', '-P', path.join(dir, 'hemisphere.py'), '--', '--res', opt('res', 2250), '--samples', opt('samples', 512)]);
  console.log('cover: cover/hemisphere-cover.jpg');
}

if (PHASES.includes('cover')) await cover();
if (want('shots') && fs.existsSync(path.join(SS, 'build'))) shots();
if (want('texts')) texts();
if (want('print') && fs.existsSync(SHOTS)) print();
if (want('pdf')) pdf();
if (want('pdf-a5')) pdf('starstereo-manual-a5.tex');
