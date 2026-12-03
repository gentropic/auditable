#!/usr/bin/env node
// The PDFs STAR93 writes, read back by others (Windows: STAR93 /PIPE exports them; built first, node build.mjs): a figure
// of plain Latin is PDF 1.2 with Helvetica alone (1.2 for its page compressed: FlateDecode); one with Chinese, Polish past
// WinAnsi or an emoji is PDF 1.2 with the letters embedded (Type0, CIDFontType2, the subset as FontFile2, a ToUnicode map); with every
// font taken as one its maker keeps from embedding (STAR93_OUTLINES=1) the letters are outlines with their text on top,
// invisible, in a Type 3 font -- still 1.2. Each read back as its text by pdf.js (ext/pdfjs, in Node) and by Ghostscript
// where it is installed (gswin64c on the PATH, or GS=...): the name of the data, its first line in the panel.
//   node tools/starstereo/test/pdftest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import zlib from 'node:zlib';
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

// a PDF's streams as they read: each with /Filter /FlateDecode inflated (its bytes: from "stream" to "endstream")
const streams = (pdf) => {
  const s = pdf.toString('latin1'), out = [];
  for (let i = s.indexOf('stream\n'); i >= 0; i = s.indexOf('stream\n', i + 1)) {
    if (s.slice(i - 3, i) === 'end') continue;
    const a = i + 7, e = s.indexOf('\nendstream', a), dict = s.slice(s.lastIndexOf('obj', i), i), zip = /\/FlateDecode/.test(dict);
    out.push({ dict, zip, data: zip ? zlib.inflateSync(pdf.subarray(a, e)) : pdf.subarray(a, e) });
  }
  return out;
};
const CASES = [
  ['plain', make('Joints.csv'), {}, '1.2', false, false],
  ['Chinese and Polish', make('节理 Łódź.csv'), {}, '1.2', true, false],
  ['an emoji', make('emoji 🌋.csv'), {}, '1.2', true, false],
  ['outlines (STAR93_OUTLINES)', make('外 Łódź.csv'), { STAR93_OUTLINES: '1' }, '1.2', false, true],
];
for (const [what, data, env, ver, embeds, invisible] of CASES) {
  const out = `case${CASES.findIndex((c) => c[1] === data)}.pdf`;
  const pdf = exportPdf(data, out, env), s = pdf.toString('latin1'), st = streams(pdf), page = st.find((x) => /^obj\n<< \/Length 6 0 R/.test(x.dict));
  check(`${what}: its page compressed (FlateDecode), ${pdf.length} bytes`, page && page.zip && /0\.1 0 0 0\.1 0 0 cm/.test(page.data.toString('latin1')));
  check(`${what}: PDF ${ver}`, s.startsWith(`%PDF-${ver}\n`), s.slice(0, 9));
  check(`${what}: ${embeds ? 'fonts embedded (Type0, CIDFontType2, FontFile2, ToUnicode)' : 'nothing embedded'}`,
    embeds ? /\/Subtype \/Type0/.test(s) && /\/CIDFontType2/.test(s) && /\/FontFile2/.test(s) && /\/ToUnicode/.test(s) : !/\/FontFile2/.test(s));
  if (invisible) { const pg = page ? page.data.toString('latin1') : '';
    check(`${what}: the outlines' text invisible on top (a Type 3 font, 3 Tr, put back)`, /\/Subtype \/Type3/.test(s) && /3 Tr \/FI/.test(pg) && /Tj 0 Tr ET/.test(pg)); }
  const name = data.replace(/\.csv$/, '.csv');
  const got = await pdfjsName(path.join(work, out));
  check(`${what}: pdf.js reads "${name}"`, got === name, got);
  if (GS && !/[\u{10000}-\u{10FFFF}]/u.test(name)) {      // (Ghostscript writes a pair's halves as CESU-8: its own)
    const g = gsName(path.join(work, out));
    check(`${what}: Ghostscript reads "${name}"`, g === name, g);
  }
}
if (!GS) console.log('skip  Ghostscript: not installed');

