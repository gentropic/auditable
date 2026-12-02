#!/usr/bin/env node
// The PDFs STAR93 writes, read back by others (Windows: STAR93 /PIPE exports them; built first, node build.mjs): a figure
// of plain Latin is PDF 1.0 with Helvetica alone (as it always was); one with Chinese, Polish past WinAnsi or an emoji
// is PDF 1.2 with the letters embedded (Type0, CIDFontType2, the subset as FontFile2, a ToUnicode map); with every
// font taken as one its maker keeps from embedding (STAR93_OUTLINES=1) the letters are outlines with their text on top,
// invisible, in a Type 3 font -- still 1.2. Each read back as its text by pdf.js (ext/pdfjs, in Node) and by Ghostscript
// where it is installed (gswin64c on the PATH, or GS=...): the name of the data, its first line in the panel.
//   node tools/starstereo/test/pdftest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..'), repo = path.join(root, '..', '..');
if (process.platform !== 'win32') { console.log('skip: STAR93 runs on Windows'); process.exit(0); }
const exe = path.join(root, 'build', 'win', 'STAR93.EXE');
if (!fs.existsSync(exe)) { console.log('no build/win/STAR93.EXE: node build.mjs first'); process.exit(1); }
const work = path.join(root, 'build', 'pdftest');
fs.rmSync(work, { recursive: true, force: true });
fs.mkdirSync(work, { recursive: true });

let fails = 0, n = 0;
const check = (what, ok, detail) => { n++; console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}`); if (!ok) { fails++; if (detail !== undefined) console.log(String(detail).split('\n').map((l) => '        | ' + l).join('\n')); } };

// pdf.js, in Node (its worker in-process; no canvas needed for text)
const req = createRequire(import.meta.url), vendor = path.join(repo, 'ext', 'pdfjs', 'vendor');
globalThis.pdfjsWorker = req(path.join(vendor, 'pdf.worker.min.js'));
const pdfjs = req(path.join(vendor, 'pdf.min.js'));
const warn = console.warn; console.warn = () => {};   // (its optional modules, missing in Node: not ours)
async function pdfjsName(file) {                      // the panel's first line: the data's name
  const doc = await pdfjs.getDocument({ data: new Uint8Array(fs.readFileSync(file)), isEvalSupported: false, verbosity: 0 }).promise;
  const tc = await (await doc.getPage(1)).getTextContent();
  const lines = new Map();
  for (const it of tc.items) { const y = Math.round(it.transform[5]); if (!lines.has(y)) lines.set(y, []); lines.get(y).push([it.transform[4], it.str]); }
  const ys = [...lines.keys()].sort((a, b) => b - a);
  return lines.get(ys[1]).sort((a, b) => a[0] - b[0]).map((x) => x[1]).join('');   // (the top line is the net's N)
}
const GS = process.env.GS || ['C:\\Program Files\\gs'].flatMap((d) => fs.existsSync(d) ? fs.readdirSync(d).map((v) => path.join(d, v, 'bin', 'gswin64c.exe')) : []).find((f) => fs.existsSync(f));
const gsName = (file) => {
  const out = file + '.txt';
  execFileSync(GS, ['-q', '-dSAFER', '-dBATCH', '-dNOPAUSE', '-sDEVICE=txtwrite', '-sOutputFile=' + out, file], { stdio: 'ignore' });
  return fs.readFileSync(out, 'utf8').split(/\r?\n/)[0].replace(/^ *N +/, '').trim();
};

const rows = fs.readFileSync(path.join(root, 'build', 'cmdtest', 'JOINTS.CSV'), 'utf8').trim().split(/\r?\n/).slice(1, 21);
const make = (name, header = 'dipdir,dip') => { fs.writeFileSync(path.join(work, name), [header, ...rows].join('\r\n') + '\r\n'); return name; };
const exportPdf = (data, out, env = {}) => {
  execFileSync(exe, ['-PIPE', data], { cwd: work, input: `pdf ${out}\n`, env: { ...process.env, ...env }, encoding: 'utf8' });
  return fs.readFileSync(path.join(work, out));
};

const CASES = [
  ['plain', make('Joints.csv'), {}, '1.0', false, false],
  ['Chinese and Polish', make('节理 Łódź.csv'), {}, '1.2', true, false],
  ['an emoji', make('emoji 🌋.csv'), {}, '1.2', true, false],
  ['outlines (STAR93_OUTLINES)', make('外 Łódź.csv'), { STAR93_OUTLINES: '1' }, '1.2', false, true],
];
for (const [what, data, env, ver, embeds, invisible] of CASES) {
  const out = `case${CASES.findIndex((c) => c[1] === data)}.pdf`;
  const pdf = exportPdf(data, out, env), s = pdf.toString('latin1');
  check(`${what}: PDF ${ver}`, s.startsWith(`%PDF-${ver}\n`), s.slice(0, 9));
  check(`${what}: ${embeds ? 'fonts embedded (Type0, CIDFontType2, FontFile2, ToUnicode)' : 'nothing embedded'}`,
    embeds ? /\/Subtype \/Type0/.test(s) && /\/CIDFontType2/.test(s) && /\/FontFile2/.test(s) && /\/ToUnicode/.test(s) : !/\/FontFile2/.test(s));
  if (invisible) check(`${what}: the outlines' text invisible on top (a Type 3 font, 3 Tr, put back)`, /\/Subtype \/Type3/.test(s) && /3 Tr \/FI/.test(s) && /Tj 0 Tr ET/.test(s));
  const name = data.replace(/\.csv$/, '.csv');
  const got = await pdfjsName(path.join(work, out));
  check(`${what}: pdf.js reads "${name}"`, got === name, got);
  if (GS && !/[\u{10000}-\u{10FFFF}]/u.test(name)) {      // (Ghostscript writes a pair's halves as CESU-8: its own)
    const g = gsName(path.join(work, out));
    check(`${what}: Ghostscript reads "${name}"`, g === name, g);
  }
}
if (!GS) console.log('skip  Ghostscript: not installed');
console.warn = warn;
console.log(`\n${fails ? `${fails} FAILED of ${n}` : `all ${n} passed`}`);
process.exit(fails ? 1 : 0);
