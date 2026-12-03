#!/usr/bin/env node
// PNGTEST -- core/deflate.c and core/png.c, natively (clang, test/pngtest.c), held to other people's code:
//   - deflate: what it makes, inflated by node's zlib, is the input byte for byte -- for inputs chosen to break it
//     (empty, one byte, long runs, noise, repeats a whisker either side of the 32 KB window, a megabyte crossing the
//     window's slide many times, text, a net picture's pixels) fed in pieces of varied sizes; its size beside zlib's;
//   - PNG: each file read back here as a decoder must (signature, every chunk's CRC, IHDR, PLTE, the IDATs inflated,
//     the five filters undone) gives the very pixels: STAR30's own nets (the native build, as identity runs it), as
//     a palette picture and as RGB in all four of a bitmap's layouts, and RGB of more than 256 colours (the filters).
//   node tools/starstereo/test/pngtest.mjs
import { execFileSync, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';
import { readPcx } from './pcx2png.mjs';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'pngtest');
fs.mkdirSync(work, { recursive: true });
const core = path.join(root, 'core');
const exe = path.join(work, 'pngtest' + (process.platform === 'win32' ? '.exe' : ''));
execFileSync('clang', ['-std=c89', '-pedantic', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-deprecated-declarations', '-I' + core, '-o', exe,
  path.join(here, 'pngtest.c'), path.join(core, 'deflate.c'), path.join(core, 'png.c')], { stdio: 'inherit' });

let fails = 0;
const ok = (good, what, why) => { console.log(`${good ? 'ok  ' : 'FAIL'}  ${what}${good || !why ? '' : '  -- ' + why}`); if (!good) fails++; };
const f = (n) => path.join(work, n);
const run = (...a) => execFileSync(exe, a, { cwd: work });
function rng(seed) { let s = seed >>> 0; return () => (s = (Math.imul(s, 1664525) + 1013904223) >>> 0) >>> 24; }
const noise = (n, seed) => { const r = rng(seed), b = Buffer.alloc(n); for (let i = 0; i < n; i++) b[i] = r(); return b; };
const repeat = (period, n, seed) => { const p = noise(period, seed), b = Buffer.alloc(n); for (let i = 0; i < n; i++) b[i] = p[i % period]; return b; };

// ---- Huffman's code lengths, directly (test/hufftest.c): capped, and complete ----
{
  const hx = path.join(work, 'hufftest' + (process.platform === 'win32' ? '.exe' : ''));
  execFileSync('clang', ['-std=c89', '-O2', '-Wno-unused-function', '-I' + core, '-o', hx, path.join(here, 'hufftest.c')], { stdio: 'inherit' });
  let out = '', good = true;
  try { out = execFileSync(hx, { encoding: 'utf8' }); } catch (e) { out = (e.stdout || '') + (e.stderr || ''); good = false; }
  for (const l of out.trim().split(/\r?\n/)) console.log(l);
  if (!good) fails++;
}

