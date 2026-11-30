// MODTEST -- StarStereo 1.9's modules (field/modapi.h), run where they fail: in DOSBox (js-dos's emulators,
// ~/opt/jsdos), on an 8086's program, with the memory a small machine has.
//
//   node test/modtest.mjs           verify against test/modtest.json
//   node test/modtest.mjs record    record it (after a deliberate change to a figure's bytes)
//
// Each boot is one DOSBox, all of them at once (Kamb counting on an emulated 8086 is the slow part). What it checks:
//   - EXPORT, all memory: the four formats written, each the recorded bytes, the PDF well formed (every xref
//     offset on its object, the length object the stream's); and the core still working after the module came
//     back (the report printed after "the net is in"); STAR93.EXE's DOS part finds the same modules (its tail)
//   - EXPORT, little memory (RUNIN leaves N KB free): the figure the same bytes as with all memory, or not
//     written and a message said why -- never a part of a figure (at 88 KB it once came out without contours)
//   - DOS reporting 2.11 (the top-of-memory loader uses only what DOS 2 has): the same bytes
//   - HELP: the text, from the module
// Not here: COM (it waits for a cable).
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import crypto from 'node:crypto';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { TOCHER } from '../../wuffle/src/samples.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..');
const runDos = path.join(os.homedir(), 'opt', 'jsdos', 'run-dos.mjs');
if (!fs.existsSync(runDos)) { console.log('modtest: skipped (no ~/opt/jsdos/run-dos.mjs)'); process.exit(0); }
const mode = process.argv[2] === 'record' ? 'record' : 'verify';
const file = path.join(here, 'modtest.json');

const exe = { STAR19: path.join(root, 'build', 'field', 'STAR19.EXE'), STAR93: path.join(root, 'build', 'win', 'STAR93.EXE'), RUNIN: path.join(root, 'build', 'dos', 'RUNIN.COM') };
for (const [k, f] of Object.entries(exe)) if (!fs.existsSync(f)) { console.error(`modtest: no ${k} -- node build.mjs first`); process.exit(1); }
const planes = TOCHER.split('\n').filter((l) => /^\d/.test(l)).map((l) => l.split(',').slice(0, 2).join(' ')).join('\r\n') + '\r\n';

const work = path.join(root, 'build', 'modtest');
fs.rmSync(work, { recursive: true, force: true });
// one boot: its own folder, its batch lines, the files it should leave -> { console, files: { name: Buffer | null } }
const boot = (name, lines, outs) => new Promise((resolve) => {
  const dir = path.join(work, name);
  fs.mkdirSync(dir, { recursive: true });
  fs.writeFileSync(path.join(dir, 'P.DAT'), planes);
  fs.writeFileSync(path.join(dir, 'H.TXT'), 'help\r\n');
  for (const k of ['STAR19', 'STAR93', 'RUNIN']) fs.copyFileSync(exe[k], path.join(dir, path.basename(exe[k])));
  const p = spawn(process.execPath, [runDos, dir, lines.join('\n'), [...outs, 'DONE.TXT'].join(','), '400000'], { env: { ...process.env, DOSLOG: '1' } });
  let out = '', err = '';
  p.stdout.on('data', (d) => { out += d; });
  p.stderr.on('data', (d) => { err += d; });
  p.on('close', () => {
    const console = err.split('\n').filter((l) => l.startsWith('dos| ')).map((l) => l.slice(5).replace(/\r$/, '')).join('\n');
    let files = {};
    try { files = Object.fromEntries(Object.entries(JSON.parse(out)).map(([k, v]) => [k, v === null ? null : Buffer.from(v, 'base64')])); } catch { /* nothing came back */ }
    resolve({ name, console, files, ran: !!files['DONE.TXT'] || /echo done/i.test(console), runner: err.split('\n').filter((l) => l && !l.startsWith('dos| ')).join(' ') });
  });
});

const KAMB = 'P.DAT /KAMB /BATCH';
const t0 = Date.now();
const boots = await Promise.all([
  boot('eps', [`STAR19 ${KAMB} /EPS O.EPS`], ['O.EPS']),
  boot('pdf', [`STAR19 ${KAMB} /PDF O.PDF`], ['O.PDF']),
  boot('dxf', [`STAR19 ${KAMB} /DXF O.DXF`], ['O.DXF']),
  boot('hpgl', [`STAR19 ${KAMB} /HPGL O.HPG`], ['O.HPG']),
  boot('star93', [`STAR93 ${KAMB} /DXF O.DXF`], ['O.DXF']),
  boot('dos2', ['ver set 2 11', 'ver', `STAR19 ${KAMB} /DXF O.DXF`], ['O.DXF']),
  boot('help', ['STAR19 /BATCH /RUN H.TXT'], []),
  ...[84, 88, 92, 96].map((kb) => boot(`runin${kb}`, [`RUNIN ${kb} STAR19 ${KAMB} /PDF O.PDF`], ['O.PDF'])),
]);
const B = Object.fromEntries(boots.map((b) => [b.name, b]));

