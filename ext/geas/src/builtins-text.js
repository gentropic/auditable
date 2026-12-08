// builtins-text.js — the text-processing commands, streaming.
//
// cat head tail wc grep sort uniq cut tee tr base64 md5sum sha1sum sha256sum sha512sum
// cksum xargs. Each reads its input a chunk at a time (stream.js), writes as it goes,
// and stops reading as soon as it has what it needs (head, grep -q/-m/-l), which closes
// the pipe so the producer stops too. Bytes pass through untouched where the command
// doesn't need text (cat, head -c, tail -c, tee, the hashes, base64).
//
// Options follow GNU coreutils: short clusters (-in), values attached or not (-n5, -n 5),
// long options (--lines=5, --lines 5), options after operands (grep x file -i), `--`.

import { isTyped } from './typed.js';
import {
  stdinChunks, fileChunks, inputChunks, textChunks, lineBatches, readAllText,
  bytesOf, concatBytes, utf8Stream, openFileSink,
} from './stream.js';
import { posixRegExp, escapeRegExp } from './posix-re.js';
import { createHasher } from './hash.js';

// ── shared ──

// parseOpts(argv, spec, { stopAtOperand }) → { o, pos, err }
// spec: { key: { s: 'n', l: 'lines', arg: true, multi: true, def } }
export function parseOpts(argv, spec, cfg = {}) {
  const o = {};
  for (const k of Object.keys(spec)) o[k] = spec[k].multi ? [] : (spec[k].def ?? (spec[k].arg ? null : false));
  const pos = [];
  const set = (k, v) => { if (spec[k].multi) o[k].push(v); else o[k] = v; };
  const byShort = new Map(), byLong = new Map();
  for (const [k, d] of Object.entries(spec)) {
    if (d.s) byShort.set(d.s, k);
    if (d.l) for (const l of [].concat(d.l)) byLong.set(l, k);
  }
  for (let i = 1; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--') { pos.push(...argv.slice(i + 1)); break; }
    if (a === '-' || !a.startsWith('-') || a.length === 1) {
      if (cfg.stopAtOperand) { pos.push(...argv.slice(i)); break; }
      pos.push(a);
      continue;
    }
    if (a.startsWith('--')) {
      const eq = a.indexOf('=');
      const name = eq < 0 ? a.slice(2) : a.slice(2, eq);
      let k = byLong.get(name);
      if (!k) {
        const cands = [...byLong.keys()].filter((l) => l.startsWith(name));
        if (cands.length === 1) k = byLong.get(cands[0]);
        else return { o, pos, err: cands.length ? `option '--${name}' is ambiguous` : `unrecognized option '${a}'` };
      }
      if (spec[k].arg) {
        if (eq >= 0) set(k, a.slice(eq + 1));
        else if (spec[k].optArg) set(k, spec[k].optArg);
        else if (i + 1 < argv.length) set(k, argv[++i]);
        else return { o, pos, err: `option '--${name}' requires an argument` };
      } else {
        if (eq >= 0) return { o, pos, err: `option '--${name}' doesn't allow an argument` };
        set(k, true);
      }
      continue;
    }
    for (let j = 1; j < a.length; j++) {
      const ch = a[j];
      const k = byShort.get(ch);
      if (!k) return { o, pos, err: `invalid option -- '${ch}'` };
      if (spec[k].arg) {
        const rest = a.slice(j + 1);
        if (rest) set(k, rest);
        else if (spec[k].optArg !== undefined) set(k, spec[k].optArg);   // optional: attached only (sed -i.bak)
        else if (i + 1 < argv.length) set(k, argv[++i]);
        else return { o, pos, err: `option requires an argument -- '${ch}'` };
        break;
      }
      set(k, true);
    }
  }
  return { o, pos };
}

export async function usageError(ctx, cmd, err, code = 1) {
  await ctx.stderr(`${cmd}: ${err}\nTry 'man ${cmd}' for more information.\n`);
  return code;
}

export function resolvePathIn(ctx, p) {
  if (p.startsWith('/')) return p;
  return ctx.cwd.endsWith('/') ? ctx.cwd + p : ctx.cwd + '/' + p;
}

// Open one operand: '-' is stdin; a file is stat-checked now (so the error comes before
// any output for it) and then read lazily.
export async function openInput(name, ctx) {
  if (name === '-') return stdinChunks(ctx);
  if (!ctx.vfs) throw new Error('no VFS configured');
  const full = resolvePathIn(ctx, name);
  let st;
  try { st = await ctx.vfs.stat(full); }
  catch { throw new Error('No such file or directory'); }
  if (st && st.type === 'directory') throw new Error('Is a directory');
  return fileChunks(ctx.vfs, full);
}

// Buffered text output: one ctx.stdout per ~64 KiB instead of one per line.
export class TextOut {
  constructor(ctx) { this.ctx = ctx; this.parts = []; this.n = 0; }
  add(s) { this.parts.push(s); this.n += s.length; return this.n >= 65536; }
  async flush() {
    if (!this.n) return;
    const s = this.parts.join('');
    this.parts = []; this.n = 0;
    await this.ctx.stdout(s);
  }
}

function _txInt(v, what) {
  const n = Number(v);
  if (!Number.isFinite(n) || !/^[+-]?\d+$/.test(String(v).trim())) throw new Error(`invalid ${what}: '${v}'`);
  return n;
}

// GNU size suffixes for head -c / tail -c / split -b: 1K = 1024, KB = 1000, etc.
export function parseSize(v) {
  const m = /^([+-]?\d+)([kKMGTPE]?)(i?B?)$/.exec(String(v).trim());
  if (!m) throw new Error(`invalid number: '${v}'`);
  const pow = { '': 0, k: 1, K: 1, M: 2, G: 3, T: 4, P: 5, E: 6 }[m[2]];
  const base = m[3] === 'B' ? 1000 : 1024;
  return Number(m[1]) * base ** pow;
}

const _NL = 10;

// ── cat ──

async function _catCmd(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    A: { s: 'A', l: 'show-all' }, b: { s: 'b', l: 'number-nonblank' }, e: { s: 'e' },
    E: { s: 'E', l: 'show-ends' }, n: { s: 'n', l: 'number' }, s: { s: 's', l: 'squeeze-blank' },
    t: { s: 't' }, T: { s: 'T', l: 'show-tabs' }, u: { s: 'u' }, v: { s: 'v', l: 'show-nonprinting' },
  });
  if (err) return usageError(ctx, 'cat', err);
  const showEnds = o.A || o.e || o.E, showTabs = o.A || o.t || o.T, showNp = o.A || o.e || o.t || o.v;
  let rc = 0;
  const onErr = async (name, e) => { await ctx.stderr(`cat: ${name}: ${e.message || 'cannot read'}\n`); rc = 1; };
  if (!ctx.vfs && pos.some((p) => p !== '-')) { await ctx.stderr('cat: no VFS configured\n'); return 1; }
  const src = inputChunks(pos, ctx, onErr);
  if (!(o.b || o.n || o.s || showEnds || showTabs || showNp)) {
    for await (const c of src) await ctx.stdout(c);
    return rc;
  }
  const out = new TextOut(ctx);
  let num = 0, blankRun = 0, carry = '';
  const np = (s) => s.replace(/[\x00-\x08\x0b-\x1f\x7f]/g, (c) => c === '\x7f' ? '^?' : '^' + String.fromCharCode(c.charCodeAt(0) + 64));
  const emit = (line, nl) => {
    if (o.s) {
      if (line === '') { if (++blankRun > 1) return false; } else blankRun = 0;
    }
    let s = line;
    if (showNp) s = np(s);
    if (showTabs) s = s.replace(/\t/g, '^I');
    if (o.b ? line !== '' : o.n) s = String(++num).padStart(6) + '\t' + s;
    if (nl) s += showEnds ? '$\n' : '\n';
    return out.add(s);
  };
  for await (const t of textChunks(src)) {
    const parts = (carry + t).split('\n');
    carry = parts.pop();
    for (const l of parts) if (emit(l, true)) await out.flush();
  }
  if (carry !== '') emit(carry, false);
  await out.flush();
  return rc;
}

// ── head ──

