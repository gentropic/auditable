#!/usr/bin/env node
// The DOS edition's pictures and reports, as hashes: a matrix of data × screen × projection × contours,
// run through a NATIVE build of the program (clang; the DOS build is byte-identical to it by the batch PCX
// check). Refactors of the engine must leave every hash as it was.
//   node tools/starstereo/test/identity.mjs record   → test/identity.json (the baseline)
//   node tools/starstereo/test/identity.mjs check    → compares; exits 1 on any difference
import { execFileSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { TOCHER } from '../../wuffle/src/samples.js';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const mode = process.argv[2] || 'check';
const work = path.join(root, 'build', 'identity');
fs.mkdirSync(work, { recursive: true });

// the program's sources: wherever they live now (src/ before the split; core/ + dos/ after)
const dirs = ['src', 'core', 'dos'].map((d) => path.join(root, d)).filter((d) => fs.existsSync(d));
const sources = dirs.flatMap((d) => fs.readdirSync(d).filter((f) => f.endsWith('.c') && f !== 'more.c').map((f) => path.join(d, f)));
const exe = path.join(work, process.platform === 'win32' ? 'starster.exe' : 'starster');
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', ...dirs.map((d) => '-I' + d), '-o', exe, ...sources], { stdio: 'inherit' });

// the data: Tocher's 200 planes; a few planes and lines mixed (great circles drawn, auto); lines only
const planes = TOCHER.split('\n').filter((l) => /^\d/.test(l)).map((l) => l.split(',').slice(0, 2).join(' ')).join('\r\n') + '\r\n';
const mixed = 'type,dip_dir_or_trend,dip_or_plunge,label\r\nplane,045,30,a\r\nplane,120,60,b\r\nplane,300,15,c\r\nline,200,40,d\r\nline,010,05,e\r\nplane,180,88,f\r\n';
const lines = 'trend,plunge\r\n' + Array.from({ length: 40 }, (_, i) => `${(30 + i * 9) % 360},${10 + (i * 7) % 75}`).join('\r\n') + '\r\n';
fs.writeFileSync(path.join(work, 'PLANES.DAT'), planes);
fs.writeFileSync(path.join(work, 'MIXED.CSV'), mixed);
fs.writeFileSync(path.join(work, 'LINES.CSV'), lines);

const cases = [];
for (const data of ['PLANES.DAT', 'MIXED.CSV', 'LINES.CSV'])
  for (const scr of ['/12', '/X'])
    for (const pj of ['/SCHMIDT', '/WULFF'])
      for (const ct of [null, '/KAMB', '/PCT'])
        cases.push([data, scr, pj, ...(ct ? [ct] : [])]);
cases.push(['MIXED.CSV', '/12', '/SCHMIDT', '/L'], ['MIXED.CSV', '/12', '/WULFF', '/P', '/KAMB']);

const md5 = (b) => crypto.createHash('md5').update(b).digest('hex');
const got = {};
for (const c of cases) {
  const pcx = path.join(work, 'out.pcx');
  if (fs.existsSync(pcx)) fs.unlinkSync(pcx);
  const report = execFileSync(exe, [...c, '/BATCH', '/PCX', 'out.pcx'], { cwd: work, encoding: 'latin1' });
  got[c.join(' ')] = { pcx: md5(fs.readFileSync(pcx)), report: md5(report.replace(/\r\n/g, '\n')) };
}
// the figure exports (core/export.c): EPS, PDF, DXF, HP-GL of two cases, as hashes
for (const c of [['PLANES.DAT', '/KAMB'], ['MIXED.CSV', '/WULFF', '/PCT']])
  for (const f of ['EPS', 'PDF', 'DXF', 'HPGL']) {
    const out = path.join(work, 'out.' + f.toLowerCase());
    if (fs.existsSync(out)) fs.unlinkSync(out);
    execFileSync(exe, [...c, '/' + f, 'out.' + f.toLowerCase()], { cwd: work, encoding: 'latin1' });
    got[`EXPORT ${f} ${c.join(' ')}`] = { file: md5(fs.readFileSync(out)) };
    cases.push(['EXPORT']);
  }
const file = path.join(here, 'identity.json');
if (mode === 'record') { fs.writeFileSync(file, JSON.stringify(got, null, 1) + '\n'); console.log(`recorded ${cases.length} cases → ${path.relative(process.cwd(), file)}`); process.exit(0); }
const want = JSON.parse(fs.readFileSync(file, 'utf8'));
let bad = 0;
for (const [k, v] of Object.entries(want)) {
  const g = got[k];
  if (!g) { console.log(`MISSING  ${k}`); bad++; continue; }
  if (g.pcx !== v.pcx) { console.log(`PICTURE  ${k}`); bad++; }
  if (g.report !== v.report) { console.log(`REPORT   ${k}`); bad++; }
  if (g.file !== v.file) { console.log(`EXPORT   ${k}`); bad++; }
}
console.log(bad ? `identity: ${bad} difference(s) in ${cases.length} cases` : `identity: all ${cases.length} cases identical (pictures and reports)`);
process.exit(bad ? 1 : 0);