let fails = 0;
const ok = (good, what, why = '') => { console.log(`${good ? 'ok  ' : 'FAIL'}  ${what}${good || !why ? '' : '  -- ' + why}`); if (!good) fails++; };
const md5 = (b) => crypto.createHash('md5').update(b).digest('hex');
const tail = (b) => b.console.split('\n').filter(Boolean).slice(-3).join(' | ');
// a PDF written by hand, checked: startxref on xref, every offset on its object, the length object = the stream
const pdfOk = (b) => {
  const s = b.toString('latin1'), m = s.match(/startxref\n(\d+)\n%%EOF\n$/);
  if (!m || s.slice(+m[1], +m[1] + 4) !== 'xref') return false;
  const offs = [...s.slice(+m[1]).matchAll(/(\d{10}) 00000 n /g)].map((x) => +x[1]);
  if (!offs.length || offs.some((o, i) => !s.startsWith(`${i + 1} 0 obj`, o))) return false;
  const a = s.indexOf('stream\n') + 7, e = s.indexOf('\nendstream'), L = s.match(/6 0 obj\n(\d+)\nendobj/);
  return !!L && +L[1] === e - a;
};
// the core carried on after the module: the report comes after the figure's message
const after = (b, msg) => { const i = b.console.indexOf(msg); return i >= 0 && /S1 [0-9.]+ +axis/.test(b.console.slice(i)); };

const got = {};
for (const [name, out] of [['eps', 'O.EPS'], ['pdf', 'O.PDF'], ['dxf', 'O.DXF'], ['hpgl', 'O.HPG']]) {
  const b = B[name], f = b.files[out];
  ok(b.ran && f && after(b, 'the net is in'), `EXPORT ${name}: written, and the core carried on`, f ? tail(b) : `no ${out}; ${b.runner} ${tail(b)}`);
  if (f) got[name] = md5(f);
}
if (B.pdf.files['O.PDF']) ok(pdfOk(B.pdf.files['O.PDF']), 'EXPORT pdf: well formed (xref offsets, the length object)');
const full = B.pdf.files['O.PDF'], dxf = B.dxf.files['O.DXF'];
ok(dxf && B.star93.files['O.DXF']?.equals(dxf), "STAR93.EXE's DOS part: the modules in its tail, the same DXF");
{ const f = B.dos2.files['O.DXF'], v = /version 2\.11/i.test(B.dos2.console);
  ok(v && dxf && f?.equals(dxf), 'DOS reporting 2.11: the same DXF', !v ? 'DOS never said 2.11' : !f ? `no O.DXF; ${tail(B.dos2)}` : `${f.length} bytes vs ${dxf?.length}`); }
ok(/StarStereo 1\.9 - Field Edition/.test(B.help.console) && /eps\|pdf\|dxf\|hpgl/.test(B.help.console), 'HELP: the text, from the module');
for (const kb of [84, 88, 92, 96]) {
  const b = B[`runin${kb}`], f = b.files['O.PDF'];
  const whole = f && full && f.equals(full), refused = !f && /not enough memory|no memory left/.test(b.console);
  ok(b.ran && (whole || refused), `${kb} KB free: ${whole ? 'the whole figure, the same bytes' : refused ? 'refused, and said why' : 'NEITHER'}`, f ? `${f.length} bytes, not the full figure's ${full?.length}` : tail(b));
}
// (where the figure starts to fit is measured, not promised: 92 KB until the core took the pt-BR CSV reader, 2026-11-29)
ok(!!B.runin96.files['O.PDF'], '96 KB free is enough for a figure with contours', tail(B.runin96));

if (mode === 'record') { fs.writeFileSync(file, JSON.stringify(got, null, 1) + '\n'); console.log(`recorded ${Object.keys(got).length} figures -> ${path.relative(process.cwd(), file)}`); }
else if (!fs.existsSync(file)) ok(false, 'recorded figures', 'no test/modtest.json -- run with record');
else {
  const want = JSON.parse(fs.readFileSync(file, 'utf8'));
  for (const k of Object.keys(want)) ok(got[k] === want[k], `EXPORT ${k}: the recorded bytes`, got[k] ? `${got[k]} vs ${want[k]}` : 'not written');
}
console.log(`modtest: ${fails ? fails + ' failed' : 'all passed'} (${Math.round((Date.now() - t0) / 1000)} s, ${boots.length} DOSBoxes)`);
process.exit(fails ? 1 : 0);