// ---- deflate ----
const inputs = [
  ['nothing', Buffer.alloc(0)],
  ['one byte', Buffer.from([65])],
  ['two bytes', Buffer.from([0, 0])],
  ['100 000 of one byte (a run 258 at a time)', Buffer.alloc(100000, 7)],
  ['200 000 of noise (nothing to match)', noise(200000, 1)],
  ['a period of 32 506', repeat(32768 - 262, 200000, 3)],
  ['a period of 32 767 (the farthest a match may reach)', repeat(32767, 200000, 3)],
  ['a period of 32 768 (the window)', repeat(32768, 200000, 4)],
  ['a period of 40 000 (past the window)', repeat(40000, 200000, 5)],
  ['65 535 bytes (the window full but one: the input starts at 1)', repeat(1000, 65535, 6)],
  ['65 536 bytes', repeat(1000, 65536, 6)],
  ['65 537 bytes', repeat(1000, 65537, 6)],
  ['a megabyte, runs and noise and repeats (the window slid 30 times)', Buffer.concat(Array.from({ length: 40 }, (_, i) => i % 3 === 0 ? noise(20000 + i * 37, i) : i % 3 === 1 ? Buffer.alloc(30000 - i, i) : repeat(97 + i, 25000, i)))],
  ['text: core/gcs_run.c', fs.readFileSync(path.join(core, 'gcs_run.c'))],
  // a byte i as often as the i-th Fibonacci number: Huffman would want codes 25 bits long, deflate allows 15
  ['bytes counted as Fibonacci numbers (codes past 15 bits, cut down)', (() => {
    const fib = [1, 1]; while (fib.length < 25) fib.push(fib[fib.length - 1] + fib[fib.length - 2]);
    const r = rng(9), parts = fib.flatMap((n, i) => Array(Math.min(n, 60000)).fill(i));
    for (let i = parts.length - 1; i > 0; i--) { const j = (r() * 256 + r()) % (i + 1); [parts[i], parts[j]] = [parts[j], parts[i]]; }
    return Buffer.from(parts);
  })()],
  ['300 000 bytes of four values (blocks ended by 16 K symbols, not the window)', (() => { const r = rng(10), b = Buffer.alloc(300000); for (let i = 0; i < b.length; i++) b[i] = 65 + (r() & 3); return b; })()],
];
for (const [name, data] of inputs) {
  fs.writeFileSync(f('in.bin'), data);
  run('z', 'in.bin', 'out.z');
  const z = fs.readFileSync(f('out.z'));
  let back, err = '';
  try { back = zlib.inflateSync(z); } catch (e) { err = e.message; }
  const theirs = zlib.deflateSync(data, { level: 6 }).length;
  ok(back && Buffer.compare(back, data) === 0, `deflate: ${name}: ${data.length} -> ${z.length} bytes (zlib -6: ${theirs})`, err || 'inflated to something else');
}

// ---- PNG: a decoder, as strict as one should be ----
const crcT = Array.from({ length: 256 }, (_, i) => { let c = i; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
const crc = (b) => { let c = 0xFFFFFFFF; for (const x of b) c = crcT[(c ^ x) & 255] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
function decode(buf) {                                  // -> { w, h, ctype, rgb: top-down RGB }
  if (Buffer.compare(buf.subarray(0, 8), Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]))) throw new Error('no PNG signature');
  let p = 8, ih, pal, idat = [], ended = false;
  while (p < buf.length) {
    const n = buf.readUInt32BE(p), type = buf.toString('latin1', p + 4, p + 8), d = buf.subarray(p + 8, p + 8 + n);
    if (crc(buf.subarray(p + 4, p + 8 + n)) !== buf.readUInt32BE(p + 8 + n)) throw new Error(`${type}: a bad CRC`);
    if (type === 'IHDR') ih = d; else if (type === 'PLTE') pal = d; else if (type === 'IDAT') idat.push(d); else if (type === 'IEND') { ended = true; break; }
    p += 12 + n;
  }
  if (!ih || !ended || !idat.length) throw new Error('a chunk missing');
  const w = ih.readUInt32BE(0), h = ih.readUInt32BE(4), ctype = ih[9], bpp = ctype === 2 ? 3 : 1;
  if (ih[8] !== 8 || ih[10] || ih[11] || ih[12] || (ctype !== 2 && ctype !== 3)) throw new Error('IHDR unexpected');
  if (ctype === 3 && (!pal || pal.length % 3)) throw new Error('a palette picture without its palette');
  const raw = zlib.inflateSync(Buffer.concat(idat)), rb = w * bpp + 1;
  if (raw.length !== rb * h) throw new Error(`${raw.length} bytes of rows, not ${rb * h}`);
  const out = Buffer.alloc(w * bpp * h), filters = new Set();
  for (let y = 0; y < h; y++) {
    const t = raw[y * rb]; filters.add(t);
    for (let i = 0; i < w * bpp; i++) {
      const x = raw[y * rb + 1 + i], a = i >= bpp ? out[y * w * bpp + i - bpp] : 0, b = y ? out[(y - 1) * w * bpp + i] : 0, c = y && i >= bpp ? out[(y - 1) * w * bpp + i - bpp] : 0;
      let v;
      if (t === 0) v = x; else if (t === 1) v = x + a; else if (t === 2) v = x + b; else if (t === 3) v = x + ((a + b) >> 1);
      else if (t === 4) { const pp = a + b - c, pa = Math.abs(pp - a), pb = Math.abs(pp - b), pc = Math.abs(pp - c); v = x + (pa <= pb && pa <= pc ? a : pb <= pc ? b : c); }
      else throw new Error(`filter ${t}`);
      out[y * w * bpp + i] = v & 255;
    }
  }
  if (ctype === 2) return { w, h, ctype, rgb: out, filters };
  const rgb = Buffer.alloc(w * h * 3);
  for (let i = 0; i < w * h; i++) { if (out[i] * 3 >= pal.length) throw new Error('an index past the palette'); pal.copy(rgb, i * 3, out[i] * 3, out[i] * 3 + 3); }
  return { w, h, ctype, rgb, filters, ncolours: pal.length / 3 };
}
function check(what, file, w, h, want, ctype) {
  let d, err = '';
  try { d = decode(fs.readFileSync(f(file))); } catch (e) { err = e.message; }
  ok(d && d.w === w && d.h === h && d.ctype === ctype && Buffer.compare(d.rgb, want) === 0,
    `${what}: ${fs.statSync(f(file)).size} bytes, ${ctype === 3 ? `a palette of ${d && d.ncolours}` : 'RGB, filters ' + (d ? [...d.filters].sort().join(' ') : '?')}`, err || 'other pixels');
}
// as a bitmap would hand them over: blue first or not, the bottom row first or not
function layout(rgb, w, h, bgr, up) {
  const b = Buffer.alloc(w * h * 3);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const s = (y * w + x) * 3, d = ((up ? h - 1 - y : y) * w + x) * 3;
    b[d] = rgb[s + (bgr ? 2 : 0)]; b[d + 1] = rgb[s + 1]; b[d + 2] = rgb[s + (bgr ? 0 : 2)];
  }
  return b;
}

