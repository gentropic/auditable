#!/usr/bin/env node
// core/ttf.c on its own, on the fonts Windows ships (C:\Windows\Fonts; skipped where they aren't): the characters
// found (Latin, Chinese through cmap format 4, an emoji through format 12), the embedding permission, an outline for
// each, and the subset checked against the font it came from -- its directory, every table's checksum and the
// file's (head's checkSumAdjustment), loca against glyf, the glyph counts in maxp and hhea, and each glyph's bytes
// the original's (a composite's parts renumbered, as the map says).
//   node tools/starstereo/test/ttftest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'ttftest');
fs.rmSync(work, { recursive: true, force: true });
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'ttftest.exe' : 'ttftest');
const core = path.join(root, 'core');
execFileSync('clang', ['-std=c89', '-pedantic', '-Werror=declaration-after-statement', '-O2', '-Wall', '-Wno-deprecated-declarations', '-I' + core, '-o', exe,
  path.join(here, 'ttftest.c'), path.join(core, 'ttf.c'), path.join(core, 'fileio.c')], { stdio: 'inherit' });

let fails = 0, n = 0;
const check = (what, ok, detail) => { n++; console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}`); if (!ok) { fails++; if (detail !== undefined) console.log(String(detail).split('\n').map((l) => '        | ' + l).join('\n')); } };

// a font's tables (a .TTC: its first face)
function tables(b) {
  let at = 0;
  if (b.toString('latin1', 0, 4) === 'ttcf') at = b.readUInt32BE(12);
  const n = b.readUInt16BE(at + 4), t = {};
  for (let k = 0; k < n; k++) { const r = at + 12 + 16 * k; t[b.toString('latin1', r, r + 4)] = { sum: b.readUInt32BE(r + 4), off: b.readUInt32BE(r + 8), len: b.readUInt32BE(r + 12) }; }
  return t;
}
const tsum = (b, off, len) => { let s = 0; for (let k = 0; k < len; k += 4) { let w = 0; for (let j = 0; j < 4; j++) w = w * 256 + (k + j < len ? b[off + k + j] : 0); s = (s + w) >>> 0; } return s; };
function glyphs(b, t) {                       // each glyph's bytes, by loca
  const long = b.readInt16BE(t.head.off + 50) !== 0, ng = b.readUInt16BE(t.maxp.off + 4), out = [];
  for (let g = 0; g < ng; g++) {
    const a = long ? b.readUInt32BE(t.loca.off + 4 * g) : 2 * b.readUInt16BE(t.loca.off + 2 * g);
    const z = long ? b.readUInt32BE(t.loca.off + 4 * g + 4) : 2 * b.readUInt16BE(t.loca.off + 2 * g + 2);
    out.push(b.subarray(t.glyf.off + a, t.glyf.off + z));
  }
  return out;
}
// a composite's parts: the places of their glyph numbers
function parts(d) {
  const at = [];
  if (d.length < 10 || d.readInt16BE(0) >= 0) return at;
  let p = 10;
  for (;;) {
    const fl = d.readUInt16BE(p); at.push(p + 2);
    p += 4 + ((fl & 1) ? 4 : 2) + ((fl & 8) ? 2 : (fl & 0x40) ? 4 : (fl & 0x80) ? 8 : 0);
    if (!(fl & 0x20)) break;
  }
  return at;
}

const FONTS = [
  ['arial.ttf', 'Ação Łódź ½', 'Latin: accented letters (composites: their parts come along)'],
  ['msyh.ttc', '节理 岩性', 'Microsoft YaHei (a .TTC\'s first face): Chinese, cmap format 4'],
  ['seguiemj.ttf', '🌋🦖', 'Segoe UI Emoji: past the BMP, cmap format 12'],
];
for (const [file, text, what] of FONTS) {
  const font = path.join(process.env.WINDIR || 'C:\\Windows', 'Fonts', file);
  if (!fs.existsSync(font)) { console.log(`skip  ${file}: not on this machine`); continue; }
  const txt = path.join(work, file + '.txt'), sub = path.join(work, file + '.sub');
  fs.writeFileSync(txt, text);
  const out = execFileSync(exe, [font, txt, sub], { encoding: 'utf8' });
  const chars = out.split('\n').filter((l) => l.startsWith('char ')).map((l) => l.split(' '));
  const want = [...text].filter((c) => c !== ' ');
  check(`${file}: ${what} -- every character found, an outline each`,
    want.every((c) => chars.some((r) => parseInt(r[1], 16) === c.codePointAt(0) && r[3] !== '0' && Number(r[9]) > 0 && Number(r[9]) === Number(r[12]))), out);   // (moves: a contour each; as many closed)
  check(`${file}: embeddable (fsType allows a subset)`, / embed 1 /.test(out), out.split('\n')[0]);
  const s = fs.readFileSync(sub), o = fs.readFileSync(font), ts = tables(s), to = tables(o);
  const need = ['glyf', 'head', 'hhea', 'hmtx', 'loca', 'maxp'];
  check(`${file}: the subset's tables (${Object.keys(ts).join(' ')})`, need.every((k) => ts[k]), Object.keys(ts));
  check(`${file}: each table's checksum, and the file's`, Object.entries(ts).every(([k, v]) => k === 'head' || tsum(s, v.off, v.len) === v.sum)
    && tsum(s, 0, s.length) === 0xB1B0AFBA, Object.entries(ts).map(([k, v]) => `${k} ${v.sum.toString(16)} ${tsum(s, v.off, v.len).toString(16)}`).join('\n'));
  const map = out.split('\n').filter((l) => l.startsWith('map ')).map((l) => Number(l.split(' ')[2]));
  const ng = s.readUInt16BE(ts.maxp.off + 4);
  check(`${file}: ${ng} glyphs (maxp, hhea, loca, hmtx agree)`, ng === map.length && s.readUInt16BE(ts.hhea.off + 34) === ng
    && ts.loca.len === 4 * (ng + 1) && ts.hmtx.len === 4 * ng && s.readUInt32BE(ts.loca.off + 4 * ng) === ts.glyf.len, `${ng} ${map.length}`);
  const gs = glyphs(s, ts), go = glyphs(o, to);
  let bad = [];
  gs.forEach((d, k) => {
    const orig = Buffer.from(go[map[k]]), mine = Buffer.from(d.subarray(0, orig.length));
    for (const p of parts(orig)) orig.writeUInt16BE(map.indexOf(orig.readUInt16BE(p)), p);   // (its parts' numbers, the subset's)
    if (!orig.equals(mine) || d.length > ((orig.length + 3) & ~3)) bad.push(k);
  });
  check(`${file}: every glyph the original's (composites renumbered)`, bad.length === 0, `differ: ${bad.join(' ')}`);
  check(`${file}: each glyph's advance the original's`, map.every((g, k) => {
    const nh = (t, b) => b.readUInt16BE(t.hhea.off + 34), adv = (t, b, g) => b.readUInt16BE(t.hmtx.off + 4 * Math.min(g, nh(t, b) - 1));
    return adv(ts, s, k) === adv(to, o, g);
  }));
}
console.log(`\n${fails ? `${fails} FAILED of ${n}` : `all ${n} passed`}`);
process.exit(fails ? 1 : 0);