// `head -5` → `head -n 5` (and grep -5 → -C 5): the old count-as-option form. Not when
// the number is an option's value (`head -n -8` is "all but the last 8").
const _VALUE_OPTS = new Set(['-n', '-c', '--lines', '--bytes', '-A', '-B', '-C', '-m', '-e', '-f']);
function _countShorthand(argv, re, map) {
  const out = [argv[0]];
  for (let i = 1; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--') { out.push(...argv.slice(i)); break; }
    if (re.test(a) && !_VALUE_OPTS.has(argv[i - 1])) out.push(...map(a));
    else out.push(a);
  }
  return out;
}
function _numericShort(argv, flag) {
  return _countShorthand(argv, /^-\d+$/, (a) => [`-${flag}`, a.slice(1)]);
}

async function _headCmd(argv, ctx) {
  const { o, pos, err } = parseOpts(_numericShort(argv, 'n'), {
    n: { s: 'n', l: 'lines', arg: true }, c: { s: 'c', l: 'bytes', arg: true },
    q: { s: 'q', l: ['quiet', 'silent'] }, v: { s: 'v', l: 'verbose' },
  });
  if (err) return usageError(ctx, 'head', err);
  let mode = 'n', spec = o.n ?? '10';
  if (o.c != null) { mode = 'c'; spec = o.c; }
  let count, allBut;
  try { allBut = String(spec).startsWith('-'); count = Math.abs(parseSize(spec)); }
  catch (e) { await ctx.stderr(`head: invalid number of ${mode === 'c' ? 'bytes' : 'lines'}: '${spec}'\n`); return 1; }
  const names = pos.length ? pos : ['-'];
  const headers = o.v || (names.length > 1 && !o.q);
  let rc = 0, first = true;
  for (const name of names) {
    let src;
    try { src = await openInput(name, ctx); }
    catch (e) { await ctx.stderr(`head: cannot open '${name}' for reading: ${e.message}\n`); rc = 1; continue; }
    if (headers) { await ctx.stdout(`${first ? '' : '\n'}==> ${name === '-' ? 'standard input' : name} <==\n`); }
    first = false;
    if (mode === 'c' && !allBut) {
      let left = count;
      if (left > 0) for await (const b of src) {
        if (b.length >= left) { await ctx.stdout(b.subarray(0, left)); break; }
        await ctx.stdout(b); left -= b.length;
      }
    } else if (mode === 'c') {
      // all but the last N bytes: hold N back
      let held = [], heldN = 0;
      for await (const b of src) {
        held.push(b); heldN += b.length;
        if (heldN > count) {
          const all = concatBytes(held);
          await ctx.stdout(all.subarray(0, all.length - count));
          held = [all.subarray(all.length - count)]; heldN = count;
        }
      }
    } else if (!allBut) {
      let left = count;
      if (left > 0) for await (const b of src) {
        let i = -1, cut = -1;
        while ((i = b.indexOf(_NL, i + 1)) >= 0) { if (--left === 0) { cut = i + 1; break; } }
        if (cut >= 0) { await ctx.stdout(b.subarray(0, cut)); break; }
        await ctx.stdout(b);
      }
    } else {
      // all but the last N lines: keep N complete lines back
      const ring = [];
      let carry = '';
      const out = new TextOut(ctx);
      for await (const t of textChunks(src)) {
        const parts = (carry + t).split('\n');
        carry = parts.pop();
        for (const l of parts) {
          ring.push(l);
          if (ring.length > count && out.add(ring.shift() + '\n')) await out.flush();
        }
      }
      if (carry !== '') { ring.push(carry); if (ring.length > count) out.add(ring.shift() + '\n'); }
      await out.flush();
    }
  }
  return rc;
}

// ── tail ──

async function _tailFromEnd(ctx, full, size, count, lines) {
  // Seek: read backwards in blocks until enough newlines are found, then copy forward.
  const BLK = 65536;
  let start = 0;
  if (!lines) start = Math.max(0, size - count);
  else if (count === 0) start = size;
  else {
    let seen = 0, pos = size, skipLast = true;
    outer: while (pos > 0) {
      const from = Math.max(0, pos - BLK);
      const b = bytesOf(await ctx.vfs.readRange(full, from, pos - from));
      for (let i = b.length - 1; i >= 0; i--) {
        if (b[i] !== _NL) { skipLast = false; continue; }
        if (skipLast && from + i === size - 1) { skipLast = false; continue; }
        if (++seen === count) { start = from + i + 1; break outer; }
      }
      pos = from;
    }
  }
  for (let off = start; off < size; off += 1 << 20) {
    await ctx.stdout(bytesOf(await ctx.vfs.readRange(full, off, Math.min(1 << 20, size - off))));
  }
}

async function _tailCmd(argv, ctx) {
  const norm = _countShorthand(argv, /^[-+]\d+$/, (a) => ['-n', a.startsWith('+') ? a : a.slice(1)]);
  const { o, pos, err } = parseOpts(norm, {
    n: { s: 'n', l: 'lines', arg: true }, c: { s: 'c', l: 'bytes', arg: true },
    q: { s: 'q', l: ['quiet', 'silent'] }, v: { s: 'v', l: 'verbose' }, f: { s: 'f', l: 'follow' },
  });
  if (err) return usageError(ctx, 'tail', err);
  let mode = 'n', spec = o.n ?? '10';
  if (o.c != null) { mode = 'c'; spec = o.c; }
  let count;
  const fromStart = String(spec).startsWith('+');
  try { count = Math.abs(parseSize(String(spec).replace(/^\+/, ''))); }
  catch { await ctx.stderr(`tail: invalid number of ${mode === 'c' ? 'bytes' : 'lines'}: '${spec}'\n`); return 1; }
  const names = pos.length ? pos : ['-'];
  const headers = o.v || (names.length > 1 && !o.q);
  let rc = 0, first = true;
  for (const name of names) {
    let src;
    try { src = await openInput(name, ctx); }
    catch (e) { await ctx.stderr(`tail: cannot open '${name}' for reading: ${e.message}\n`); rc = 1; continue; }
    if (headers) await ctx.stdout(`${first ? '' : '\n'}==> ${name === '-' ? 'standard input' : name} <==\n`);
    first = false;
    if (fromStart) {
      // from line/byte K on: skip K-1, pass the rest through
      let skip = Math.max(0, count - 1);
      for await (const b of src) {
        if (skip === 0) { await ctx.stdout(b); continue; }
        if (mode === 'c') {
          if (b.length <= skip) { skip -= b.length; continue; }
          await ctx.stdout(b.subarray(skip)); skip = 0; continue;
        }
        let i = -1, cut = -1;
        while ((i = b.indexOf(_NL, i + 1)) >= 0) { if (--skip === 0) { cut = i + 1; break; } }
        if (cut >= 0 && cut < b.length) await ctx.stdout(b.subarray(cut));
      }
      continue;
    }
    // A seekable file: read only its end.
    if (name !== '-' && typeof ctx.vfs.readRange === 'function' && typeof ctx.vfs.capabilities === 'function') {
      const full = resolvePathIn(ctx, name);
      let caps = null, st = null;
      try { caps = await ctx.vfs.capabilities(full); st = await ctx.vfs.stat(full); } catch { /* stream it */ }
      if (caps && caps.rangeReadable && caps.type !== 'memory' && st && typeof st.size === 'number') {
        await _tailFromEnd(ctx, full, st.size, count, mode === 'n');
        continue;
      }
    }
    if (mode === 'c') {
      let held = [], heldN = 0;
      for await (const b of src) {
        held.push(b); heldN += b.length;
        if (heldN > 2 * count + 65536) { const all = concatBytes(held); held = [all.subarray(all.length - count)]; heldN = count; }
      }
      const all = concatBytes(held.length ? held : [new Uint8Array(0)]);
      await ctx.stdout(all.subarray(Math.max(0, all.length - count)));
      continue;
    }
    // last N lines: a ring of chunks would do, lines are simpler and the ring is small
    const ring = [];
    let carry = '';
    for await (const t of textChunks(src)) {
      const parts = (carry + t).split('\n');
      carry = parts.pop();
      for (const l of parts) { ring.push(l + '\n'); if (ring.length > count) ring.shift(); }
    }
    if (carry !== '') { ring.push(carry); if (ring.length > count) ring.shift(); }
    if (ring.length) await ctx.stdout(ring.join(''));
  }
  return rc;
}