// STAR30's nets: the native build, as identity runs it
const s30 = path.join(root, 'build', 'identity', process.platform === 'win32' ? 'star30.exe' : 'star30');
const nets = [];
if (fs.existsSync(s30)) {
  const idw = path.join(root, 'build', 'identity');
  for (const c of [['PLANES.DAT', '/12', '/SCHMIDT', '/KAMB'], ['LINES.CSV', '/X', '/WULFF', '/PCT'], ['MIXED.CSV', '/12', '/SCHMIDT']]) {
    if (!fs.existsSync(path.join(idw, c[0]))) continue;
    execFileSync(s30, [...c, '/BATCH', '/PCX', 'pngnet.pcx'], { cwd: idw });
    nets.push([c.join(' '), readPcx(fs.readFileSync(path.join(idw, 'pngnet.pcx')))]);
  }
}
ok(nets.length === 3, `STAR30's nets to work on: ${nets.length} (identity's native build: node test/identity.mjs makes it)`);
for (const [name, p] of nets) {
  const rgb = Buffer.alloc(p.w * p.h * 3);
  for (let i = 0; i < p.w * p.h; i++) p.pal.copy(rgb, i * 3, p.px[i] * 3, p.px[i] * 3 + 3);
  fs.writeFileSync(f('px.bin'), p.px); fs.writeFileSync(f('pal.bin'), p.pal);
  run('p8', 'px.bin', 'pal.bin', String(p.w), String(p.h), 'net8.png');
  check(`png_write8: ${name}`, 'net8.png', p.w, p.h, rgb, 3);
  {                                                     // beside zlib -6 over the same rows (filter 0 each)
    const raw = Buffer.alloc((p.w + 1) * p.h);
    for (let y = 0; y < p.h; y++) Buffer.from(p.px.subarray(y * p.w, (y + 1) * p.w)).copy(raw, y * (p.w + 1) + 1);
    console.log(`        (the same rows: zlib -6 would make ${zlib.deflateSync(raw, { level: 6 }).length} bytes, -9 ${zlib.deflateSync(raw, { level: 9 }).length})`);
  }
  for (const [bgr, up] of [[0, 0], [1, 0], [0, 1], [1, 1]]) {
    fs.writeFileSync(f('rgb.bin'), layout(rgb, p.w, p.h, bgr, up));
    run('rgb', 'rgb.bin', String(p.w), String(p.h), String(bgr), String(up), 'netrgb.png');
    check(`png_write_rgb: ${name}${bgr ? ', blue first' : ''}${up ? ', bottom up' : ''}`, 'netrgb.png', p.w, p.h, rgb, 3);
  }
  const bmp = fs.statSync(f('rgb.bin')).size + 54;
  ok(fs.statSync(f('netrgb.png')).size * 10 < bmp, `... a tenth of the bitmap's ${bmp} bytes or less`);
}
// RGB past a palette: a smooth field of colours (the filters earn their keep), and exactly 256 / 257 colours
function picture(w, h, fn) { const b = Buffer.alloc(w * h * 3); for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) b.set(fn(x, y), (y * w + x) * 3); return b; }
for (const [name, w, h, fn, ctype] of [
  ['a gradient of 65 536 colours', 300, 200, (x, y) => [x & 255, y & 255, (x * y) >> 8 & 255], 2],
  ['exactly 256 colours', 64, 64, (x, y) => [(y * 64 + x) % 256, 0, 0], 3],
  ['257 colours', 64, 64, (x, y) => [(y * 64 + x) % 256, (y * 64 + x) === 4095 ? 1 : 0, 0], 2],
  ['one pixel', 1, 1, () => [10, 20, 30], 3],
  ['a column (300 colours)', 1, 300, (x, y) => [y & 255, y >> 1 & 255, 9], 2],
  ['a row of 200 colours', 200, 1, (x) => [x, 255 - x, 9], 3],
  ['noise', 120, 80, (x, y) => { const r = rng(x * 1000 + y); return [r(), r(), r()]; }, 2],
]) {
  const rgb = picture(w, h, fn);
  for (const [bgr, up] of [[0, 0], [1, 1]]) {
    fs.writeFileSync(f('rgb.bin'), layout(rgb, w, h, bgr, up));
    run('rgb', 'rgb.bin', String(w), String(h), String(bgr), String(up), 'pic.png');
    check(`png_write_rgb: ${name}${bgr ? ', a DIB\'s layout' : ''}`, 'pic.png', w, h, rgb, ctype);
  }
}
{                                                       // a DIB's rows: padded to 4 bytes (7 pixels: 21 -> 24), bottom up, blue first
  const w = 7, h = 5, rgb = picture(w, h, (x, y) => [x * 30, y * 50, 200 - x * y]), lay = layout(rgb, w, h, 1, 1), pad = Buffer.alloc(24 * h, 0xEE);
  for (let y = 0; y < h; y++) lay.copy(pad, y * 24, y * 21, y * 21 + 21);
  fs.writeFileSync(f('rgb.bin'), pad);
  run('rgb', 'rgb.bin', String(w), String(h), '1', '1', 'pic.png', '24');
  check("png_write_rgb: rows padded to 4 bytes, as a bitmap's are (the padding not read)", 'pic.png', w, h, rgb, 3);
}
// STAR30 itself, native (built here as identity builds it) and on DOS (DOSBox, run-dos.mjs as gcstest uses it):
// /PNG, /PCX out.png and a script's png FILE each the same PNG, its pixels the PCX's; the DOS program's bytes the same
{
  const s30dir = path.join(work, 'star30');
  fs.rmSync(s30dir, { recursive: true, force: true }); fs.mkdirSync(s30dir, { recursive: true });
  const dirs = ['core', 'dos'].map((d) => path.join(root, d));
  const src = dirs.flatMap((d) => fs.readdirSync(d).filter((n) => n.endsWith('.c') && n !== 'more.c').map((n) => path.join(d, n)));
  const nat = path.join(s30dir, 'star30n' + (process.platform === 'win32' ? '.exe' : ''));
  execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', ...dirs.map((d) => '-I' + d), '-o', nat, ...src], { stdio: 'inherit' });
  fs.writeFileSync(path.join(s30dir, 'D.CSV'), 'type,dip_dir_or_trend,dip_or_plunge\r\nplane,045,30\r\nplane,120,60\r\nplane,300,15\r\nline,200,40\r\nline,010,05\r\nplane,180,88\r\n');
  fs.writeFileSync(path.join(s30dir, 'T.GCS'), 'gcs 1\r\npng R\r\n');
  const runs = ['D.CSV /12 /SCHMIDT /BATCH /PCX P.PCX /PNG P.PNG', 'D.CSV /12 /SCHMIDT /BATCH /PCX Q.PNG', 'D.CSV /12 /SCHMIDT /RUN T.GCS /BATCH'];
  for (const r of runs) execFileSync(nat, r.split(' '), { cwd: s30dir });
  const pcx = readPcx(fs.readFileSync(path.join(s30dir, 'P.PCX'))), want = Buffer.alloc(pcx.w * pcx.h * 3);
  for (let i = 0; i < pcx.w * pcx.h; i++) pcx.pal.copy(want, i * 3, pcx.px[i] * 3, pcx.px[i] * 3 + 3);
  fs.copyFileSync(path.join(s30dir, 'P.PNG'), f('star30.png'));
  check(`STAR30 /PNG (${pcx.w} x ${pcx.h}): the PCX's pixels`, 'star30.png', pcx.w, pcx.h, want, 3);
  const same = (a, b) => fs.existsSync(path.join(s30dir, a)) && fs.existsSync(path.join(s30dir, b)) && Buffer.compare(fs.readFileSync(path.join(s30dir, a)), fs.readFileSync(path.join(s30dir, b))) === 0;
  ok(same('P.PNG', 'Q.PNG'), 'STAR30 /PCX Q.PNG: a PNG by the name, the same bytes');
  ok(same('P.PNG', 'R.png'), "STAR30, a script's png R: R.png, the same bytes");
  fs.writeFileSync(path.join(s30dir, 'T2.GCS'), 'gcs 1\r\nrose\r\npng RF figure 2\r\n');
  fs.writeFileSync(path.join(s30dir, 'T3.GCS'), 'gcs 1\r\npng X 100 100\r\n');
  execFileSync(nat, ['D.CSV', '/12', '/RUN', 'T2.GCS', '/BATCH'], { cwd: s30dir });
  {   const rf = fs.existsSync(path.join(s30dir, 'RF.png')) ? decode(fs.readFileSync(path.join(s30dir, 'RF.png'))) : null;
      ok(rf && rf.w === pcx.w && Buffer.compare(rf.rgb, want) !== 0, 'STAR30: png RF figure 2 -- the rose, at the screen\'s size'); }
  let t3 = '';
  try { t3 = execFileSync(nat, ['D.CSV', '/12', '/RUN', 'T3.GCS', '/BATCH'], { cwd: s30dir, encoding: 'latin1' }); } catch (e) { t3 = (e.stdout || '') + (e.stderr || ''); }
  ok(/the picture is the screen's here: 640 by 480/.test(t3) && !fs.existsSync(path.join(s30dir, 'X.png')), "STAR30: png X 100 100 refused (the screen's size only), saying why", t3.slice(0, 200));
  const os = await import('node:os');
  const runDos = path.join(process.env.SHOT_DOS ? path.dirname(process.env.SHOT_DOS) : path.join(os.homedir(), 'opt', 'jsdos'), 'run-dos.mjs');
  const dosExe = path.join(root, 'build', 'dos', 'STAR30.EXE');
  if (!fs.existsSync(runDos) || !fs.existsSync(dosExe)) console.log('skip  on DOS: no run-dos.mjs or build/dos/STAR30.EXE');
  else {
    const dd = path.join(s30dir, 'dos');
    fs.mkdirSync(dd, { recursive: true });
    for (const n of ['D.CSV', 'T.GCS']) fs.copyFileSync(path.join(s30dir, n), path.join(dd, n));
    fs.copyFileSync(dosExe, path.join(dd, 'STAR30.EXE'));
    const r = spawnSync(process.execPath, [runDos, dd, runs.map((x) => 'STAR30 ' + x + ' > NUL').join('\n'), 'P.PNG,Q.PNG,R.PNG', '600000'], { encoding: 'utf8', maxBuffer: 1 << 26 });
    let outs = null;
    try { outs = JSON.parse(r.stdout); } catch { outs = null; }
    const native = fs.readFileSync(path.join(s30dir, 'P.PNG'));
    for (const n of ['P.PNG', 'Q.PNG', 'R.PNG']) ok(outs && outs[n] && Buffer.compare(Buffer.from(outs[n], 'base64'), native) === 0, `on DOS: STAR30.EXE's ${n} (386, no coprocessor), the native's bytes`, outs ? (outs[n] ? 'other bytes' : 'not written') : (r.stderr || r.stdout).slice(0, 300));
  }
}