// the archival PDF (pdfa FILE): PDF/A-3B's parts, and the data inside it read back out by pdf.js
{
  const data = make('节理 archival.csv', 'dipdir,dip,岩性');
  execFileSync(exe, ['-PIPE', data], { cwd: work, input: 'pdfa arch.pdf\n', encoding: 'utf8' });
  const pdf = fs.readFileSync(path.join(work, 'arch.pdf')), s = pdf.toString('latin1');
  check('archival: PDF 1.7, its line of high bytes', s.startsWith('%PDF-1.7\n%\xE2\xE3\xCF\xD3\n'), JSON.stringify(s.slice(0, 16)));
  check('archival: no Helvetica in the page\'s fonts (every letter embedded)', !/\/F1 5 0 R/.test(s) && /\/FontFile2/.test(s));
  check('archival: an sRGB output intent with its profile, XMP saying PDF/A-3B, an ID', /\/S \/GTS_PDFA1/.test(s) && /\/DestOutputProfile 9 0 R/.test(s)
    && /<pdfaid:part>3<\/pdfaid:part><pdfaid:conformance>B<\/pdfaid:conformance>/.test(s) && /\/ID \[<[0-9A-F]{32}> <[0-9A-F]{32}>\]/.test(s));
  check('archival: the data as its Source (/AF, /AFRelationship, text/csv with its date)', /\/AF \[10 0 R\]/.test(s) && /\/AFRelationship \/Source/.test(s)
    && /\/Subtype \/text#2Fcsv \/Params << \/Size \d+ \/ModDate \(D:\d{14}Z\)/.test(s));
  const doc = await pdfjs.getDocument({ data: new Uint8Array(pdf), isEvalSupported: false, verbosity: 0 }).promise;
  const att = Object.values(await doc.getAttachments() || {});
  const csv = att.length ? Buffer.from(att[0].content).toString('utf8') : '';
  check('archival: pdf.js finds the data inside -- "节理 archival.csv", its rows (the header in UTF-8)', att.length === 1 && att[0].filename === '节理 archival.csv'
    && /岩性/.test(csv) && csv.split('\n').filter((l) => /^plane,/.test(l)).length === rows.length, att.map((a) => a.filename) + '\n' + csv.slice(0, 200));
  {   // the output intent's profile: the ICC's sRGB2014.icc, whole (its licence: embedded without restriction, unaltered)
    const icc = streams(pdf).find((x) => /^obj\n<< \/N 3 /.test(x.dict));
    const { createHash } = await import('node:crypto');
    const h = icc ? createHash('sha256').update(icc.data).digest('hex') : 'no profile';
    check('archival: its profile the ICC\'s sRGB2014.icc, unaltered (sha256 384b832d...)', h === '384b832de3412066743b52a75ee906b6fb9fb8d9e09e936fc2c43223815c6e0a', h);
    check('archival: made by StarStereo 93, as its metadata says', /<xmp:CreatorTool>StarStereo 93<\/xmp:CreatorTool>/.test(s));
  }
  const md = await doc.getMetadata();
  check('archival: its title in the metadata', md.metadata && md.metadata.get('dc:title') === '节理 archival.csv', md.metadata && md.metadata.get('dc:title'));
  check('archival: pdf.js reads its name', await pdfjsName(path.join(work, 'arch.pdf')) === '节理 archival.csv');
  // veraPDF, the PDF Association's validator, where it is installed (VERAPDF=its verapdf.bat; else ~/opt/verapdf, with
  // a Java runtime on the PATH or in ~/opt/jre21): its verdict on PDF/A-3B, for this one and the outlines' one
  const home = process.env.USERPROFILE || '', vera = process.env.VERAPDF || path.join(home, 'opt', 'verapdf', 'verapdf.bat');
  if (fs.existsSync(vera)) {
    const jre = path.join(home, 'opt', 'jre21'), jbin = fs.existsSync(jre) ? fs.readdirSync(jre).map((d) => path.join(jre, d, 'bin')).find((d) => fs.existsSync(path.join(d, 'java.exe'))) : null;
    const env = { ...process.env, PATH: (jbin ? jbin + path.delimiter : '') + process.env.PATH };
    execFileSync(exe, ['-PIPE', make('外 outlines.csv')], { cwd: work, input: 'pdfa arch-outlines.pdf\n', env: { ...process.env, STAR93_OUTLINES: '1' }, encoding: 'utf8' });
    for (const f of ['arch.pdf', 'arch-outlines.pdf']) {
      const v = execFileSync('cmd', ['/c', vera, '-f', '3b', '--format', 'text', path.join(work, f)], { env, encoding: 'utf8' });
      check(`archival: veraPDF says PDF/A-3B -- ${f === 'arch.pdf' ? 'embedded fonts' : 'outlines, their text in a Type 3 font'}`, /^PASS /.test(v.trim()), v);
    }
  } else console.log('skip  veraPDF: not installed (VERAPDF=..., or ~/opt/verapdf)');
}
console.warn = warn;
console.log(`\n${fails ? `${fails} FAILED of ${n}` : `all ${n} passed`}`);
process.exit(fails ? 1 : 0);
