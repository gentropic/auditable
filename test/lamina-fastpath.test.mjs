// lamina's CSV fast path (cursor.js: a block decoded once, records and fields found by indexOf; `cols` projects)
// must give exactly what the record-by-record path gives -- the reference below IS that path (splitRecordsPos +
// parseFields, block by block, as eachRecord did before the fast path). Hostile files, random, many blocks.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { buildMemorySource } from '../ext/lamina/src/source.js';
import { splitRecordsPos, parseFields, decoderFor } from '../ext/lamina/src/scan.js';
import { withCalcCursor } from '../ext/lamina/src/calc.js';

// the reference: today's (before the fast path) eachRecord, without the subset/limit options it shares with it
async function reference(src, { dataStart = 0, rows = null, limit = Infinity } = {}) {
  const out = [], q = (src.quote || '"').charCodeAt(0), K = src.blockSize, nB = src.blockOffsets.length;
  let sp = 0, seen = 0;
  for (let b = 0; b < nB; b++) {
    const s = src.blockOffsets[b], e = b + 1 < nB ? src.blockOffsets[b + 1] : src.totalBytes;
    const bytes = await src.readRange(s, e - s);
    const pos = splitRecordsPos(bytes, { kind: src.kind, quote: q });
    for (let i = 0; i < pos.length; i++) {
      const srcRow = b * K + i;
      if (srcRow >= src.rowCount) break;
      const disp = srcRow - dataStart;
      if (disp < 0) continue;
      if (rows) { while (sp < rows.length && rows[sp] < disp) sp++; if (sp >= rows.length || rows[sp] !== disp) continue; sp++; }
      const rec = bytes.subarray(pos[i].start, pos[i].end);
      out.push([disp, src.kind === 'delimited' ? parseFields(rec, { delimiter: src.delimiter, quote: src.quote, encoding: src.encoding }) : [decoderFor(src.encoding).decode(rec)], s + pos[i].start, pos[i].end - pos[i].start]);
      if (++seen >= limit) return out;
    }
  }
  return out;
}
async function cursor(src, opts) {
  const out = [];
  await src.eachRecord(opts, (disp, fields, l0, l1) => { out.push([disp, fields, l0, l1]); });
  return out;
}

let seed = 12345;
const rnd = () => ((seed = (seed * 1103515245 + 12345) >>> 0) / 4294967296);
const pick = (a) => a[Math.floor(rnd() * a.length)];
const enc = new TextEncoder();
// pieces of a hostile CSV: numbers, words, empties, delimiters of every kind, line ends, quotes and their escape,
// multi-byte UTF-8, a 4-byte character (a surrogate pair), and raw bytes that aren't UTF-8
const ATOMS = ['0', '12.5', '-3', 'abc', '', ',', ';', '\t', ' ', '\n', '\n', '\n', '\r\n', '\r', 'é', '节理', '😀', '"', '""', '"a,b"', '"x\ny"'];
const RAW = [[0xe9], [0xe2, 0x82], [0xef, 0xbb, 0xbf], [0xff]];
function hostile(n, { ascii = false, quotes = true } = {}) {
  const parts = [];
  for (let i = 0; i < n; i++) {
    if (!ascii && rnd() < 0.04) { parts.push(Uint8Array.from(pick(RAW))); continue; }
    let a = pick(ATOMS);
    if (ascii && /[^\x00-\x7f]/.test(a)) a = 'x';
    if (!quotes && a.includes('"')) a = 'q';
    parts.push(enc.encode(a));
  }
  const len = parts.reduce((s, p) => s + p.length, 0), out = new Uint8Array(len);
  let at = 0; for (const p of parts) { out.set(p, at); at += p.length; }
  return out;
}
function tidyCsv(rowsN, colsN, { crlf = false } = {}) {      // a plain numeric table: the fast path's own ground
  const lines = [];
  for (let r = 0; r < rowsN; r++) { const f = []; for (let c = 0; c < colsN; c++) f.push(rnd() < 0.1 ? '' : (rnd() * 100).toFixed(2)); lines.push(f.join(',')); }
  return enc.encode(lines.join(crlf ? '\r\n' : '\n') + (rnd() < 0.5 ? (crlf ? '\r\n' : '\n') : ''));
}