// STAR93 itself (Windows, /PIPE: no window shown): png FILE, the net as File > Save picture saves it -- the PNG's
// pixels the very bitmap's, which the same command writes with .bmp; no type typed: a PNG
const s93 = path.join(root, 'build', 'win', 'STAR93.EXE');
if (process.platform === 'win32' && fs.existsSync(s93)) {
  const pw = path.join(work, 'star93');
  fs.rmSync(pw, { recursive: true, force: true }); fs.mkdirSync(pw, { recursive: true });
  const said = execFileSync(s93, ['/PIPE'], { cwd: pw, encoding: 'latin1', timeout: 60000,
    input: '? new_layer("t", [plane"120/35", plane"200/60", line"30->120"])\npng NET.PNG\npng NET.BMP\npng NET2\npng BIG 2000 1400\n'
      + 'rose\npng ROSE figure 2\npng NONE figure 9\npng SMALL 10 10\n' });
  const said1 = said.replace(/\r\n/g, '\n');
  ok(/the picture is in NET\.PNG\n/.test(said1) && /the picture is in BIG\.png\n/.test(said1), 'STAR93 /PIPE: png FILE answered (the picture is in ...)', JSON.stringify(said));
  ok(/error: no figure 9/.test(said1) && /error: png FILE \[figure N\] \[WIDTH HEIGHT\]: each 16 to 10000 pixels/.test(said1) && !fs.existsSync(path.join(pw, 'SMALL.png')),
    'STAR93: png NONE figure 9 and png SMALL 10 10 refused, saying why', JSON.stringify(said));
  {   const big = decode(fs.readFileSync(path.join(pw, 'BIG.png')));
      ok(big.w === 2000 && big.h === 1400, `STAR93: png BIG 2000 1400 -- ${big.w} x ${big.h}, ${fs.statSync(path.join(pw, 'BIG.png')).size} bytes`); }
  {   const r = fs.existsSync(path.join(pw, 'ROSE.png')) ? decode(fs.readFileSync(path.join(pw, 'ROSE.png'))) : null, n = decode(fs.readFileSync(path.join(pw, 'NET.PNG')));
      ok(r && /is in ROSE\.png/.test(said1) && r.w === 1000 && Buffer.compare(r.rgb, n.rgb) !== 0, 'STAR93: png ROSE figure 2 -- the rose, not the net', JSON.stringify(said)); }
  const bmp = fs.readFileSync(path.join(pw, 'NET.BMP')), w = bmp.readInt32LE(18), h = bmp.readInt32LE(22), off = bmp.readUInt32LE(10), stride = (w * 3 + 3) & ~3;
  const rgb = Buffer.alloc(w * h * 3);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const s = off + (h - 1 - y) * stride + x * 3, d = (y * w + x) * 3; rgb[d] = bmp[s + 2]; rgb[d + 1] = bmp[s + 1]; rgb[d + 2] = bmp[s]; }
  fs.copyFileSync(path.join(pw, 'NET.PNG'), f('star93.png'));
  check(`STAR93's net (${w} x ${h}, the bitmap ${bmp.length} bytes) as PNG: the bitmap's pixels`, 'star93.png', w, h, rgb, 3);
  ok(fs.existsSync(path.join(pw, 'NET2.png')) && Buffer.compare(fs.readFileSync(path.join(pw, 'NET2.png')), fs.readFileSync(path.join(pw, 'NET.PNG'))) === 0, 'png NET2 (no type): NET2.png, the same bytes');
} else console.log('skip  STAR93 png FILE (Windows, and build/win/STAR93.EXE: node build.mjs)');
console.log(fails ? `pngtest: ${fails} FAILED` : 'pngtest: all passed');
process.exit(fails ? 1 : 0);