// ── wc ──

async function _wcCmd(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    l: { s: 'l', l: 'lines' }, w: { s: 'w', l: 'words' }, c: { s: 'c', l: 'bytes' },
    m: { s: 'm', l: 'chars' }, L: { s: 'L', l: 'max-line-length' },
  });
  if (err) return usageError(ctx, 'wc', err);
  const none = !o.l && !o.w && !o.c && !o.m && !o.L;
  const show = { l: o.l || none, w: o.w || none, m: o.m, c: o.c || none, L: o.L };
  const names = pos.length ? pos : ['-'];
  const rows = [];
  const tot = { l: 0, w: 0, m: 0, c: 0, L: 0 };
  let rc = 0;
  for (const name of names) {
    let src;
    try { src = await openInput(name, ctx); }
    catch (e) { await ctx.stderr(`wc: ${name}: ${e.message}\n`); rc = 1; continue; }
    let l = 0, w = 0, m = 0, c = 0, L = 0, col = 0, inWord = false;
    for await (const b of src) {
      c += b.length;
      for (let i = 0; i < b.length; i++) {
        const x = b[i];
        const cont = (x & 0xc0) === 0x80;
        if (!cont) m++;
        if (x === 10) { l++; if (col > L) L = col; col = 0; inWord = false; continue; }
        if (x === 32 || (x >= 9 && x <= 13)) { inWord = false; if (x === 9) col = (col + 8) & ~7; else if (x === 32) col++; continue; }
        if (!cont) col++;
        if (!inWord) { w++; inWord = true; }
      }
    }
    if (col > L) L = col;
    rows.push({ name, l, w, m, c, L });
    tot.l += l; tot.w += w; tot.m += m; tot.c += c; tot.L = Math.max(tot.L, L);
  }
  if (rows.length > 1) rows.push({ name: 'total', ...tot });
  const keys = ['l', 'w', 'm', 'c', 'L'].filter((k) => show[k]);
  // GNU: one column alone, from one file, prints unpadded; otherwise the width of the
  // largest number (at least 7 when reading stdin).
  let width = 1;
  for (const r of rows) for (const k of keys) width = Math.max(width, String(r[k]).length);
  if (names.includes('-') && !(keys.length === 1 && rows.length === 1)) width = Math.max(width, 7);
  if (keys.length === 1 && rows.length === 1) width = 1;
  let s = '';
  for (const r of rows) {
    s += keys.map((k) => String(r[k]).padStart(width)).join(' ');
    s += r.name === '-' ? '\n' : ` ${r.name}\n`;
  }
  await ctx.stdout(s);
  return rc;
}

// ── grep ──

async function* _grepWalk(ctx, dir, display, o) {
  let names;
  try { names = await ctx.vfs.readdir(dir); } catch (e) { yield { error: `${display}: ${e.message || 'cannot read'}` }; return; }
  names = [...names].sort();
  for (const n of names) {
    const full = dir.endsWith('/') ? dir + n : dir + '/' + n;
    const disp = display === '.' && !o._dotExplicit ? n : (display.endsWith('/') ? display + n : display + '/' + n);
    let st;
    try { st = await ctx.vfs.stat(full); } catch { continue; }
    if (st.type === 'directory') {
      if (o['exclude-dir'].some((g) => _globTest(g, n))) continue;
      yield* _grepWalk(ctx, full, disp, o);
    } else {
      if (o.include.length && !o.include.some((g) => _globTest(g, n))) continue;
      if (o.exclude.some((g) => _globTest(g, n))) continue;
      yield { name: disp, full };
    }
  }
}

export function _globTest(glob, name) {
  let re = '^';
  for (let i = 0; i < glob.length; i++) {
    const c = glob[i];
    if (c === '*') re += '.*';
    else if (c === '?') re += '.';
    else if (c === '[') { const j = glob.indexOf(']', i + 1); if (j > i) { re += '[' + glob.slice(i + 1, j).replace(/^!/, '^').replace(/\\/g, '\\\\') + ']'; i = j; } else re += '\\['; }
    else re += escapeRegExp(c);
  }
  return new RegExp(re + '$').test(name);
}

