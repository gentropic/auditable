// DATA.MJS -- the cover's data, from StarStereo itself: the road cut (JOINTS.CSV, as the guide's samples write it),
// its sets as `sets auto` finds them, each plane's dip direction, dip and set -- asked of the engine through /PIPE
// (STAR30's, built natively), so every dot on the cover is the program's own answer. Into cover.json.
//   node tools/starstereo/docs/manual/cover/data.mjs
import { execFileSync, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { writeData } from '../data.mjs';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..', '..', '..');
const work = path.join(root, 'build', 'cover');
fs.mkdirSync(work, { recursive: true });
const dirs = ['core', 'dos'].map((d) => path.join(root, d));
const exe = path.join(work, process.platform === 'win32' ? 'star30.exe' : 'star30');
const sources = dirs.flatMap((d) => fs.readdirSync(d).filter((f) => f.endsWith('.c') && f !== 'more.c').map((f) => path.join(d, f)));
execFileSync('clang', ['-std=c89', '-O2', '-w', ...dirs.map((d) => '-I' + d), '-o', exe, ...sources], { stdio: 'inherit' });
writeData(work);
fs.writeFileSync(path.join(work, 'C.GCS'), 'gcs 1\nfor each r in rows()\n  print r.dipdir, r.dip, r.set\nnext\n');
const out = spawnSync(exe, ['JOINTS.CSV', '/PIPE'], { cwd: work, input: 'sets auto\r\nrun C.GCS\r\n', encoding: 'utf8' }).stdout;
const replies = out.replace(/\r\n/g, '\n').split('\n');
const rows = [];
let seen = 0;
for (const l of replies) {                               // (the second reply: the script's lines, then ok)
  if (l === 'ok') { seen++; continue; }
  if (seen !== 1) continue;
  const m = l.trim().split(/\s+/).map(Number);
  if (m.length >= 3 && m.every(Number.isFinite)) rows.push({ dd: m[0], dip: m[1], set: m[2] });
}
if (rows.length < 150) throw new Error(`only ${rows.length} rows came back:\n${out.slice(0, 600)}`);
const sets = {};
for (const r of rows) sets[r.set] = (sets[r.set] || 0) + 1;
fs.writeFileSync(path.join(here, 'cover.json'), JSON.stringify({ source: 'JOINTS.CSV, sets auto', planes: rows }, null, 1));
console.log(`cover.json: ${rows.length} planes; by set ${JSON.stringify(sets)}`);
