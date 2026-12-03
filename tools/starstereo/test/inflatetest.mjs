#!/usr/bin/env node
// INFLATETEST -- core/inflate.c, natively (clang, test/inflatetest.c), held to others' deflate:
//   - node's zlib at every kind of block it makes (levels 0, 1, 6, 9: stored, fixed, dynamic; the RLE, Huffman-only
//     and fixed strategies), raw, zlib and gzip (and a gzip with every optional header field), and StarStereo's own
//     deflate (core/deflate.c), each undone to the very bytes, on inputs chosen to be hard;
//   - what isn't right said so, never taken: cut short anywhere, a checksum or a size wrong, a bad header, block type 3,
//     a distance back before the start, past the limit asked; and 60 000 damaged or made-up streams with nothing
//     crashing (run under ASan too: see the end)
//   node tools/starstereo/test/inflatetest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'inflatetest');
fs.mkdirSync(work, { recursive: true });
const core = path.join(root, 'core'), x = process.platform === 'win32' ? '.exe' : '';
const exe = path.join(work, 'inflatetest' + x), dz = path.join(work, 'deflatez' + x);
const cc = ['-std=c89', '-pedantic', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-deprecated-declarations', '-I' + core];
execFileSync('clang', [...cc, '-o', exe, path.join(here, 'inflatetest.c'), path.join(core, 'inflate.c'), path.join(core, 'deflate.c')], { stdio: 'inherit' });
execFileSync('clang', [...cc, '-o', dz, path.join(here, 'pngtest.c'), path.join(core, 'deflate.c'), path.join(core, 'png.c')], { stdio: 'inherit' });

let fails = 0;
const ok = (good, what, why) => { console.log(`${good ? 'ok  ' : 'FAIL'}  ${what}${good || !why ? '' : '  -- ' + why}`); if (!good) fails++; };
const f = (n) => path.join(work, n);
const RAW = 0, ZLIB = 1, GZIP = 2;
const undo = (data, wrap, most = 0) => {                  // -> { r, out }
  fs.writeFileSync(f('in.z'), data);
  if (fs.existsSync(f('out.bin'))) fs.unlinkSync(f('out.bin'));
  const [r] = execFileSync(exe, ['one', 'in.z', String(wrap), String(most), 'out.bin'], { cwd: work, encoding: 'utf8' }).trim().split(' ').map(Number);
  return { r, out: r === 0 ? fs.readFileSync(f('out.bin')) : null };
};
function rng(seed) { let s = seed >>> 0; return () => (s = (Math.imul(s, 1664525) + 1013904223) >>> 0) >>> 24; }
const noise = (n, seed) => { const r = rng(seed), b = Buffer.alloc(n); for (let i = 0; i < n; i++) b[i] = r(); return b; };
const repeat = (period, n, seed) => { const p = noise(period, seed), b = Buffer.alloc(n); for (let i = 0; i < n; i++) b[i] = p[i % period]; return b; };

const inputs = [
  ['nothing', Buffer.alloc(0)],
  ['one byte', Buffer.from([7])],
  ['100 000 of one byte', Buffer.alloc(100000, 9)],
  ['200 000 of noise', noise(200000, 1)],
  ['a period of 32 767 (the farthest back)', repeat(32767, 120000, 2)],
  ['text: core/gcs_run.c', fs.readFileSync(path.join(core, 'gcs_run.c'))],
  ['a megabyte of runs, noise and repeats', Buffer.concat(Array.from({ length: 30 }, (_, i) => i % 3 === 0 ? noise(20000 + i * 37, i) : i % 3 === 1 ? Buffer.alloc(30000 - i, i) : repeat(97 + i, 25000, i)))],
];
const kinds = [
  ['zlib -0 (stored)', (d) => zlib.deflateSync(d, { level: 0 }), ZLIB],
  ['zlib -1', (d) => zlib.deflateSync(d, { level: 1 }), ZLIB],
  ['zlib -6', (d) => zlib.deflateSync(d, { level: 6 }), ZLIB],
  ['zlib -9', (d) => zlib.deflateSync(d, { level: 9 }), ZLIB],
  ['zlib, fixed codes only', (d) => zlib.deflateSync(d, { strategy: zlib.constants.Z_FIXED }), ZLIB],
  ['zlib, Huffman only', (d) => zlib.deflateSync(d, { strategy: zlib.constants.Z_HUFFMAN_ONLY }), ZLIB],
  ['zlib, runs only (RLE)', (d) => zlib.deflateSync(d, { strategy: zlib.constants.Z_RLE }), ZLIB],
  ['raw deflate', (d) => zlib.deflateRawSync(d), RAW],
  ['gzip', (d) => zlib.gzipSync(d), GZIP],
  ["StarStereo's own deflate", (d) => { fs.writeFileSync(f('d.bin'), d); execFileSync(dz, ['z', 'd.bin', 'd.z'], { cwd: work }); return fs.readFileSync(f('d.z')); }, ZLIB],
];
for (const [kn, make, wrap] of kinds) {
  let good = 0, why = '';
  for (const [name, data] of inputs) {
    const { r, out } = undo(make(data), wrap);
    if (r === 0 && Buffer.compare(out, data) === 0) good++; else if (!why) why = `${name}: ${r === 0 ? 'other bytes' : 'code ' + r}`;
  }
  ok(good === inputs.length, `${kn}: ${good} of ${inputs.length} undone to the very bytes`, why);
}
{   // a gzip header with every optional part: FEXTRA, FNAME, FCOMMENT, FHCRC
  const data = inputs[5][1], body = zlib.deflateRawSync(data), t = Buffer.alloc(8);
  t.writeUInt32LE(zlib.crc32(data), 0); t.writeUInt32LE(data.length >>> 0, 4);
  const head = Buffer.concat([Buffer.from([31, 139, 8, 4 | 8 | 16 | 2, 0, 0, 0, 0, 0, 3, 5, 0]), Buffer.from('ABCDE'), Buffer.from('gcs_run.c\0'), Buffer.from('a comment\0'), Buffer.from([0x12, 0x34])]);
  const { r, out } = undo(Buffer.concat([head, body, t]), GZIP);
  ok(r === 0 && Buffer.compare(out, data) === 0, 'gzip with an extra field, a name, a comment and a header check: skipped, undone', `code ${r}`);
}

// ---- what isn't right: said, not taken ----
const text = inputs[5][1], z = zlib.deflateSync(text), g = zlib.gzipSync(text);
{   let bad = 0;
    for (let k = 0; k < z.length; k += Math.max(1, z.length >> 6)) { const { r } = undo(z.subarray(0, k), ZLIB); if (r === 0) bad++; }
    ok(bad === 0, 'a zlib stream cut short anywhere: never taken (64 places)', `${bad} taken`); }
{   const c = Buffer.from(z); c[c.length - 1] ^= 1; ok(undo(c, ZLIB).r === -3, "zlib: its Adler-32 wrong -- the check doesn't match"); }
{   const c = Buffer.from(g); c[c.length - 8] ^= 1; ok(undo(c, GZIP).r === -3, "gzip: its CRC-32 wrong -- the check doesn't match"); }
{   const c = Buffer.from(g); c[c.length - 4] ^= 1; ok(undo(c, GZIP).r === -3, "gzip: its size wrong -- the check doesn't match"); }
{   const c = Buffer.from(z); c[1] ^= 1; ok(undo(c, ZLIB).r === -2, 'zlib: a header that fails its own check -- not deflate'); }
{   const c = Buffer.from(z); c[0] = 0x79; ok(undo(c, ZLIB).r === -2, 'zlib: a method not 8 -- not deflate'); }
ok(undo(Buffer.from([0x07, 0, 0]), RAW).r === -2, 'block type 3 (reserved) -- not deflate');
{   // a fixed block whose first symbol is a match (length 3, distance 1): back before the start
  const bits = []; const put = (v, n) => { for (let i = 0; i < n; i++) bits.push((v >> i) & 1); }; const code = (c, n) => { for (let i = n - 1; i >= 0; i--) bits.push((c >> i) & 1); };
  put(1, 1); put(1, 2); code(1, 7); code(0, 5); code(0, 7);
  const b = Buffer.alloc(Math.ceil(bits.length / 8)); bits.forEach((v, i) => { b[i >> 3] |= v << (i & 7); });
  ok(undo(b, RAW).r === -2, 'a match back before the start -- not deflate');
}
ok(undo(zlib.deflateSync(Buffer.alloc(100000, 1)), ZLIB, 50000).r === -5, 'past the limit asked (100 000 bytes, 50 000 allowed) -- refused');
ok(undo(zlib.deflateSync(Buffer.alloc(100000, 1)), ZLIB, 100000).r === 0, '... and at it, taken');

// ---- damaged and made-up streams: nothing crashes ----
for (const [name, data, wrap] of [['zlib', z, ZLIB], ['gzip', g, GZIP], ['raw', zlib.deflateRawSync(inputs[6][1].subarray(0, 60000)), RAW]]) {
  fs.writeFileSync(f('fz.z'), data);
  let out = '', crashed = '';
  try { out = execFileSync(exe, ['fuzz', 'fz.z', String(wrap), '20000', String(name.length * 7919)], { cwd: work, encoding: 'utf8' }).trim(); } catch (e) { crashed = String(e.status) + ' ' + (e.stderr || ''); }
  const t = out.split(' ').map(Number);
  ok(!crashed && t.length === 6, `20 000 damaged ${name} streams: none crashed (${t[0]} came out, ${t[1]} cut short, ${t[2]} not deflate, ${t[3]} failed their check, ${t[5]} past 4 MB)`, crashed);
}
// (under AddressSanitizer: gcc -fsanitize=address,undefined test/inflatetest.c core/inflate.c core/deflate.c, the
//  same fuzz -- done by hand in WSL when inflate.c changes)
console.log(fails ? `inflatetest: ${fails} FAILED` : 'inflatetest: all passed');
process.exit(fails ? 1 : 0);