async function _grepCmd(argv, ctx) {
  // -NUM is context, like -C NUM
  const norm = _countShorthand(argv, /^-\d+$/, (a) => ['-C', a.slice(1)]);
  const { o, pos, err } = parseOpts(norm, {
    E: { s: 'E', l: 'extended-regexp' }, F: { s: 'F', l: 'fixed-strings' }, G: { s: 'G', l: 'basic-regexp' },
    P: { s: 'P', l: 'perl-regexp' },
    e: { s: 'e', l: 'regexp', arg: true, multi: true }, f: { s: 'f', l: 'file', arg: true, multi: true },
    i: { s: 'i', l: 'ignore-case' }, y: { s: 'y' }, noi: { l: 'no-ignore-case' },
    v: { s: 'v', l: 'invert-match' }, w: { s: 'w', l: 'word-regexp' }, x: { s: 'x', l: 'line-regexp' },
    c: { s: 'c', l: 'count' }, l: { s: 'l', l: 'files-with-matches' }, L: { s: 'L', l: 'files-without-match' },
    o: { s: 'o', l: 'only-matching' }, q: { s: 'q', l: ['quiet', 'silent'] }, s: { s: 's', l: 'no-messages' },
    m: { s: 'm', l: 'max-count', arg: true }, n: { s: 'n', l: 'line-number' }, b: { s: 'b', l: 'byte-offset' },
    H: { s: 'H', l: 'with-filename' }, h: { s: 'h', l: 'no-filename' }, label: { l: 'label', arg: true },
    A: { s: 'A', l: 'after-context', arg: true }, B: { s: 'B', l: 'before-context', arg: true },
    C: { s: 'C', l: 'context', arg: true },
    r: { s: 'r', l: 'recursive' }, R: { s: 'R', l: 'dereference-recursive' },
    include: { l: 'include', arg: true, multi: true }, exclude: { l: 'exclude', arg: true, multi: true },
    'exclude-dir': { l: 'exclude-dir', arg: true, multi: true },
    a: { s: 'a', l: 'text' }, I: { s: 'I' }, binaryFiles: { l: 'binary-files', arg: true },
    color: { l: ['color', 'colour'], arg: true, optArg: 'auto' }, T: { s: 'T', l: 'initial-tab' },
    Z: { s: 'Z', l: 'null' }, U: { s: 'U', l: 'binary' }, z: { s: 'z', l: 'null-data' },
  });
  if (err) return usageError(ctx, 'grep', err, 2);
  const say = async (msg) => { if (!o.s) await ctx.stderr(`grep: ${msg}\n`); };
  // patterns
  let pats = [...o.e];
  for (const f of o.f) {
    try { pats.push(...(await readAllText(await openInput(f, ctx))).replace(/\n$/, '').split('\n')); }
    catch (e) { await ctx.stderr(`grep: ${f}: ${e.message}\n`); return 2; }
  }
  let files = pos;
  if (!o.e.length && !o.f.length) {
    if (!pos.length) return usageError(ctx, 'grep', 'no pattern given', 2);
    pats = [pos[0]]; files = pos.slice(1);
  }
  pats = pats.flatMap((p) => p.split('\n'));
  const icase = (o.i || o.y) && !o.noi;
  const flags = icase ? 'i' : '';
  let res;
  try {
    res = pats.map((p) => {
      let src = o.F ? escapeRegExp(p) : o.P ? p : posixRegExp(p, { ere: o.E }).source;
      if (o.x) src = `^(?:${src})$`;
      else if (o.w) src = `(?<![\\w])(?:${src})(?![\\w])`;
      return new RegExp(src, flags);
    });
  } catch (e) { await ctx.stderr(`grep: ${e.message}\n`); return 2; }
  const oneRe = res.length === 1 ? res[0] : null;
  const matches = (line) => oneRe ? oneRe.test(line) : res.some((r) => r.test(line));
  const allMatches = (line) => {
    const found = [];
    for (const r of res) {
      const g = new RegExp(r.source, r.flags + 'g');
      for (const m of line.matchAll(g)) if (m[0] !== '') found.push([m.index, m[0]]);
    }
    found.sort((a, b) => a[0] - b[0] || b[1].length - a[1].length);
    const out = []; let end = -1;
    for (const [i, s] of found) if (i >= end) { out.push(s); end = i + s.length; }
    return out;
  };
  const after = o.A != null ? _txInt(o.A, 'context length') : (o.C != null ? _txInt(o.C, 'context length') : 0);
  const before = o.B != null ? _txInt(o.B, 'context length') : (o.C != null ? _txInt(o.C, 'context length') : 0);
  const maxCount = o.m != null ? _txInt(o.m, 'max count') : Infinity;
  const recursive = o.r || o.R;
  if (!files.length) files = recursive ? ['.'] : ['-'];
  const multi = files.length > 1 || recursive;
  const withName = o.H || (multi && !o.h);
  const binMode = o.a ? 'text' : (o.I ? 'without-match' : (o.binaryFiles || 'binary'));
  const sep0 = o.Z ? '\0' : null;

  let selectedAny = false, errored = false, quitAll = false;
  const out = new TextOut(ctx);

  // inputs: operands, with directories expanded under -r
  async function* inputs() {
    for (const f of files) {
      if (f === '-') { yield { name: o.label ?? '(standard input)', stdin: true }; continue; }
      if (!ctx.vfs) { yield { error: `${f}: no VFS configured` }; continue; }
      const full = resolvePathIn(ctx, f);
      let st;
      try { st = await ctx.vfs.stat(full); } catch { yield { error: `${f}: No such file or directory` }; continue; }
      if (st.type === 'directory') {
        if (!recursive) { yield { error: `${f}: Is a directory` }; continue; }
        o._dotExplicit = files.length > 1 || pos.includes('.');
        yield* _grepWalk(ctx, full, f, o);
        continue;
      }
      yield { name: f, full };
    }
  }

  for await (const inp of inputs()) {
    if (quitAll) break;
    if (inp.error) { errored = true; await say(inp.error); continue; }
    const src = inp.stdin ? stdinChunks(ctx) : fileChunks(ctx.vfs, inp.full);
    const prefix = (n, sepc) => (withName ? inp.name + (sep0 ?? sepc) : '') + (o.n ? n + sepc : '');
    let count = 0, lineNo = 0, lastPrinted = 0, pendingAfter = 0;
    const beforeBuf = [];
    let binary = null, binaryChecked = false, stop = false;
    let carry = '';
    const dec = utf8Stream();
    const handleLine = async (line) => {
      lineNo++;
      const sel = matches(line) !== !!o.v;
      if (sel) {
        count++;
        selectedAny = true;
        if (o.q) { quitAll = true; stop = true; return; }
        if (o.l || o.L) { stop = true; return; }
        if (binary) { stop = true; return; }
        if (!o.c) {
          if (before || after) {
            if (lastPrinted && lineNo - beforeBuf.length > lastPrinted + 1) out.add('--\n');
            for (const [bn, bl] of beforeBuf) out.add(prefix(bn, '-') + bl + '\n');
            beforeBuf.length = 0;
          }
          if (o.o) { if (!o.v) for (const m of allMatches(line)) out.add(prefix(lineNo, ':') + m + '\n'); }
          else out.add(prefix(lineNo, ':') + line + '\n');
          lastPrinted = lineNo;
          pendingAfter = after;
        }
        if (count >= maxCount) { stop = true; }
      } else if (!o.c && !o.l && !o.L) {
        if (pendingAfter > 0) { out.add(prefix(lineNo, '-') + line + '\n'); lastPrinted = lineNo; pendingAfter--; }
        else if (before) { beforeBuf.push([lineNo, line]); if (beforeBuf.length > before) beforeBuf.shift(); }
      }
      if (out.n >= 65536) await out.flush();
    };
    try {
      for await (const b of src) {
        if (!binaryChecked) {
          binaryChecked = true;
          if (binMode !== 'text' && b.subarray(0, 32768).indexOf(0) >= 0) {
            if (binMode === 'without-match') break;
            binary = true;
          }
        }
        const parts = (carry + dec.push(b)).split('\n');
        carry = parts.pop();
        for (const line of parts) { await handleLine(line); if (stop) break; }
        if (stop) break;
      }
      if (!stop) {
        const rest = carry + dec.end();
        if (rest !== '') await handleLine(rest);
      }
      // trailing context after -m stops reading: GNU prints it; a stopped stream can't, so this is the one difference
    } catch (e) {
      errored = true; await say(`${inp.name}: ${e.message || 'cannot read'}`); continue;
    }
    if (o.q) { if (quitAll) break; continue; }
    if (o.l) { if (count) out.add(inp.name + (sep0 ?? '\n')); }
    else if (o.L) { if (!count) out.add(inp.name + (sep0 ?? '\n')); }
    else if (o.c) out.add((withName ? inp.name + (sep0 ?? ':') : '') + count + '\n');
    else if (binary && count) { await out.flush(); await ctx.stderr(`grep: ${inp.name}: binary file matches\n`); }
    await out.flush();
  }
  await out.flush();
  if (o.q && selectedAny) return 0;
  if (errored) return 2;
  if (o.L) return 0;
  return selectedAny ? 0 : 1;
}

// ── sort ──

const _MONTHS = ['JAN', 'FEB', 'MAR', 'APR', 'MAY', 'JUN', 'JUL', 'AUG', 'SEP', 'OCT', 'NOV', 'DEC'];

function _sortKeyDefs(keys, global) {
  return keys.map((k) => {
    const m = /^(\d+)(?:\.(\d+))?([bdfgiMhnRrV]*)(?:,(\d+)(?:\.(\d+))?([bdfgiMhnRrV]*))?$/.exec(k);
    if (!m) throw new Error(`invalid key: '${k}'`);
    const own = (m[3] || '') + (m[6] || '');
    // a key with flags of its own ignores the global ones (GNU)
    const flags = own ? Object.fromEntries([...own].map((c) => [c, true])) : { ...global };
    return {
      f1: +m[1], c1: m[2] ? +m[2] : 1, f2: m[4] ? +m[4] : Infinity, c2: m[5] ? +m[5] : 0,
      b1: own.includes('b') || (!own && global.b), b2: m[6]?.includes('b') || (!own && global.b), flags,
    };
  });
}

function _sortFields(line, t) {
  // → array of [start, end) offsets per field; without -t a field is its leading blanks + the non-blanks
  const out = [];
  if (t != null) {
    let s = 0;
    for (;;) { const i = line.indexOf(t, s); if (i < 0) { out.push([s, line.length]); break; } out.push([s, i]); s = i + t.length; }
    return out;
  }
  let i = 0;
  while (i < line.length) {
    const s = i;
    while (i < line.length && (line[i] === ' ' || line[i] === '\t')) i++;
    while (i < line.length && line[i] !== ' ' && line[i] !== '\t') i++;
    out.push([s, i]);
  }
  if (!out.length) out.push([0, 0]);
  return out;
}

function _sortExtract(line, k, t) {
  const fs = _sortFields(line, t);
  const blank = (s, i) => { while (i < s.length && (s[i] === ' ' || s[i] === '\t')) i++; return i; };
  if (k.f1 > fs.length) return '';
  let [s0] = fs[k.f1 - 1];
  if (k.b1) s0 = blank(line, s0);
  s0 = Math.min(s0 + k.c1 - 1, line.length);
  let e;
  if (k.f2 === Infinity || k.f2 > fs.length) e = line.length;
  else if (k.c2 === 0) e = fs[k.f2 - 1][1];
  else { let s2 = fs[k.f2 - 1][0]; if (k.b2) s2 = blank(line, s2); e = Math.min(s2 + k.c2, line.length); }
  return e > s0 ? line.slice(s0, e) : '';
}