test('fast path: whole rows, record for record the same as the reference (hostile and plain files, many blocks)', async () => {
  let files = 0, recs = 0;
  for (let t = 0; t < 600; t++) {
    const bytes = t % 3 === 0 ? tidyCsv(1 + Math.floor(rnd() * 60), 1 + Math.floor(rnd() * 8), { crlf: rnd() < 0.5 })
      : hostile(5 + Math.floor(rnd() * 200), { ascii: t % 3 === 1, quotes: rnd() < 0.5 });
    const delimiter = pick([',', ',', ';', '\t', ' ']), encoding = pick([undefined, 'utf-8', 'windows-1252']);
    const src = buildMemorySource(bytes, { delimiter, encoding, blockSize: 1 + Math.floor(rnd() * 6) });
    const opts = { dataStart: rnd() < 0.3 ? 1 : 0 };
    if (rnd() < 0.3) { const rows = []; for (let r = 0; r < src.rowCount; r++) if (rnd() < 0.4) rows.push(r); opts.rows = rows; }
    if (rnd() < 0.2) opts.limit = 1 + Math.floor(rnd() * 20);
    const want = await reference(src, opts), got = await cursor(src, opts);
    assert.deepEqual(got, want, `file ${t} (${JSON.stringify(decoderFor(encoding).decode(bytes)).slice(0, 120)}, delimiter ${JSON.stringify(delimiter)})`);
    files++; recs += want.length;
  }
  assert.ok(recs > 5000, `enough records compared (${recs} in ${files} files)`);
});

test('fast path: projected (cols) -- every wanted field the same as the reference; unwanted ones left out where the fast path holds', async () => {
  let holes = 0;
  for (let t = 0; t < 600; t++) {
    const bytes = t % 2 ? tidyCsv(1 + Math.floor(rnd() * 60), 1 + Math.floor(rnd() * 10)) : hostile(5 + Math.floor(rnd() * 200), { ascii: rnd() < 0.5, quotes: rnd() < 0.5 });
    const delimiter = pick([',', ';', '\t']);
    const src = buildMemorySource(bytes, { delimiter, blockSize: 1 + Math.floor(rnd() * 6) });
    const cols = []; for (let c = 0; c < 12; c++) if (rnd() < 0.3) cols.push(c);
    if (!cols.length) cols.push(0);
    const want = await reference(src), got = await cursor(src, { cols });
    assert.equal(got.length, want.length);
    for (let i = 0; i < want.length; i++) {
      assert.deepEqual(got[i][0], want[i][0]); assert.equal(got[i][2], want[i][2]); assert.equal(got[i][3], want[i][3]);
      for (const c of cols) assert.equal(got[i][1][c], want[i][1][c], `file ${t} record ${i} column ${c}`);
      for (let c = 0; c < want[i][1].length; c++) if (!cols.includes(c) && !(c in got[i][1])) holes++;
    }
  }
  assert.ok(holes > 1000, `the projection skipped fields where it could (${holes} left out)`);
});

test('fast path: a calc column under a projection still sees its whole base row', async () => {
  const src = buildMemorySource(enc.encode('a,b,c\n1,2,3\n4,5,6\n'), { blockSize: 2 });
  const calc = withCalcCursor(src, 3, [{ name: 'sum', fn: (f) => Number(f[0]) + Number(f[2]) }]);
  const got = [];
  await calc.eachRecord({ dataStart: 1, cols: [3] }, (d, f) => got.push(f[3]));   // (the calc column only: its formula reads a and c)
  assert.deepEqual(got, [4, 10]);
});

test('fast path: what it leaves to the record-by-record path', async () => {
  const cases = {
    'multi-byte UTF-8': 'é,b\n1,2\n', 'a BOM': '﻿a,b\n1,2\n', 'a quote': 'a,"b,c"\n1,2\n',
    'whitespace mode': 'a  b\n1   2\n',
  };
  for (const [name, text] of Object.entries(cases)) {
    const delimiter = name === 'whitespace mode' ? ' ' : ',';
    const src = buildMemorySource(enc.encode(text), { delimiter });
    assert.deepEqual(await cursor(src, { cols: [1] }), await reference(src), `${name}: the whole rows, as before`);
  }
  const u16 = new Uint8Array(Buffer.from('a,b\n1,2\n', 'utf16le'));             // (UTF-16: never one byte a char)
  const s16 = buildMemorySource(u16, { encoding: 'utf-16le' });
  assert.deepEqual(await cursor(s16, {}), await reference(s16));
});