function _sortCmpFor(f) {
  const prep = (s) => {
    if (f.b) s = s.replace(/^[ \t]+/, '');
    if (f.d) s = s.replace(/[^ \t0-9A-Za-z]/g, '');
    if (f.i) s = s.replace(/[\x00-\x1f\x7f]/g, '');
    if (f.f) s = s.toUpperCase();
    return s;
  };
  const byte = (a, b) => (a < b ? -1 : a > b ? 1 : 0);
  if (f.n) {
    const num = (s) => { const m = /^\s*(-?)0*(\d*)(?:\.(\d*))?/.exec(s); const v = parseFloat((m[1] || '') + (m[2] || '0') + '.' + (m[3] || '0')); return Number.isFinite(v) ? v : 0; };
    return (a, b) => num(a) - num(b);
  }
  if (f.g) {
    const num = (s) => { const v = parseFloat(s); return Number.isNaN(v) ? -Infinity : v; };
    return (a, b) => { const x = num(a), y = num(b); return x === y ? 0 : x < y ? -1 : 1; };
  }
  if (f.h) {
    const num = (s) => { const m = /^\s*(-?\d*\.?\d+)\s*([KMGTPEZY]?)/i.exec(s); if (!m) return 0; return parseFloat(m[1]) * 1024 ** (m[2] ? 'KMGTPEZY'.indexOf(m[2].toUpperCase()) + 1 : 0); };
    return (a, b) => num(a) - num(b);
  }
  if (f.M) {
    const mon = (s) => _MONTHS.indexOf(s.trim().slice(0, 3).toUpperCase()) + 1;
    return (a, b) => mon(a) - mon(b);
  }
  if (f.V) {
    const parts = (s) => s.match(/\d+|\D+/g) || [];
    return (a, b) => {
      const x = parts(a), y = parts(b);
      for (let i = 0; i < Math.min(x.length, y.length); i++) {
        const p = x[i], q = y[i];
        const dp = /^\d/.test(p), dq = /^\d/.test(q);
        const c = dp && dq ? (BigInt(p) < BigInt(q) ? -1 : BigInt(p) > BigInt(q) ? 1 : 0) : byte(p, q);
        if (c) return c;
      }
      return x.length - y.length;
    };
  }
  return (a, b) => byte(prep(a), prep(b));
}

async function _sortCmd(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    b: { s: 'b', l: 'ignore-leading-blanks' }, d: { s: 'd', l: 'dictionary-order' },
    f: { s: 'f', l: 'ignore-case' }, g: { s: 'g', l: 'general-numeric-sort' }, i: { s: 'i', l: 'ignore-nonprinting' },
    M: { s: 'M', l: 'month-sort' }, h: { s: 'h', l: 'human-numeric-sort' }, n: { s: 'n', l: 'numeric-sort' },
    R: { s: 'R', l: 'random-sort' }, r: { s: 'r', l: 'reverse' }, V: { s: 'V', l: 'version-sort' },
    c: { s: 'c', l: 'check', arg: false }, C: { s: 'C' }, k: { s: 'k', l: 'key', arg: true, multi: true },
    m: { s: 'm', l: 'merge' }, o: { s: 'o', l: 'output', arg: true }, s: { s: 's', l: 'stable' },
    t: { s: 't', l: 'field-separator', arg: true }, u: { s: 'u', l: 'unique' }, z: { s: 'z', l: 'zero-terminated' },
    S: { s: 'S', l: 'buffer-size', arg: true }, T: { s: 'T', l: 'temporary-directory', arg: true },
    parallel: { l: 'parallel', arg: true },
  });
  if (err) return usageError(ctx, 'sort', err, 2);
  const global = {};
  for (const c of 'bdfgiMhnRrV') if (o[c]) global[c] = true;
  let keys;
  try { keys = _sortKeyDefs(o.k, global); } catch (e) { await ctx.stderr(`sort: ${e.message}\n`); return 2; }
  const t = o.t == null ? null : (o.t === '\\0' ? '\0' : o.t);
  const recSep = o.z ? '\0' : '\n';
  let lines = [];
  let rc = 0;
  for (const name of (pos.length ? pos : ['-'])) {
    try {
      const text = await readAllText(await openInput(name, ctx));
      if (text === '') continue;
      const ls = (text.endsWith(recSep) ? text.slice(0, -1) : text).split(recSep);
      for (const l of ls) lines.push(l);
    } catch (e) { await ctx.stderr(`sort: cannot read: ${name}: ${e.message}\n`); return 2; }
  }
  // comparators: each key (or the whole line), then the whole line bytewise unless -s/-u
  const parts = keys.length ? keys.map((k) => ({ get: (l) => _sortExtract(l, k, t), cmp: _sortCmpFor(k.flags), r: !!k.flags.r, R: !!k.flags.R }))
                            : [{ get: (l) => l, cmp: _sortCmpFor(global), r: !!global.r, R: !!global.R }];
  const salt = Math.random().toString(36);
  const rnd = new Map();
  const rkey = (s) => { if (!rnd.has(s)) rnd.set(s, Math.random()); return rnd.get(s); };
  const keyCmp = (a, b) => {
    for (const p of parts) {
      const x = p.get(a), y = p.get(b);
      let c = p.R ? (x === y ? 0 : rkey(salt + x) - rkey(salt + y)) : p.cmp(x, y);
      if (c && p.r) c = -c;
      if (c) return c;
    }
    return 0;
  };
  const lastResort = !(o.s || o.u);
  const cmp = (a, b) => {
    const c = keyCmp(a, b);
    if (c || !lastResort) return c;
    const d = a < b ? -1 : a > b ? 1 : 0;
    return global.r ? -d : d;
  };
  if (o.c || o.C) {
    for (let i = 1; i < lines.length; i++) {
      const c = cmp(lines[i - 1], lines[i]);
      if (c > 0 || (o.u && keyCmp(lines[i - 1], lines[i]) === 0)) {
        if (!o.C) await ctx.stderr(`sort: ${pos[0] || '-'}:${i + 1}: disorder: ${lines[i]}\n`);
        return 1;
      }
    }
    return 0;
  }
  lines = lines.map((l, i) => [l, i]).sort((a, b) => cmp(a[0], b[0]) || a[1] - b[1]).map((x) => x[0]);
  if (o.u) {
    const u = [];
    for (const l of lines) if (!u.length || keyCmp(u[u.length - 1], l) !== 0) u.push(l);
    lines = u;
  }
  const text = lines.length ? lines.join(recSep) + recSep : '';
  if (o.o) {
    try { const sink = await openFileSink(ctx.vfs, resolvePathIn(ctx, o.o)); await sink.write(text); await sink.close(); }
    catch (e) { await ctx.stderr(`sort: ${o.o}: ${e.message}\n`); return 2; }
  } else {
    for (let i = 0; i < text.length; i += 1 << 20) await ctx.stdout(text.slice(i, i + (1 << 20)));
  }
  return rc;
}

// ── uniq ──

async function _uniqCmd(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    c: { s: 'c', l: 'count' }, d: { s: 'd', l: 'repeated' }, D: { s: 'D', l: 'all-repeated' },
    u: { s: 'u', l: 'unique' }, i: { s: 'i', l: 'ignore-case' }, f: { s: 'f', l: 'skip-fields', arg: true },
    s: { s: 's', l: 'skip-chars', arg: true }, w: { s: 'w', l: 'check-chars', arg: true }, z: { s: 'z', l: 'zero-terminated' },
  });
  if (err) return usageError(ctx, 'uniq', err);
  const skipF = o.f ? +o.f : 0, skipC = o.s ? +o.s : 0, checkW = o.w != null ? +o.w : Infinity;
  const key = (l) => {
    let s = l;
    if (skipF) { const m = new RegExp(`^(?:[ \\t]*[^ \\t]+){${skipF}}`).exec(s); s = m ? s.slice(m[0].length) : ''; }
    if (skipC) s = s.slice(skipC);
    if (checkW !== Infinity) s = s.slice(0, checkW);
    return o.i ? s.toLowerCase() : s;
  };
  let src;
  try { src = await openInput(pos[0] || '-', ctx); }
  catch (e) { await ctx.stderr(`uniq: ${pos[0]}: ${e.message}\n`); return 1; }
  let sink = null;
  if (pos[1]) {
    try { sink = await openFileSink(ctx.vfs, resolvePathIn(ctx, pos[1])); }
    catch (e) { await ctx.stderr(`uniq: ${pos[1]}: ${e.message}\n`); return 1; }
  }
  const outText = { parts: [], n: 0 };
  const put = async (s) => {
    outText.parts.push(s); outText.n += s.length;
    if (outText.n >= 65536) { const t = outText.parts.join(''); outText.parts = []; outText.n = 0; if (sink) await sink.write(t); else await ctx.stdout(t); }
  };
  let prev = null, prevKey = null, run = [];
  const emit = async () => {
    if (prev === null) return;
    const n = run.length;
    if (o.D) { if (n > 1) for (const l of run) await put(l + '\n'); return; }
    if (o.d && n < 2) return;
    if (o.u && n > 1) return;
    await put((o.c ? String(n).padStart(7) + ' ' : '') + prev + '\n');
  };
  for await (const batch of lineBatches(src, {}, o.z ? '\0' : '\n')) {
    for (const l of batch) {
      const k = key(l);
      if (prev !== null && k === prevKey) { run.push(l); continue; }
      await emit();
      prev = l; prevKey = k; run = [l];
    }
  }
  await emit();
  const t = outText.parts.join('');
  if (sink) { await sink.write(t); await sink.close(); } else if (t) await ctx.stdout(t);
  return 0;
}

// ── cut ──

function _cutList(spec) {
  const r = [];
  for (const part of String(spec).split(/[, ]+/).filter(Boolean)) {
    const m = /^(\d*)(-?)(\d*)$/.exec(part);
    if (!m || (m[1] === '' && m[3] === '' )) throw new Error(`invalid range: '${part}'`);
    const lo = m[1] === '' ? 1 : +m[1];
    const hi = m[2] ? (m[3] === '' ? Infinity : +m[3]) : lo;
    if (lo < 1) throw new Error('fields and positions are numbered from 1');
    if (hi < lo) throw new Error('invalid decreasing range');
    r.push([lo, hi]);
  }
  return (i) => r.some(([a, b]) => i >= a && i <= b);
}

async function _cutCmd(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    b: { s: 'b', l: 'bytes', arg: true }, c: { s: 'c', l: 'characters', arg: true }, f: { s: 'f', l: 'fields', arg: true },
    d: { s: 'd', l: 'delimiter', arg: true }, s: { s: 's', l: 'only-delimited' }, n: { s: 'n' },
    complement: { l: 'complement' }, od: { l: 'output-delimiter', arg: true }, z: { s: 'z', l: 'zero-terminated' },
  });
  if (err) return usageError(ctx, 'cut', err);
  const modes = [o.b, o.c, o.f].filter((x) => x != null).length;
  if (modes !== 1) return usageError(ctx, 'cut', modes ? 'only one type of list may be specified' : 'you must specify a list of bytes, characters, or fields');
  let inList;
  try { inList = _cutList(o.b ?? o.c ?? o.f); } catch (e) { return usageError(ctx, 'cut', e.message); }
  const pick = o.complement ? (i) => !inList(i) : inList;
  const d = o.d ?? '\t';
  if (o.f != null && d.length !== 1) return usageError(ctx, 'cut', 'the delimiter must be a single character');
  const od = o.od ?? (o.f != null ? d : '');
  const enc = new TextEncoder(), dec = new TextDecoder();
  const cutLine = (line) => {
    if (o.f != null) {
      if (!line.includes(d)) return o.s ? null : line;
      const fs = line.split(d);
      const keep = [];
      for (let i = 0; i < fs.length; i++) if (pick(i + 1)) keep.push(fs[i]);
      return keep.join(od);
    }
    const units = o.b != null ? enc.encode(line) : [...line];
    if (o.b != null) {
      const keep = [];
      for (let i = 0; i < units.length; i++) if (pick(i + 1)) keep.push(units[i]);
      return dec.decode(new Uint8Array(keep));
    }
    let s = '';
    for (let i = 0; i < units.length; i++) if (pick(i + 1)) s += units[i];
    return s;
  };
  let rc = 0;
  const onErr = async (name, e) => { await ctx.stderr(`cut: ${name}: ${e.message}\n`); rc = 1; };
  const out = new TextOut(ctx);
  const sep = o.z ? '\0' : '\n';
  for await (const batch of lineBatches(inputChunks(pos, ctx, onErr), {}, sep)) {
    for (const l of batch) { const r = cutLine(l); if (r !== null) out.add(r + sep); }
    if (out.n >= 65536) await out.flush();
  }
  await out.flush();
  return rc;
}

// ── tee ──

async function _teeCmd(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    a: { s: 'a', l: 'append' }, i: { s: 'i', l: 'ignore-interrupts' }, p: { s: 'p' }, op: { l: 'output-error', arg: true, optArg: 'warn' },
  });
  if (err) return usageError(ctx, 'tee', err);
  if (pos.length && !ctx.vfs) { await ctx.stderr('tee: no VFS configured for file targets\n'); return 1; }
  let rc = 0;
  const sinks = [];
  for (const p of pos) {
    try { sinks.push({ p, s: await openFileSink(ctx.vfs, resolvePathIn(ctx, p), { append: o.a }) }); }
    catch (e) { await ctx.stderr(`tee: ${p}: ${e.message || 'cannot write'}\n`); rc = 1; }
  }
  let stdoutGone = false;
  try {
    for await (const b of stdinChunks(ctx)) {
      if (!stdoutGone) {
        try { await ctx.stdout(b); }
        catch (e) { if (e && e._pipeClosed) stdoutGone = true; else throw e; }
      }
      for (const x of sinks) {
        if (x.dead) continue;
        try { await x.s.write(b); } catch (e) { await ctx.stderr(`tee: ${x.p}: ${e.message}\n`); x.dead = true; rc = 1; }
      }
    }
  } finally {
    for (const x of sinks) {
      try { await x.s.close(); } catch (e) { await ctx.stderr(`tee: ${x.p}: ${e.message}\n`); rc = 1; }
    }
  }
  return rc;
}

// ── tr ──

const _TR_CLASS = {
  alpha: 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz', digit: '0123456789',
  upper: 'ABCDEFGHIJKLMNOPQRSTUVWXYZ', lower: 'abcdefghijklmnopqrstuvwxyz',
  space: ' \t\n\r\f\v', blank: ' \t', xdigit: '0123456789ABCDEFabcdef',
};
_TR_CLASS.alnum = _TR_CLASS.digit + _TR_CLASS.alpha;
_TR_CLASS.punct = Array.from({ length: 95 }, (_, i) => String.fromCharCode(32 + i)).filter((c) => /[!-\/:-@\[-`{-~]/.test(c)).join('');
_TR_CLASS.print = Array.from({ length: 95 }, (_, i) => String.fromCharCode(32 + i)).join('');
_TR_CLASS.graph = _TR_CLASS.print.slice(1);
_TR_CLASS.cntrl = Array.from({ length: 32 }, (_, i) => String.fromCharCode(i)).join('') + '\x7f';

// Expand a tr SET to an array of characters. `fillTo`: the length [c*] repeats fill.
function _trSet(spec, fillTo = 0) {
  const out = [];
  let fillAt = -1, fillCh = '';
  const esc = (s, i) => {
    const c = s[i + 1];
    if (c === undefined) return ['\\', 1];
    if (/[0-7]/.test(c)) { const m = /^[0-7]{1,3}/.exec(s.slice(i + 1)); return [String.fromCharCode(parseInt(m[0], 8)), 1 + m[0].length]; }
    const map = { n: '\n', t: '\t', r: '\r', a: '\x07', b: '\b', f: '\f', v: '\v', '\\': '\\' };
    return [map[c] ?? c, 2];
  };
  let i = 0;
  while (i < spec.length) {
    let m;
    if ((m = /^\[:([a-z]+):\]/.exec(spec.slice(i)))) {
      if (!_TR_CLASS[m[1]]) throw new Error(`invalid character class '${m[1]}'`);
      out.push(..._TR_CLASS[m[1]]); i += m[0].length; continue;
    }
    if ((m = /^\[=(.)=\]/.exec(spec.slice(i)))) { out.push(m[1]); i += m[0].length; continue; }
    if ((m = /^\[(\\?[^\]]|\\[0-7]{1,3})\*(\d*)\]/.exec(spec.slice(i)))) {
      const ch = m[1].startsWith('\\') ? esc(m[1], 0)[0] : m[1];
      if (m[2] === '' || +m[2] === 0) { fillAt = out.length; fillCh = ch; }
      else for (let k = 0; k < +m[2]; k++) out.push(ch);
      i += m[0].length; continue;
    }
    let ch, n;
    if (spec[i] === '\\') [ch, n] = esc(spec, i); else { ch = spec[i]; n = 1; }
    if (spec[i + n] === '-' && i + n + 1 < spec.length) {
      let hi, n2;
      if (spec[i + n + 1] === '\\') [hi, n2] = esc(spec, i + n + 1); else { hi = spec[i + n + 1]; n2 = 1; }
      const a = ch.codePointAt(0), b = hi.codePointAt(0);
      if (b < a) throw new Error(`range-endpoints of '${ch}-${hi}' are in reverse collating sequence order`);
      for (let c = a; c <= b; c++) out.push(String.fromCodePoint(c));
      i += n + 1 + n2; continue;
    }
    out.push(ch); i += n;
  }
  if (fillAt >= 0) {
    const need = Math.max(0, fillTo - out.length);
    out.splice(fillAt, 0, ...Array(need).fill(fillCh));
  }
  return out;
}

async function _trCmd(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    c: { s: 'c', l: 'complement' }, C: { s: 'C' }, d: { s: 'd', l: 'delete' },
    s: { s: 's', l: 'squeeze-repeats' }, t: { s: 't', l: 'truncate-set1' },
  });
  if (err) return usageError(ctx, 'tr', err);
  const comp = o.c || o.C;
  const need = (o.d && !o.s) ? 1 : (o.d && o.s) ? 2 : (o.s && pos.length < 2) ? 1 : 2;
  if (pos.length < need) return usageError(ctx, 'tr', pos.length ? `missing operand after '${pos[pos.length - 1]}'` : 'missing operand');
  let set1, set2 = null;
  try {
    set1 = _trSet(pos[0]);
    if (pos.length > 1) set2 = _trSet(pos[1], set1.length);
  } catch (e) { return usageError(ctx, 'tr', e.message); }
  const translating = !o.d && set2 !== null;
  if (translating && o.t && !comp) set1 = set1.slice(0, set2.length);
  const in1 = new Set(set1);
  const inSet1 = comp ? (c) => !in1.has(c) : (c) => in1.has(c);
  let map = null, compTo = null;
  if (translating) {
    if (!set2.length) return usageError(ctx, 'tr', 'when not truncating set1, string2 must be non-empty');
    if (comp) compTo = set2[set2.length - 1];
    else {
      map = new Map();
      for (let k = 0; k < set1.length; k++) map.set(set1[k], set2[Math.min(k, set2.length - 1)]);
    }
  }
  const sq = o.s ? new Set(translating || (o.d && set2) ? set2 : set1) : null;
  const sqTest = o.s ? ((translating || o.d) ? (c) => sq.has(c) : inSet1) : null;
  let last = null;
  for await (const t of textChunks(stdinChunks(ctx))) {
    let out = '';
    for (const ch of t) {
      let c = ch;
      if (o.d && inSet1(c)) continue;
      if (translating && inSet1(c)) c = comp ? compTo : map.get(c);
      if (sqTest && c === last && sqTest(c)) continue;
      out += c; last = c;
    }
    if (out) await ctx.stdout(out);
  }
  return 0;
}

// ── base64 ──

async function _base64Cmd(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    d: { s: 'd', l: 'decode' }, i: { s: 'i', l: 'ignore-garbage' }, w: { s: 'w', l: 'wrap', arg: true },
  });
  if (err) return usageError(ctx, 'base64', err);
  let src;
  try { src = await openInput(pos[0] || '-', ctx); }
  catch (e) { await ctx.stderr(`base64: ${pos[0]}: ${e.message}\n`); return 1; }
  const A = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
  if (o.d) {
    const val = new Int16Array(128).fill(-1);
    for (let k = 0; k < 64; k++) val[A.charCodeAt(k)] = k;
    let acc = 0, bits = 0, pad = false;
    for await (const b of src) {
      const out = new Uint8Array(Math.ceil(b.length * 3 / 4) + 3);
      let n = 0;
      for (let k = 0; k < b.length; k++) {
        const c = b[k];
        if (c === 61) { pad = true; continue; }                  // '='
        const v = c < 128 ? val[c] : -1;
        if (v < 0) {
          if (c === 10 || c === 13 || c === 32 || c === 9 || o.i) continue;
          await ctx.stdout(out.subarray(0, n));
          await ctx.stderr('base64: invalid input\n');
          return 1;
        }
        if (pad && !o.i) { await ctx.stdout(out.subarray(0, n)); await ctx.stderr('base64: invalid input\n'); return 1; }
        acc = (acc << 6) | v; bits += 6;
        if (bits >= 8) { bits -= 8; out[n++] = (acc >> bits) & 255; }
      }
      acc &= (1 << bits) - 1;
      if (n) await ctx.stdout(out.subarray(0, n));
    }
    return 0;
  }
  const wrap = o.w != null ? +o.w : 76;
  let rest = new Uint8Array(0), col = 0;
  const encode = (b) => {
    let s = '';
    for (let k = 0; k + 2 < b.length; k += 3) {
      const x = (b[k] << 16) | (b[k + 1] << 8) | b[k + 2];
      s += A[x >> 18] + A[(x >> 12) & 63] + A[(x >> 6) & 63] + A[x & 63];
    }
    return s;
  };
  const wrapOut = (s) => {
    if (!wrap) return s;
    let r = '';
    while (s.length) {
      const take = Math.min(wrap - col, s.length);
      r += s.slice(0, take); s = s.slice(take); col += take;
      if (col === wrap) { r += '\n'; col = 0; }
    }
    return r;
  };
  for await (const b0 of src) {
    const b = rest.length ? concatBytes([rest, b0]) : b0;
    const whole = b.length - (b.length % 3);
    const s = encode(b.subarray(0, whole));
    rest = b.slice(whole);
    if (s) await ctx.stdout(wrapOut(s));
  }
  let tail = '';
  if (rest.length === 1) { const x = rest[0] << 16; tail = A[x >> 18] + A[(x >> 12) & 63] + '=='; }
  else if (rest.length === 2) { const x = (rest[0] << 16) | (rest[1] << 8); tail = A[x >> 18] + A[(x >> 12) & 63] + A[(x >> 6) & 63] + '='; }
  let end = wrapOut(tail);
  if (wrap && col > 0) end += '\n';
  if (!wrap) end += '\n';
  if (end) await ctx.stdout(end);
  return 0;
}

// ── md5sum sha1sum sha256sum sha512sum cksum ──

function _hashCmd(alg) {
  const cmd = alg === 'cksum' ? 'cksum' : alg + 'sum';
  return async (argv, ctx) => {
    const { o, pos, err } = parseOpts(argv, {
      c: { s: 'c', l: 'check' }, b: { s: 'b', l: 'binary' }, t: { s: 't', l: 'text' },
      quiet: { l: 'quiet' }, status: { l: 'status' }, w: { s: 'w', l: 'warn' }, strict: { l: 'strict' },
      tag: { l: 'tag' },
    });
    if (err) return usageError(ctx, cmd, err);
    const digest = async (name) => {
      const h = createHasher(alg);
      for await (const b of await openInput(name, ctx)) h.update(b);
      return h.hex();
    };
    let rc = 0;
    if (o.c && alg !== 'cksum') {
      let bad = 0, unreadable = 0, malformed = 0;
      for (const list of (pos.length ? pos : ['-'])) {
        let text;
        try { text = await readAllText(await openInput(list, ctx)); }
        catch (e) { await ctx.stderr(`${cmd}: ${list}: ${e.message}\n`); rc = 1; continue; }
        for (const line of text.split('\n')) {
          if (!line.trim()) continue;
          let want, name, m;
          if ((m = /^([0-9a-fA-F]+) [ *](.+)$/.exec(line))) { want = m[1]; name = m[2]; }
          else if ((m = /^[A-Z0-9]+ \((.+)\) = ([0-9a-fA-F]+)$/.exec(line))) { name = m[1]; want = m[2]; }
          else { malformed++; continue; }
          let got;
          try { got = await digest(name); }
          catch (e) { await ctx.stderr(`${cmd}: ${name}: ${e.message}\n`); if (!o.status) await ctx.stdout(`${name}: FAILED open or read\n`); unreadable++; continue; }
          const ok = got === want.toLowerCase();
          if (!ok) bad++;
          if (!o.status && !(ok && o.quiet)) await ctx.stdout(`${name}: ${ok ? 'OK' : 'FAILED'}\n`);
        }
      }
      if (!o.status) {
        if (bad) await ctx.stderr(`${cmd}: WARNING: ${bad} computed checksum${bad > 1 ? 's' : ''} did NOT match\n`);
        if (unreadable) await ctx.stderr(`${cmd}: WARNING: ${unreadable} listed file${unreadable > 1 ? 's' : ''} could not be read\n`);
        if (malformed && o.w) await ctx.stderr(`${cmd}: WARNING: ${malformed} line${malformed > 1 ? 's are' : ' is'} improperly formatted\n`);
      }
      return (bad || unreadable || rc || (o.strict && malformed)) ? 1 : 0;
    }
    for (const name of (pos.length ? pos : ['-'])) {
      try {
        const d = await digest(name);
        if (alg === 'cksum') await ctx.stdout(name === '-' ? `${d}\n` : `${d} ${name}\n`);
        else if (o.tag) await ctx.stdout(`${alg.toUpperCase()} (${name}) = ${d}\n`);
        else await ctx.stdout(`${d}  ${name}\n`);
      } catch (e) {
        await ctx.stderr(`${cmd}: ${name}: ${e.message || 'cannot read'}\n`);
        rc = 1;
      }
    }
    return rc;
  };
}

// ── xargs ──

// Split xargs input into arguments the way GNU does by default: blanks separate,
// "…" and '…' quote, \ escapes. Streaming: yields arguments (and, for -L, line ends).
async function* _xargsTokens(chunks, mode, delim) {
  if (mode === 'delim') {
    let carry = '';
    for await (const t of textChunks(chunks)) {
      const parts = (carry + t).split(delim);
      carry = parts.pop();
      for (const p of parts) yield { arg: p };
    }
    if (carry !== '') yield { arg: delim === '\n' ? carry.replace(/\n$/, '') : carry };
    return;
  }
  if (mode === 'line') {
    let carry = '';
    for await (const t of textChunks(chunks)) {
      const parts = (carry + t).split('\n');
      carry = parts.pop();
      for (const p of parts) { const s = p.replace(/^[ \t]+/, ''); if (s) yield { arg: s, eol: true }; }
    }
    const s = carry.replace(/^[ \t]+/, '');
    if (s) yield { arg: s, eol: true };
    return;
  }
  let cur = null, q = null, esc = false;
  for await (const t of textChunks(chunks)) {
    for (const ch of t) {
      if (esc) { cur = (cur ?? '') + ch; esc = false; continue; }
      if (q) {
        if (ch === q) { q = null; continue; }
        if (ch === '\n') throw new Error(`unmatched ${q === '"' ? 'double' : 'single'} quote; by default quotes are special to xargs unless you use the -0 option`);
        cur = (cur ?? '') + ch; continue;
      }
      if (ch === '\\') { esc = true; continue; }
      if (ch === '"' || ch === "'") { q = ch; cur = cur ?? ''; continue; }
      if (ch === ' ' || ch === '\t' || ch === '\n') {
        if (cur !== null) { yield { arg: cur, eol: ch === '\n' }; cur = null; }
        else if (ch === '\n') yield { eol: true };
        continue;
      }
      cur = (cur ?? '') + ch;
    }
  }
  if (q) throw new Error(`unmatched ${q === '"' ? 'double' : 'single'} quote; by default quotes are special to xargs unless you use the -0 option`);
  if (cur !== null) yield { arg: cur, eol: true };
}

async function _xargsCmd(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    zero: { s: '0', l: 'null' }, a: { s: 'a', l: 'arg-file', arg: true }, d: { s: 'd', l: 'delimiter', arg: true },
    E: { s: 'E', arg: true }, I: { s: 'I', arg: true }, i: { s: 'i', l: 'replace', arg: true, optArg: '{}' },
    L: { s: 'L', l: 'max-lines', arg: true }, n: { s: 'n', l: 'max-args', arg: true },
    P: { s: 'P', l: 'max-procs', arg: true }, r: { s: 'r', l: 'no-run-if-empty' }, s: { s: 's', l: 'max-chars', arg: true },
    t: { s: 't', l: 'verbose' }, p: { s: 'p', l: 'interactive' }, x: { s: 'x', l: 'exit' },
  }, { stopAtOperand: true });
  if (err) return usageError(ctx, 'xargs', err);
  const cmd = pos.length ? pos : ['echo'];
  const repl = o.I ?? o.i;
  let delim = o.zero ? '\0' : null;
  if (o.d != null) delim = o.d.replace(/\\n/g, '\n').replace(/\\t/g, '\t').replace(/\\0/g, '\0');
  const mode = delim != null ? 'delim' : (repl != null ? 'line' : 'blank');
  const maxArgs = repl != null ? 1 : (o.n ? Math.max(1, +o.n) : Infinity);
  const maxLines = o.L ? Math.max(1, +o.L) : (repl != null ? 1 : Infinity);
  let src;
  try { src = o.a ? await openInput(o.a, ctx) : stdinChunks(ctx); }
  catch (e) { await ctx.stderr(`xargs: ${o.a}: ${e.message}\n`); return 1; }
  let status = 0;
  const run = async (args) => {
    const call = repl != null ? cmd.map((a) => a.split(repl).join(args[0] ?? '')) : [...cmd, ...args];
    if (o.t) await ctx.stderr(call.join(' ') + '\n');
    const name = call[0];
    const child = { ...ctx, stdin: '', _redirectFlush: null };
    let r;
    if (ctx.builtins.has(name)) r = await ctx.builtins.get(name)(call, child);
    else if (ctx.onCommand) r = await ctx.onCommand(name, call, child);
    else { await ctx.stderr(`xargs: ${name}: No such file or directory\n`); r = 127; }
    r = typeof r === 'number' ? r : 0;
    if (r === 127 || r === 126) { status = r; return false; }
    if (r === 255) { await ctx.stderr(`xargs: ${name}: exited with status 255; aborting\n`); status = 124; return false; }
    if (r !== 0) status = 123;
    return true;
  };
  let batch = [], lines = 0;
  try {
    for await (const tok of _xargsTokens(src, mode, delim)) {
      if (tok.arg !== undefined) {
        if (o.E != null && mode === 'blank' && tok.arg === o.E) break;
        batch.push(tok.arg);
      }
      if (tok.eol) lines++;
      if (batch.length >= maxArgs || (maxLines !== Infinity && lines >= maxLines && batch.length)) {
        if (!(await run(batch))) return status;
        batch = []; lines = 0;
      }
    }
  } catch (e) {
    await ctx.stderr(`xargs: ${e.message}\n`);
    return 1;
  }
  if (batch.length) await run(batch);
  return status;
}

export function textBuiltins() {
  return {
    cat: _catCmd, head: _headCmd, tail: _tailCmd, wc: _wcCmd, grep: _grepCmd,
    egrep: (argv, ctx) => _grepCmd([argv[0], '-E', ...argv.slice(1)], ctx),
    fgrep: (argv, ctx) => _grepCmd([argv[0], '-F', ...argv.slice(1)], ctx),
    sort: _sortCmd, uniq: _uniqCmd, cut: _cutCmd, tee: _teeCmd, tr: _trCmd,
    base64: _base64Cmd, md5sum: _hashCmd('md5'), sha1sum: _hashCmd('sha1'),
    sha256sum: _hashCmd('sha256'), sha512sum: _hashCmd('sha512'), cksum: _hashCmd('cksum'),
    xargs: _xargsCmd,
  };
}
