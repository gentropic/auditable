// builtins-coreutils.js — the rest of the everyday coreutils, GNU behaviour.
//
// paths:   basename dirname realpath readlink rmdir unlink mktemp truncate
// text:    nl paste join comm tac rev fold expand unexpand split shuf od expr cmp yes
// system:  printenv uname whoami nproc timeout
//
// Streaming where the command allows it (nl paste join comm rev fold expand unexpand
// split cmp od); tac and shuf need the whole input, as everywhere.


import {
  stdinChunks, inputChunks, textChunks, lineBatches, readAllText, readAllBytes,
  concatBytes, StdinReader, openFileSink, checkpoint, childSignal, interruptError,
} from './stream.js';
import { parseOpts, usageError, resolvePathIn, openInput, TextOut, parseSize } from './builtins-text.js';
import { posixRegExp } from './posix-re.js';

// ── shared ──

// A line-at-a-time reader over one operand; '-' shares one reader across the command
// (paste - - reads alternate lines of the same stdin).
function _cuLineReaders(ctx) {
  let stdinReader = null;
  return async (name) => {
    if (name === '-') {
      if (!stdinReader) stdinReader = new StdinReader({ [Symbol.asyncIterator]: () => stdinChunks(ctx)[Symbol.asyncIterator]() });
      return stdinReader;
    }
    return new StdinReader(await openInput(name, ctx));
  };
}

function _cuNorm(path) {
  const parts = [];
  for (const c of path.split('/')) {
    if (!c || c === '.') continue;
    if (c === '..') parts.pop(); else parts.push(c);
  }
  return '/' + parts.join('/');
}


// ── basename / dirname ──

function _cuBase(name, suffix) {
  if (name === '') return '';
  let s = name.replace(/\/+$/, '');
  if (s === '') return '/';
  s = s.slice(s.lastIndexOf('/') + 1);
  if (suffix && s !== suffix && s.endsWith(suffix)) s = s.slice(0, -suffix.length);
  return s;
}

async function _cuBasename(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, { a: { s: 'a', l: 'multiple' }, s: { s: 's', l: 'suffix', arg: true }, z: { s: 'z', l: 'zero' } });
  if (err) return usageError(ctx, 'basename', err);
  if (!pos.length) return usageError(ctx, 'basename', 'missing operand');
  const end = o.z ? '\0' : '\n';
  const multi = o.a || o.s != null;
  if (!multi && pos.length > 2) return usageError(ctx, 'basename', `extra operand '${pos[2]}'`);
  const names = multi ? pos : [pos[0]];
  const suffix = multi ? o.s : pos[1];
  await ctx.stdout(names.map((n) => _cuBase(n, suffix) + end).join(''));
  return 0;
}

async function _cuDirname(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, { z: { s: 'z', l: 'zero' } });
  if (err) return usageError(ctx, 'dirname', err);
  if (!pos.length) return usageError(ctx, 'dirname', 'missing operand');
  const dir = (n) => {
    let s = n.replace(/\/+$/, '');
    if (s === '') return n.startsWith('/') ? '/' : '.';
    const k = s.lastIndexOf('/');
    if (k < 0) return '.';
    s = s.slice(0, k).replace(/\/+$/, '');
    return s === '' ? '/' : s;
  };
  await ctx.stdout(pos.map((n) => dir(n) + (o.z ? '\0' : '\n')).join(''));
  return 0;
}

// ── realpath / readlink ──

// mode: 'e' every component must exist, 'f' all but the last, 'm' none
async function _cuResolve(ctx, name, mode, followLinks = true) {
  const vfs = ctx.vfs;
  const abs = name.startsWith('/') ? name : (ctx.cwd.endsWith('/') ? ctx.cwd : ctx.cwd + '/') + name;
  let queue = abs.split('/').filter((c) => c && c !== '.');
  const out = [];
  let hops = 0;
  const canLink = followLinks && typeof vfs.lstat === 'function' && typeof vfs.readlink === 'function';
  while (queue.length) {
    const c = queue.shift();
    if (c === '.') continue;
    if (c === '..') { out.pop(); continue; }
    const cand = '/' + [...out, c].join('/');
    let st = null;
    try { st = canLink ? await vfs.lstat(cand) : await vfs.stat(cand); } catch { st = null; }
    if (!st) {
      if (mode === 'm' || (mode === 'f' && queue.length === 0)) { out.push(c); continue; }
      throw new Error('No such file or directory');
    }
    if (canLink && st.type === 'symlink') {
      if (++hops > 40) throw new Error('Too many levels of symbolic links');
      const target = await vfs.readlink(cand);
      if (target.startsWith('/')) out.length = 0;
      queue = [...target.split('/').filter((x) => x && x !== '.'), ...queue];
      continue;
    }
    if (st.type !== 'directory' && queue.length && mode !== 'm') throw new Error('Not a directory');
    out.push(c);
  }
  return '/' + out.join('/');
}

function _cuRelative(from, to) {
  const a = from.split('/').filter(Boolean), b = to.split('/').filter(Boolean);
  let k = 0;
  while (k < a.length && k < b.length && a[k] === b[k]) k++;
  const up = a.slice(k).map(() => '..');
  const rel = [...up, ...b.slice(k)].join('/');
  return rel || '.';
}

async function _cuRealpath(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    e: { s: 'e', l: 'canonicalize-existing' }, m: { s: 'm', l: 'canonicalize-missing' },
    s: { s: 's', l: ['strip', 'no-symlinks'] }, q: { s: 'q', l: 'quiet' }, z: { s: 'z', l: 'zero' },
    rel: { l: 'relative-to', arg: true }, base: { l: 'relative-base', arg: true }, L: { s: 'L', l: 'logical' }, P: { s: 'P', l: 'physical' },
  });
  if (err) return usageError(ctx, 'realpath', err);
  if (!pos.length) return usageError(ctx, 'realpath', 'missing operand');
  const mode = o.e ? 'e' : o.m ? 'm' : 'f';
  let rc = 0;
  let relTo = null;
  if (o.rel) { try { relTo = await _cuResolve(ctx, o.rel, 'm', !o.s); } catch (e) { await ctx.stderr(`realpath: ${o.rel}: ${e.message}\n`); return 1; } }
  for (const p of pos) {
    try {
      let r = await _cuResolve(ctx, p, mode, !o.s);
      if (relTo) r = _cuRelative(relTo, r);
      await ctx.stdout(r + (o.z ? '\0' : '\n'));
    } catch (e) {
      if (!o.q) await ctx.stderr(`realpath: ${p}: ${e.message}\n`);
      rc = 1;
    }
  }
  return rc;
}

async function _cuReadlink(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    f: { s: 'f', l: 'canonicalize' }, e: { s: 'e', l: 'canonicalize-existing' }, m: { s: 'm', l: 'canonicalize-missing' },
    n: { s: 'n', l: 'no-newline' }, q: { s: 'q', l: 'quiet' }, s: { s: 's', l: 'silent' }, v: { s: 'v', l: 'verbose' }, z: { s: 'z', l: 'zero' },
  });
  if (err) return usageError(ctx, 'readlink', err);
  if (!pos.length) return usageError(ctx, 'readlink', 'missing operand');
  const end = o.z ? '\0' : (o.n && pos.length === 1 ? '' : '\n');
  let rc = 0;
  for (const p of pos) {
    try {
      let r;
      if (o.f || o.e || o.m) r = await _cuResolve(ctx, p, o.e ? 'e' : o.m ? 'm' : 'f');
      else {
        if (typeof ctx.vfs.readlink !== 'function') throw new Error('Invalid argument');
        r = await ctx.vfs.readlink(resolvePathIn(ctx, p));
      }
      await ctx.stdout(r + end);
    } catch (e) {
      if (o.v) await ctx.stderr(`readlink: ${p}: ${e.message}\n`);
      rc = 1;
    }
  }
  return rc;
}

// ── rmdir / unlink ──

async function _cuRmdir(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, { p: { s: 'p', l: 'parents' }, v: { s: 'v', l: 'verbose' }, ign: { l: 'ignore-fail-on-non-empty' } });
  if (err) return usageError(ctx, 'rmdir', err);
  if (!pos.length) return usageError(ctx, 'rmdir', 'missing operand');
  let rc = 0;
  const one = async (p) => {
    const full = resolvePathIn(ctx, p);
    let st;
    try { st = await ctx.vfs.stat(full); } catch { throw new Error(`failed to remove '${p}': No such file or directory`); }
    if (st.type !== 'directory') throw new Error(`failed to remove '${p}': Not a directory`);
    const kids = await ctx.vfs.readdir(full);
    if (kids.length) { if (o.ign) return false; throw new Error(`failed to remove '${p}': Directory not empty`); }
    await ctx.vfs.rmdir(full);
    if (o.v) await ctx.stdout(`rmdir: removing directory, '${p}'\n`);
    return true;
  };
  for (const p of pos) {
    try {
      if (!(await one(p))) continue;
      if (o.p) {
        let d = p.replace(/\/+$/, '');
        while (d.includes('/')) {
          d = d.slice(0, d.lastIndexOf('/')).replace(/\/+$/, '');
          if (!d) break;
          if (!(await one(d))) break;
        }
      }
    } catch (e) { await ctx.stderr(`rmdir: ${e.message}\n`); rc = 1; }
  }
  return rc;
}

async function _cuUnlink(argv, ctx) {
  const pos = argv.slice(1).filter((a) => a !== '--');
  if (pos.length !== 1) return usageError(ctx, 'unlink', pos.length ? `extra operand '${pos[1]}'` : 'missing operand');
  const full = resolvePathIn(ctx, pos[0]);
  try {
    const st = await ctx.vfs.stat(full);
    if (st.type === 'directory') throw new Error('Is a directory');
    await ctx.vfs.unlink(full);
    return 0;
  } catch (e) {
    await ctx.stderr(`unlink: cannot unlink '${pos[0]}': ${/no such|ENOENT/i.test(e.message) ? 'No such file or directory' : e.message}\n`);
    return 1;
  }
}

// ── mktemp ──

async function _cuMktemp(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    d: { s: 'd', l: 'directory' }, u: { s: 'u', l: 'dry-run' }, q: { s: 'q', l: 'quiet' },
    p: { s: 'p', arg: true }, tmpdir: { l: 'tmpdir', arg: true, optArg: '' }, t: { s: 't' }, suffix: { l: 'suffix', arg: true },
  });
  if (err) return usageError(ctx, 'mktemp', err);
  if (o.p == null && o.tmpdir != null) o.p = o.tmpdir;
  if (pos.length > 1) return usageError(ctx, 'mktemp', `too many templates`);
  let tpl = pos[0] ?? 'tmp.XXXXXXXXXX';
  let suffix = o.suffix ?? '';
  if (o.suffix == null) {
    const m = /X{3,}([^X]*)$/.exec(tpl);
    if (m && m[1] && !m[1].includes('/')) { suffix = m[1]; tpl = tpl.slice(0, -m[1].length); }
  }
  const xs = /X*$/.exec(tpl)[0].length;
  if (xs < 3) { await ctx.stderr(`mktemp: too few X's in template '${pos[0]}'\n`); return 1; }
  const tmpdir = (o.p != null && o.p !== '') ? o.p : (ctx.env.get('TMPDIR') || '/tmp');
  let dir = '';
  if (o.p != null || o.t || pos[0] === undefined) { if (tpl.includes('/') && o.t) { await ctx.stderr('mktemp: invalid template, contains directory separator\n'); return 1; } dir = tmpdir.replace(/\/+$/, '') + '/'; }
  const A = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789';
  for (let attempt = 0; attempt < 100; attempt++) {
    const rnd = new Uint8Array(xs);
    crypto.getRandomValues(rnd);
    const name = dir + tpl.slice(0, tpl.length - xs) + Array.from(rnd, (b) => A[b % A.length]).join('') + suffix;
    const full = resolvePathIn(ctx, name);
    let exists = true;
    try { await ctx.vfs.stat(full); } catch { exists = false; }
    if (exists) continue;
    if (!o.u) {
      try { if (o.d) await ctx.vfs.mkdir(full); else await ctx.vfs.writeFile(full, ''); }
      catch (e) {
        if (!o.q) await ctx.stderr(`mktemp: failed to create ${o.d ? 'directory' : 'file'} via template '${dir + tpl + suffix}': ${/ENOENT|no such/i.test(String(e.message || e.code)) ? 'No such file or directory' : e.message}\n`);
        return 1;
      }
    }
    await ctx.stdout(name + '\n');
    return 0;
  }
  await ctx.stderr('mktemp: could not find a free name\n');
  return 1;
}

// ── truncate ──

async function _cuTruncate(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    s: { s: 's', l: 'size', arg: true }, c: { s: 'c', l: 'no-create' }, r: { s: 'r', l: 'reference', arg: true },
    o: { s: 'o', l: 'io-blocks' },
  });
  if (err) return usageError(ctx, 'truncate', err);
  if (o.s == null && o.r == null) return usageError(ctx, 'truncate', "you must specify either '--size' or '--reference'");
  if (!pos.length) return usageError(ctx, 'truncate', 'missing file operand');
  let op = '=', amount = 0;
  if (o.s != null) {
    const m = /^([+\-<>/%]?)(.+)$/.exec(o.s.trim());
    op = m[1] || '=';
    try { amount = parseSize(m[2]); } catch { await ctx.stderr(`truncate: Invalid number: '${o.s}'\n`); return 1; }
  }
  let refSize = null;
  if (o.r != null) {
    try { refSize = (await ctx.vfs.stat(resolvePathIn(ctx, o.r))).size || 0; }
    catch { await ctx.stderr(`truncate: cannot stat '${o.r}': No such file or directory\n`); return 1; }
    if (o.s == null) { op = '='; amount = refSize; }
  }
  let rc = 0;
  for (const p of pos) {
    const full = resolvePathIn(ctx, p);
    let cur = 0, exists = true;
    try { const st = await ctx.vfs.stat(full); if (st.type === 'directory') { await ctx.stderr(`truncate: cannot open '${p}' for writing: Is a directory\n`); rc = 1; continue; } cur = st.size || 0; }
    catch { exists = false; }
    if (!exists && o.c) continue;
    const base = refSize != null && o.s != null ? refSize : cur;
    let size;
    switch (op) {
      case '=': size = amount; break;
      case '+': size = base + amount; break;
      case '-': size = Math.max(0, base - amount); break;
      case '<': size = Math.min(base, amount); break;
      case '>': size = Math.max(base, amount); break;
      case '/': size = amount ? Math.floor(base / amount) * amount : base; break;
      case '%': size = amount ? Math.ceil(base / amount) * amount : base; break;
    }
    try { await ctx.vfs.truncate(full, size); }
    catch (e) { await ctx.stderr(`truncate: cannot open '${p}' for writing: ${e.message}\n`); rc = 1; }
  }
  return rc;
}

// ── nl ──

async function _cuNl(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    b: { s: 'b', l: 'body-numbering', arg: true }, n: { s: 'n', l: 'number-format', arg: true },
    w: { s: 'w', l: 'number-width', arg: true }, s: { s: 's', l: 'number-separator', arg: true },
    v: { s: 'v', l: 'starting-line-number', arg: true }, i: { s: 'i', l: 'line-increment', arg: true },
    h: { s: 'h', l: 'header-numbering', arg: true }, f: { s: 'f', l: 'footer-numbering', arg: true },
    d: { s: 'd', l: 'section-delimiter', arg: true }, p: { s: 'p', l: 'no-renumber' }, l: { s: 'l', l: 'join-blank-lines', arg: true },
  });
  if (err) return usageError(ctx, 'nl', err);
  const style = o.b ?? 't';
  let numbered;
  if (style === 'a') numbered = () => true;
  else if (style === 't') numbered = (l) => l !== '';
  else if (style === 'n') numbered = () => false;
  else if (style[0] === 'p') { const re = posixRegExp(style.slice(1)); numbered = (l) => re.test(l); }
  else return usageError(ctx, 'nl', `invalid body numbering style: '${style}'`);
  const fmt = o.n ?? 'rn', width = o.w != null ? +o.w : 6, sep = o.s ?? '\t';
  let num = o.v != null ? +o.v : 1;
  const inc = o.i != null ? +o.i : 1;
  const pad = (k) => fmt === 'ln' ? String(k).padEnd(width) : fmt === 'rz' ? (k < 0 ? '-' + String(-k).padStart(width - 1, '0') : String(k).padStart(width, '0')) : String(k).padStart(width);
  const out = new TextOut(ctx);
  let rc = 0;
  const onErr = async (name, e) => { await ctx.stderr(`nl: ${name}: ${e.message}\n`); rc = 1; };
  const st = {};
  for await (const batch of lineBatches(inputChunks(pos, ctx, onErr), st)) {
    for (let k = 0; k < batch.length; k++) {
      const l = batch[k];
      const nl = '\n';
      if (numbered(l)) { out.add(pad(num) + sep + l + nl); num += inc; }
      else out.add(' '.repeat(width) + ' '.repeat(sep.length) + l + nl);
    }
    if (out.n >= 65536) await out.flush();
  }
  await out.flush();
  return rc;
}

// ── paste ──

function _cuDelims(spec) {
  const out = [];
  for (let k = 0; k < spec.length; k++) {
    const c = spec[k];
    if (c !== '\\') { out.push(c); continue; }
    const d = spec[++k];
    out.push(d === 'n' ? '\n' : d === 't' ? '\t' : d === '0' ? '' : d === '\\' ? '\\' : (d ?? '\\'));
  }
  return out.length ? out : [''];
}

async function _cuPaste(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, { d: { s: 'd', l: 'delimiters', arg: true }, s: { s: 's', l: 'serial' }, z: { s: 'z', l: 'zero-terminated' } });
  if (err) return usageError(ctx, 'paste', err);
  const names = pos.length ? pos : ['-'];
  const delims = _cuDelims(o.d ?? '\t');
  const eol = o.z ? '\0' : '\n';
  const open = _cuLineReaders(ctx);
  const readers = [];
  for (const n of names) {
    try { readers.push(await open(n)); }
    catch (e) { await ctx.stderr(`paste: ${n}: ${e.message}\n`); return 1; }
  }
  const out = new TextOut(ctx);
  if (o.s) {
    for (const r of readers) {
      let line, k = 0, s = '', any = false;
      while ((line = await r.readRecord(eol)) !== null) { s += (any ? delims[(k++) % delims.length] : '') + line; any = true; }
      out.add(s + eol);
      if (out.n >= 65536) await out.flush();
    }
    await out.flush();
    return 0;
  }
  for (;;) {
    const cols = [];
    let live = 0;
    for (const r of readers) {
      const l = await r.readRecord(eol);
      if (l !== null) live++;
      cols.push(l ?? '');
    }
    if (!live) break;
    let s = cols[0];
    for (let k = 1; k < cols.length; k++) s += delims[(k - 1) % delims.length] + cols[k];
    if (out.add(s + eol)) await out.flush();
  }
  await out.flush();
  return 0;
}

// ── join / comm (merges of two sorted inputs) ──

async function _cuJoin(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    t: { s: 't', arg: true }, one: { s: '1', arg: true }, two: { s: '2', arg: true }, j: { s: 'j', arg: true },
    a: { s: 'a', arg: true, multi: true }, v: { s: 'v', arg: true, multi: true }, o: { s: 'o', arg: true },
    e: { s: 'e', arg: true }, i: { s: 'i', l: 'ignore-case' }, header: { l: 'header' },
    check: { l: 'check-order' }, nocheck: { l: 'nocheck-order' }, z: { s: 'z', l: 'zero-terminated' },
  });
  if (err) return usageError(ctx, 'join', err);
  if (pos.length !== 2) return usageError(ctx, 'join', pos.length < 2 ? (pos.length ? `missing operand after '${pos[0]}'` : 'missing operand') : `extra operand '${pos[2]}'`);
  const f1 = +(o.one ?? o.j ?? 1), f2 = +(o.two ?? o.j ?? 1);
  const sep = o.t ?? null;
  const eol = o.z ? '\0' : '\n';
  const split = (l) => sep !== null ? (sep === '' ? [l] : l.split(sep)) : l.trim() === '' ? [] : l.trim().split(/[ \t]+/);
  const outSep = sep ?? ' ';
  const show = new Set([...o.a, ...o.v]);
  const only = new Set(o.v);
  const empty = o.e ?? '';
  let format = null;
  if (o.o && o.o !== 'auto') {
    format = o.o.split(/[,\s]+/).filter(Boolean).map((x) => x === '0' ? { f: 0 } : { file: +x[0], f: +x.slice(2) });
  }
  const key = (fields, f) => { const k = fields[f - 1] ?? ''; return o.i ? k.toLowerCase() : k; };
  const cmp = (a, b) => (a < b ? -1 : a > b ? 1 : 0);
  const open = _cuLineReaders(ctx);
  let r1, r2;
  try { r1 = await open(pos[0]); r2 = await open(pos[1]); }
  catch (e) { await ctx.stderr(`join: ${e.message}\n`); return 1; }
  let autoWidth = null;
  const render = (a, b) => {
    // a, b: field arrays (either may be null for an unpaired line)
    const jk = a ? a[f1 - 1] : b[f2 - 1];
    if (format || (o.o === 'auto')) {
      const fmt = format ?? [{ f: 0 }, ...Array.from({ length: Math.max(0, autoWidth[0] - 1) }, (_, k) => ({ file: 1, f: k + (k + 1 >= f1 ? 2 : 1) })), ...Array.from({ length: Math.max(0, autoWidth[1] - 1) }, (_, k) => ({ file: 2, f: k + (k + 1 >= f2 ? 2 : 1) }))];
      return fmt.map((s) => {
        if (s.f === 0) return jk ?? empty;
        const src = s.file === 1 ? a : b;
        const v = src ? src[s.f - 1] : undefined;
        return v === undefined ? empty : v;
      }).join(outSep);
    }
    const parts = [jk ?? ''];
    if (a) parts.push(...a.filter((_, k) => k !== f1 - 1));
    if (b) parts.push(...b.filter((_, k) => k !== f2 - 1));
    return parts.join(outSep);
  };
  const out = new TextOut(ctx);
  // group reader: all consecutive lines with the same key
  const grouper = (r, f, which) => {
    let pending = null, prevKey = null, line = 0;
    const state = { disorder: false };
    const next = async () => { const l = await r.readRecord(eol); if (l === null) return null; line++; return split(l); };
    state.group = async () => {
      const first = pending ?? await next();
      pending = null;
      if (!first) return null;
      const k = key(first, f);
      if (prevKey !== null && cmp(prevKey, k) > 0) state.disorder = true;
      prevKey = k;
      const g = [first];
      for (;;) {
        const n = await next();
        if (!n) break;
        if (key(n, f) === k) { g.push(n); continue; }
        pending = n; break;
      }
      return { k, g };
    };
    return state;
  };
  const G1 = grouper(r1, f1, 1), G2 = grouper(r2, f2, 2);
  if (o.header) {
    const h1 = await r1.readRecord(eol), h2 = await r2.readRecord(eol);
    if (h1 !== null || h2 !== null) {
      const a = h1 !== null ? split(h1) : null, b = h2 !== null ? split(h2) : null;
      if (o.o === 'auto') autoWidth = [a ? a.length : 0, b ? b.length : 0];
      out.add(render(a, b) + eol);
    }
  }
  let g1 = await G1.group(), g2 = await G2.group();
  if (o.o === 'auto' && !autoWidth) autoWidth = [g1 ? g1.g[0].length : 0, g2 ? g2.g[0].length : 0];
  let unpaired = false;
  while (g1 || g2) {
    const c = !g1 ? 1 : !g2 ? -1 : cmp(g1.k, g2.k);
    if (c < 0) {
      unpaired = true;
      if (show.has('1')) for (const a of g1.g) out.add(render(a, null) + eol);
      g1 = await G1.group();
    } else if (c > 0) {
      unpaired = true;
      if (show.has('2')) for (const b of g2.g) out.add(render(null, b) + eol);
      g2 = await G2.group();
    } else {
      if (!only.size) for (const a of g1.g) for (const b of g2.g) out.add(render(a, b) + eol);
      g1 = await G1.group(); g2 = await G2.group();
    }
    if (out.n >= 65536) await out.flush();
  }
  await out.flush();
  if (!o.nocheck && (G1.disorder || G2.disorder) && (unpaired || o.check)) {
    await ctx.stderr(`join: ${G1.disorder ? pos[0] : pos[1]}: is not sorted\n`);
    await ctx.stderr('join: input is not in sorted order\n');
    return 1;
  }
  return 0;
}

async function _cuComm(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    one: { s: '1' }, two: { s: '2' }, three: { s: '3' }, od: { l: 'output-delimiter', arg: true },
    check: { l: 'check-order' }, nocheck: { l: 'nocheck-order' }, total: { l: 'total' }, z: { s: 'z', l: 'zero-terminated' },
  });
  if (err) return usageError(ctx, 'comm', err);
  if (pos.length !== 2) return usageError(ctx, 'comm', pos.length < 2 ? (pos.length ? `missing operand after '${pos[0]}'` : 'missing operand') : `extra operand '${pos[2]}'`);
  const d = o.od ?? '\t';
  const eol = o.z ? '\0' : '\n';
  const open = _cuLineReaders(ctx);
  let r1, r2;
  try { r1 = await open(pos[0]); r2 = await open(pos[1]); }
  catch (e) { await ctx.stderr(`comm: ${e.message}\n`); return 1; }
  const pre2 = o.one ? '' : d, pre3 = (o.one ? '' : d) + (o.two ? '' : d);
  const out = new TextOut(ctx);
  const n = [0, 0, 0];
  let a = await r1.readRecord(eol), b = await r2.readRecord(eol);
  let pa = null, pb = null, disorder = 0;
  while (a !== null || b !== null) {
    const c = a === null ? 1 : b === null ? -1 : (a < b ? -1 : a > b ? 1 : 0);
    if (c < 0) {
      n[0]++; if (!o.one) out.add(a + eol);
      if (pa !== null && pa > a && !disorder) disorder = 1;
      pa = a; a = await r1.readRecord(eol);
    } else if (c > 0) {
      n[1]++; if (!o.two) out.add(pre2 + b + eol);
      if (pb !== null && pb > b && !disorder) disorder = 2;
      pb = b; b = await r2.readRecord(eol);
    } else {
      n[2]++; if (!o.three) out.add(pre3 + a + eol);
      pa = a; pb = b;
      a = await r1.readRecord(eol); b = await r2.readRecord(eol);
    }
    if (out.n >= 65536) await out.flush();
  }
  if (o.total) out.add(`${n[0]}${d}${n[1]}${d}${n[2]}${d}total${eol}`);
  await out.flush();
  if (disorder && !o.nocheck) {
    await ctx.stderr(`comm: file ${disorder} is not in sorted order\ncomm: input is not in sorted order\n`);
    return 1;
  }
  return 0;
}

// ── tac / rev ──

async function _cuTac(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, { s: { s: 's', l: 'separator', arg: true }, b: { s: 'b', l: 'before' }, r: { s: 'r', l: 'regex' } });
  if (err) return usageError(ctx, 'tac', err);
  const sep = o.s ?? '\n';
  if (sep === '') return usageError(ctx, 'tac', 'separator cannot be empty');
  let rc = 0;
  for (const name of (pos.length ? pos : ['-'])) {
    let text;
    try { text = await readAllText(await openInput(name, ctx)); }
    catch (e) { await ctx.stderr(`tac: failed to open '${name}' for reading: ${e.message}\n`); rc = 1; continue; }
    // records keep their separator (after it, or before it with -b)
    const recs = [];
    if (o.r) {
      const re = new RegExp(posixRegExp(sep).source, 'g');
      let last = 0, m;
      while ((m = re.exec(text)) !== null) {
        if (m[0] === '') { re.lastIndex++; continue; }
        if (o.b) { if (m.index > last) recs.push(text.slice(last, m.index)); last = m.index; }
        else { recs.push(text.slice(last, m.index + m[0].length)); last = m.index + m[0].length; }
      }
      if (last < text.length) recs.push(text.slice(last));
    } else if (o.b) {
      // the separator begins the record it precedes
      let last = 0, k = text.indexOf(sep, 1);
      while (k >= 0) { recs.push(text.slice(last, k)); last = k; k = text.indexOf(sep, k + sep.length); }
      if (last < text.length) recs.push(text.slice(last));
    } else {
      let last = 0, k;
      while ((k = text.indexOf(sep, last)) >= 0) { recs.push(text.slice(last, k + sep.length)); last = k + sep.length; }
      if (last < text.length) recs.push(text.slice(last));
    }
    recs.reverse();
    const s = recs.join('');
    for (let i = 0; i < s.length; i += 1 << 20) await ctx.stdout(s.slice(i, i + (1 << 20)));
  }
  return rc;
}

async function _cuRev(argv, ctx) {
  const pos = argv.slice(1).filter((a) => a !== '--');
  let rc = 0;
  const out = new TextOut(ctx);
  for (const name of (pos.length ? pos : ['-'])) {
    let src;
    try { src = await openInput(name, ctx); } catch (e) { await ctx.stderr(`rev: cannot open ${name}: ${e.message}\n`); rc = 1; continue; }
    let carry = '';
    for await (const t of textChunks(src)) {
      const parts = (carry + t).split('\n');
      carry = parts.pop();
      for (const l of parts) out.add([...l].reverse().join('') + '\n');
      if (out.n >= 65536) await out.flush();
    }
    if (carry) out.add([...carry].reverse().join(''));
  }
  await out.flush();
  return rc;
}

// ── fold / expand / unexpand ──

async function _cuFold(argv, ctx) {
  const norm = argv.map((a, i) => (i > 0 && /^-\d+$/.test(a)) ? ['-w', a.slice(1)] : [a]).flat();
  const { o, pos, err } = parseOpts(norm, { w: { s: 'w', l: 'width', arg: true }, s: { s: 's', l: 'spaces' }, b: { s: 'b', l: 'bytes' } });
  if (err) return usageError(ctx, 'fold', err);
  const width = o.w != null ? +o.w : 80;
  if (!(width > 0)) return usageError(ctx, 'fold', `invalid number of columns: '${o.w}'`);
  const adv = (col, ch) => {
    if (o.b) return col + new TextEncoder().encode(ch).length;
    if (ch === '\t') return col + 8 - (col % 8);
    if (ch === '\b') return col > 0 ? col - 1 : 0;
    if (ch === '\r') return 0;
    return col + 1;
  };
  const foldLine = (line) => {
    let out = '', cur = '', col = 0;
    const chars = [...line];
    for (let k = 0; k < chars.length; k++) {
      const ch = chars[k];
      const next = adv(col, ch);
      if (next > width && cur !== '') {
        if (o.s) {
          const sp = Math.max(cur.lastIndexOf(' '), cur.lastIndexOf('\t'));
          if (sp >= 0) {
            out += cur.slice(0, sp + 1) + '\n';
            cur = cur.slice(sp + 1);
            col = 0;
            for (const c of cur) col = adv(col, c);
            k--; continue;
          }
        }
        out += cur + '\n';
        cur = ''; col = 0;
        k--; continue;
      }
      cur += ch; col = next;
    }
    return out + cur;
  };
  const out = new TextOut(ctx);
  let rc = 0;
  for (const name of (pos.length ? pos : ['-'])) {
    let src;
    try { src = await openInput(name, ctx); } catch (e) { await ctx.stderr(`fold: ${name}: ${e.message}\n`); rc = 1; continue; }
    let carry = '';
    for await (const t of textChunks(src)) {
      const parts = (carry + t).split('\n');
      carry = parts.pop();
      for (const l of parts) out.add(foldLine(l) + '\n');
      if (out.n >= 65536) await out.flush();
    }
    if (carry) out.add(foldLine(carry));
  }
  await out.flush();
  return rc;
}

function _cuTabStops(spec) {
  if (spec == null) return (col) => col + 8 - (col % 8);
  const list = String(spec).split(/[,\s]+/).filter(Boolean).map(Number);
  if (list.length === 1) { const n = list[0]; return (col) => col + n - (col % n); }
  return (col) => { const s = list.find((x) => x > col); return s === undefined ? col + 1 : s; };
}

async function _cuExpand(argv, ctx) {
  const norm = argv.map((a, i) => (i > 0 && /^-\d+(,\d+)*$/.test(a)) ? ['-t', a.slice(1)] : [a]).flat();
  const { o, pos, err } = parseOpts(norm, { t: { s: 't', l: 'tabs', arg: true }, i: { s: 'i', l: 'initial' } });
  if (err) return usageError(ctx, 'expand', err);
  const next = _cuTabStops(o.t);
  const out = new TextOut(ctx);
  let rc = 0;
  const onLine = (l) => {
    let s = '', col = 0, lead = true;
    for (const ch of l) {
      if (ch === '\t' && (lead || !o.i)) { const n = next(col); s += ' '.repeat(n - col); col = n; continue; }
      if (ch !== ' ' && ch !== '\t') lead = false;
      s += ch; col = ch === '\b' ? Math.max(0, col - 1) : col + 1;
    }
    return s;
  };
  for (const name of (pos.length ? pos : ['-'])) {
    let src;
    try { src = await openInput(name, ctx); } catch (e) { await ctx.stderr(`expand: ${name}: ${e.message}\n`); rc = 1; continue; }
    let carry = '';
    for await (const t of textChunks(src)) {
      const parts = (carry + t).split('\n');
      carry = parts.pop();
      for (const l of parts) out.add(onLine(l) + '\n');
      if (out.n >= 65536) await out.flush();
    }
    if (carry) out.add(onLine(carry));
  }
  await out.flush();
  return rc;
}

async function _cuUnexpand(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, { t: { s: 't', l: 'tabs', arg: true }, a: { s: 'a', l: 'all' }, first: { l: 'first-only' } });
  if (err) return usageError(ctx, 'unexpand', err);
  const all = (o.a || o.t != null) && !o.first;
  const n = o.t != null ? +String(o.t).split(/[,\s]/)[0] : 8;
  const onLine = (l) => {
    // columns of each char, then rewrite runs of blanks that reach a tab stop
    let s = '', col = 0, pend = '', pendStart = 0, lead = true;
    const flushPend = (toCol) => {
      if (!pend) return;
      if (lead || all) {
        let c = pendStart, r = '';
        while (c < toCol) {
          const stop = c + n - (c % n);
          if (stop <= toCol && (stop - c > 1 || pend.includes('\t'))) { r += '\t'; c = stop; }
          else { r += ' '.repeat(toCol - c); c = toCol; }
        }
        s += r;
      } else s += pend;
      pend = '';
    };
    for (const ch of l) {
      if (ch === ' ' || ch === '\t') {
        if (!pend) pendStart = col;
        pend += ch;
        col = ch === '\t' ? col + n - (col % n) : col + 1;
        if (ch === ' ' && col % n === 0) flushPend(col);
        continue;
      }
      flushPend(col);
      lead = false;
      s += ch; col++;
    }
    if (pend) s += pend;
    return s;
  };
  const out = new TextOut(ctx);
  let rc = 0;
  for (const name of (pos.length ? pos : ['-'])) {
    let src;
    try { src = await openInput(name, ctx); } catch (e) { await ctx.stderr(`unexpand: ${name}: ${e.message}\n`); rc = 1; continue; }
    let carry = '';
    for await (const t of textChunks(src)) {
      const parts = (carry + t).split('\n');
      carry = parts.pop();
      for (const l of parts) out.add(onLine(l) + '\n');
    }
    if (carry) out.add(onLine(carry));
  }
  await out.flush();
  return rc;
}

// ── split ──

function _cuSuffix(i, len, fixed, alphabet) {
  const base = alphabet.length;
  let width = len, prefix = '';
  if (!fixed) {
    // GNU widening: aa…yz, then zaaa…zyzz, then zzaaaa…
    let cap = (base - 1) * base ** (width - 1);
    while (i >= cap) { i -= cap; prefix += alphabet[base - 1]; width++; cap = (base - 1) * base ** (width - 1); }
  } else if (i >= base ** width) return null;
  let s = '';
  for (let k = 0; k < width; k++) { s = alphabet[i % base] + s; i = Math.floor(i / base); }
  return prefix + s;
}

async function _cuSplit(argv, ctx) {
  const norm = argv.map((a, i) => (i > 0 && /^-\d+$/.test(a)) ? ['-l', a.slice(1)] : [a]).flat();
  const { o, pos, err } = parseOpts(norm, {
    l: { s: 'l', l: 'lines', arg: true }, b: { s: 'b', l: 'bytes', arg: true }, C: { s: 'C', l: 'line-bytes', arg: true },
    n: { s: 'n', l: 'number', arg: true }, a: { s: 'a', l: 'suffix-length', arg: true },
    d: { s: 'd' }, numeric: { l: 'numeric-suffixes', arg: true, optArg: '0' }, x: { s: 'x' }, hex: { l: 'hex-suffixes', arg: true, optArg: '0' },
    add: { l: 'additional-suffix', arg: true }, verbose: { l: 'verbose' }, e: { s: 'e', l: 'elide-empty-files' },
  });
  if (err) return usageError(ctx, 'split', err);
  const input = pos[0] ?? '-';
  const prefix = pos[1] ?? 'x';
  const numeric = o.d || o.numeric != null, hex = o.x || o.hex != null;
  const alphabet = hex ? '0123456789abcdef' : numeric ? '0123456789' : 'abcdefghijklmnopqrstuvwxyz';
  const start = +(o.numeric ?? o.hex ?? 0) || 0;
  const len = o.a != null ? +o.a : 2;
  const fixed = o.a != null || start > 0;
  let fileNo = start;
  const nextName = async () => {
    const suf = _cuSuffix(fileNo++, len, fixed, alphabet);
    if (suf === null) throw new Error('output file suffixes exhausted');
    const name = prefix + suf + (o.add ?? '');
    if (o.verbose) await ctx.stdout(`creating file '${name}'\n`);
    return openFileSink(ctx.vfs, resolvePathIn(ctx, name));
  };
  let src;
  try { src = await openInput(input, ctx); } catch (e) { await ctx.stderr(`split: cannot open '${input}' for reading: ${e.message}\n`); return 1; }
  try {
    if (o.n != null) {
      const N = +o.n;
      const all = await readAllBytes(src);
      const per = Math.floor(all.length / N);
      for (let k = 0; k < N; k++) {
        const from = k * per, to = k === N - 1 ? all.length : from + per;
        if (o.e && to === from) continue;
        const s = await nextName(); await s.write(all.subarray(from, to)); await s.close();
      }
      return 0;
    }
    let sink = null, left = 0;
    const byBytes = o.b != null;
    const limit = byBytes ? parseSize(o.b) : (o.l != null ? +o.l : 1000);
    if (!(limit > 0)) return usageError(ctx, 'split', `invalid number of ${byBytes ? 'bytes' : 'lines'}: '${o.b ?? o.l}'`);
    for await (const b of src) {
      let off = 0;
      while (off < b.length) {
        if (!sink) { sink = await nextName(); left = limit; }
        if (byBytes) {
          const take = Math.min(left, b.length - off);
          await sink.write(b.subarray(off, off + take));
          off += take; left -= take;
        } else {
          let k = off;
          while (k < b.length && left > 0) { const j = b.indexOf(10, k); if (j < 0) { k = b.length; break; } k = j + 1; left--; }
          await sink.write(b.subarray(off, k));
          off = k;
        }
        if (left === 0) { await sink.close(); sink = null; }
      }
    }
    if (sink) await sink.close();
  } catch (e) { await ctx.stderr(`split: ${e.message}\n`); return 1; }
  return 0;
}

// ── shuf ──

function _cuRandInt(n) {
  const a = new Uint32Array(1);
  const limit = Math.floor(0x100000000 / n) * n;
  do crypto.getRandomValues(a); while (a[0] >= limit);
  return a[0] % n;
}

async function _cuShuf(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    e: { s: 'e', l: 'echo' }, i: { s: 'i', l: 'input-range', arg: true }, n: { s: 'n', l: 'head-count', arg: true },
    o: { s: 'o', l: 'output', arg: true }, r: { s: 'r', l: 'repeat' }, z: { s: 'z', l: 'zero-terminated' }, rs: { l: 'random-source', arg: true },
  });
  if (err) return usageError(ctx, 'shuf', err);
  const eol = o.z ? '\0' : '\n';
  let lines;
  if (o.e) lines = pos;
  else if (o.i != null) {
    const m = /^(\d+)-(\d+)$/.exec(o.i);
    if (!m || +m[2] < +m[1] - 1) return usageError(ctx, 'shuf', `invalid input range: '${o.i}'`);
    lines = { lo: +m[1], n: +m[2] - +m[1] + 1 };
  } else {
    try {
      const text = await readAllText(await openInput(pos[0] ?? '-', ctx));
      lines = text === '' ? [] : (text.endsWith(eol) ? text.slice(0, -1) : text).split(eol);
    } catch (e) { await ctx.stderr(`shuf: ${pos[0]}: ${e.message}\n`); return 1; }
  }
  const count = Array.isArray(lines) ? lines.length : lines.n;
  const at = (k) => Array.isArray(lines) ? lines[k] : String(lines.lo + k);
  const limit = o.n != null ? +o.n : (o.r ? Infinity : count);
  let write = (s) => ctx.stdout(s), sink = null;
  if (o.o) { sink = await openFileSink(ctx.vfs, resolvePathIn(ctx, o.o)); write = (s) => sink.write(s); }
  const out = [];
  let n = 0;
  try {
    if (o.r) {
      if (!count) { if (limit) { await ctx.stderr('shuf: no lines to repeat\n'); return 1; } return 0; }
      for (let k = 0; k < limit; k++) {
        out.push(at(_cuRandInt(count)) + eol);
        if (out.length >= 4096) { await write(out.join('')); out.length = 0; await checkpoint(ctx.signal); }
      }
    } else {
      // a partial Fisher–Yates over indices: the first `limit` picks
      const idx = Array.from({ length: count }, (_, k) => k);
      const take = Math.min(limit, count);
      for (let k = 0; k < take; k++) {
        const j = k + _cuRandInt(count - k);
        [idx[k], idx[j]] = [idx[j], idx[k]];
        out.push(at(idx[k]) + eol);
        if (out.length >= 4096) { await write(out.join('')); out.length = 0; }
      }
    }
    if (out.length) await write(out.join(''));
  } catch (e) { if (!(e && e._pipeClosed)) throw e; }
  finally { if (sink) await sink.close(); }
  return 0;
}

// ── od ──

const _OD_NAMES = ['nul', 'soh', 'stx', 'etx', 'eot', 'enq', 'ack', 'bel', 'bs', 'ht', 'nl', 'vt', 'ff', 'cr', 'so', 'si',
  'dle', 'dc1', 'dc2', 'dc3', 'dc4', 'nak', 'syn', 'etb', 'can', 'em', 'sub', 'esc', 'fs', 'gs', 'rs', 'us', 'sp'];

function _odType(spec) {
  // → [{ kind, size, z }]
  const out = [];
  let i = 0;
  while (i < spec.length) {
    const k = spec[i++];
    if (k === 'a' || k === 'c') { const z = spec[i] === 'z'; if (z) i++; out.push({ kind: k, size: 1, z }); continue; }
    if (!'doux f'.includes(k)) throw new Error(`invalid type string '${spec}'`);
    let size = k === 'f' ? 4 : 4;
    const m = /^(\d+|[CSILFDL])/.exec(spec.slice(i));
    if (m) {
      const named = { C: 1, S: 2, I: 4, L: 8, F: 4, D: 8 };
      size = /\d/.test(m[1]) ? +m[1] : named[m[1]];
      i += m[1].length;
    }
    if (k === 'f' ? ![4, 8].includes(size) : ![1, 2, 4, 8].includes(size)) throw new Error(`invalid type string '${spec}'`);
    const z = spec[i] === 'z'; if (z) i++;
    out.push({ kind: k, size, z });
  }
  return out;
}

function _odWidth(t) {
  if (t.kind === 'a' || t.kind === 'c') return 3;
  const bits = t.size * 8;
  if (t.kind === 'o') return Math.ceil(bits / 3);
  if (t.kind === 'x') return t.size * 2;
  if (t.kind === 'u') return String(2n ** BigInt(bits) - 1n).length;
  if (t.kind === 'd') return String(-(2n ** BigInt(bits - 1))).length;
  if (t.kind === 'f') return t.size === 4 ? 15 : 24;   // the longest shortest-form: -1.17549435e-38
}

// GNU od prints the shortest decimal that reads back as the same float, in printf %g form
function _odFloat(v, size) {
  if (Number.isNaN(v)) return 'nan';
  if (!Number.isFinite(v)) return v > 0 ? 'inf' : '-inf';
  if (v === 0) return Object.is(v, -0) ? '-0' : '0';
  const same = size === 4 ? (x) => Math.fround(x) === v : (x) => x === v;
  let p = 1;
  while (p < 17 && !same(Number(v.toPrecision(p)))) p++;
  const [mant, e] = v.toExponential(p - 1).split('e');
  const exp = Number(e);
  if (exp < -4 || exp >= p) {
    const m = mant.includes('.') ? mant.replace(/0+$/, '').replace(/\.$/, '') : mant;
    return m + 'e' + (exp < 0 ? '-' : '+') + String(Math.abs(exp)).padStart(2, '0');
  }
  let f = v.toFixed(Math.max(0, p - 1 - exp));
  if (f.includes('.')) f = f.replace(/0+$/, '').replace(/\.$/, '');
  return f;
}

function _odField(t, bytes, off) {
  if (t.kind === 'a') {
    const b = bytes[off] & 0x7f;
    return b < 33 ? _OD_NAMES[b] : b === 127 ? 'del' : String.fromCharCode(b);
  }
  if (t.kind === 'c') {
    const b = bytes[off];
    const esc = { 0: '\\0', 7: '\\a', 8: '\\b', 9: '\\t', 10: '\\n', 11: '\\v', 12: '\\f', 13: '\\r' };
    if (esc[b]) return esc[b];
    if (b >= 32 && b < 127) return String.fromCharCode(b);
    return b.toString(8).padStart(3, '0');
  }
  const dv = new DataView(bytes.buffer, bytes.byteOffset + off, t.size);
  if (t.kind === 'f') {
    const v = t.size === 4 ? dv.getFloat32(0, true) : dv.getFloat64(0, true);
    return _odFloat(v, t.size);
  }
  let v;
  if (t.size === 8) v = (t.kind === 'd') ? dv.getBigInt64(0, true) : dv.getBigUint64(0, true);
  else if (t.size === 4) v = t.kind === 'd' ? dv.getInt32(0, true) : dv.getUint32(0, true);
  else if (t.size === 2) v = t.kind === 'd' ? dv.getInt16(0, true) : dv.getUint16(0, true);
  else v = t.kind === 'd' ? dv.getInt8(0) : dv.getUint8(0);
  if (t.kind === 'o') return v.toString(8).padStart(_odWidth(t), '0');
  if (t.kind === 'x') return v.toString(16).padStart(_odWidth(t), '0');
  return v.toString();
}

async function _cuOd(argv, ctx) {
  const norm = [];
  for (let k = 0; k < argv.length; k++) {
    const a = argv[k];
    // -w without a value means 32
    if (a === '-w' || a === '--width') { norm.push('--width=32'); continue; }
    norm.push(a);
  }
  const { o, pos, err } = parseOpts(norm, {
    A: { s: 'A', l: 'address-radix', arg: true }, t: { s: 't', l: 'format', arg: true, multi: true },
    N: { s: 'N', l: 'read-bytes', arg: true }, j: { s: 'j', l: 'skip-bytes', arg: true }, v: { s: 'v', l: 'output-duplicates' },
    w: { s: 'w', l: 'width', arg: true }, endian: { l: 'endian', arg: true },
    a: { s: 'a' }, b: { s: 'b' }, c: { s: 'c' }, d: { s: 'd' }, f: { s: 'f' }, i: { s: 'i' }, l: { s: 'l' },
    oo: { s: 'o' }, s: { s: 's' }, x: { s: 'x' }, h: { s: 'h' },
  });
  if (err) return usageError(ctx, 'od', err);
  let types = [];
  try {
    for (const [flag, t] of [['a', 'a'], ['b', 'o1'], ['c', 'c'], ['d', 'u2'], ['f', 'f4'], ['i', 'd4'], ['l', 'd8'], ['oo', 'o2'], ['s', 'd2'], ['x', 'x2'], ['h', 'x2']]) if (o[flag]) types.push(..._odType(t));
    for (const t of o.t) types.push(..._odType(t));
  } catch (e) { await ctx.stderr(`od: ${e.message}\n`); return 1; }
  if (!types.length) types = _odType('o2');
  const radix = o.A ?? 'o';
  if (!'odxn'.includes(radix) || radix.length !== 1) { await ctx.stderr(`od: invalid output address radix '${radix}'; it must be one character from [doxn]\n`); return 1; }
  const width = o.w != null ? +o.w : 16;
  const skip = o.j != null ? parseSize(o.j) : 0;
  const limit = o.N != null ? parseSize(o.N) : Infinity;
  const addr = (n) => radix === 'n' ? '' : radix === 'o' ? n.toString(8).padStart(7, '0') : radix === 'd' ? String(n).padStart(7, '0') : n.toString(16).padStart(6, '0');
  // Fields line up across types the way GNU od does it: every type's line is padded to
  // the widest type's line, the extra spread over its fields (od.c: pad * (i-1) / fields).
  const lineW = (t) => (width / t.size) * (_odWidth(t) + 1);
  const maxW = Math.max(...types.map(lineW));
  const out = new TextOut(ctx);
  let offset = skip, prev = null, starred = false;
  const emitLine = (bytes) => {
    const key = Array.from(bytes).join(',');
    if (!o.v && prev === key && bytes.length === width) {
      if (!starred) { out.add('*\n'); starred = true; }
      return;
    }
    starred = false; prev = key;
    types.forEach((t, ti) => {
      let s = ti === 0 ? addr(offset) : ' '.repeat(addr(0).length);
      const fieldW = _odWidth(t) + 1;
      const fields = width / t.size;
      const shown = Math.ceil(bytes.length / t.size);
      const pad = maxW - lineW(t);
      const padded = bytes.length % t.size ? concatBytes([bytes, new Uint8Array(t.size - (bytes.length % t.size))]) : bytes;
      let padLeft = pad;
      for (let f = 0, i = fields; f < shown; f++, i--) {
        const nextPad = Math.floor(pad * (i - 1) / fields);
        s += _odField(t, padded, f * t.size).padStart(padLeft - nextPad + fieldW);
        padLeft = nextPad;
      }
      if (t.z) {
        s += ' '.repeat((fields - shown) * fieldW) + '  >' + Array.from(bytes, (c) => (c >= 32 && c < 127 ? String.fromCharCode(c) : '.')).join('') + '<';
      }
      out.add(s + '\n');
    });
  };
  // input: the operands as one stream, after skipping
  let toSkip = skip, left = limit, pending = new Uint8Array(0);
  const names = pos.length ? pos : ['-'];
  try {
    outer: for (const name of names) {
      for await (let b of await openInput(name, ctx)) {
        if (toSkip) { if (b.length <= toSkip) { toSkip -= b.length; continue; } b = b.subarray(toSkip); toSkip = 0; }
        if (left !== Infinity) { if (b.length > left) b = b.subarray(0, left); left -= b.length; }
        let buf = pending.length ? concatBytes([pending, b]) : b;
        let k = 0;
        for (; k + width <= buf.length; k += width) { emitLine(buf.subarray(k, k + width)); offset += width; }
        pending = buf.slice(k);
        if (out.n >= 65536) await out.flush();
        if (left === 0) break outer;
      }
    }
  } catch (e) { await out.flush(); await ctx.stderr(`od: ${e.message}\n`); return 1; }
  if (pending.length) { emitLine(pending); offset += pending.length; }
  if (radix !== 'n') out.add(addr(offset) + '\n');
  await out.flush();
  return 0;
}

// ── cmp ──

async function _cuCmp(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    b: { s: 'b', l: 'print-bytes' }, i: { s: 'i', l: 'ignore-initial', arg: true }, l: { s: 'l', l: 'verbose' },
    n: { s: 'n', l: 'bytes', arg: true }, s: { s: 's', l: ['quiet', 'silent'] },
  });
  if (err) return usageError(ctx, 'cmp', err, 2);
  if (!pos.length) return usageError(ctx, 'cmp', 'missing operand', 2);
  const [n1, n2 = '-'] = pos;
  const [sk1, sk2] = String(o.i ?? '0').split(':').map((x, k, a) => parseSize(x ?? a[0]));
  const skip2 = sk2 ?? sk1;
  const limit = o.n != null ? parseSize(o.n) : Infinity;
  let a, b;
  try { a = await openInput(n1, ctx); b = await openInput(n2, ctx); }
  catch (e) { await ctx.stderr(`cmp: ${e.message}\n`); return 2; }
  // two byte streams, consumed in step
  const stepper = (it, skip) => {
    const iter = it[Symbol.asyncIterator]();
    let buf = new Uint8Array(0), pos = 0, done = false, toSkip = skip;
    return async () => {
      for (;;) {
        if (pos < buf.length) return buf[pos++];
        if (done) return -1;
        const r = await iter.next();
        if (r.done) { done = true; return -1; }
        buf = r.value; pos = 0;
        if (toSkip) { const s = Math.min(toSkip, buf.length); pos = s; toSkip -= s; }
      }
    };
  };
  const ra = stepper(a, sk1), rb = stepper(b, skip2);
  let byte = 0, line = 1, differ = false;
  const lines = [];
  for (;;) {
    if (byte >= limit) break;
    const x = await ra(), y = await rb();
    if (x < 0 || y < 0) {
      if (x < 0 && y < 0) break;
      if (!o.s) {
        if (lines.length) await ctx.stdout(lines.join(''));
        const which = x < 0 ? n1 : n2;
        await ctx.stderr(byte === 0 ? `cmp: EOF on ${which} which is empty\n` : `cmp: EOF on ${which} after byte ${byte}${o.l ? '' : `, line ${line - (x < 0 ? 0 : 0)}`}\n`);
      }
      return 1;
    }
    byte++;
    if (x !== y) {
      differ = true;
      if (o.s) return 1;
      if (o.l) { lines.push(`${String(byte).padStart(String(byte).length)} ${x.toString(8).padStart(3)} ${y.toString(8).padStart(3)}\n`); if (lines.length > 4096) { await ctx.stdout(lines.join('')); lines.length = 0; } }
      else {
        const show = (c) => `${c.toString(8).padStart(3)} ${c >= 32 && c < 127 ? String.fromCharCode(c) : c < 32 ? '^' + String.fromCharCode(c + 64) : c === 127 ? '^?' : 'M-' + String.fromCharCode(c - 128)}`;
        await ctx.stdout(`${n1} ${n2} differ: byte ${byte}, line ${line}${o.b ? ` is ${show(x)} ${show(y)}` : ''}\n`);
        return 1;
      }
    }
    if (x === 10) line++;
  }
  if (lines.length) await ctx.stdout(lines.join(''));
  return differ ? 1 : 0;
}

// ── expr ──

async function _cuExpr(argv, ctx) {
  const t = argv.slice(1);
  let i = 0;
  const err = (m) => { throw Object.assign(new Error(m), { exprSyntax: true }); };
  const isInt = (v) => /^[+-]?\d+$/.test(String(v));
  const num = (v) => { if (!isInt(v)) err('non-integer argument'); return BigInt(v); };
  const truthy = (v) => !(v === '' || (isInt(v) && BigInt(v) === 0n));
  const cmpv = (a, b) => (isInt(a) && isInt(b)) ? (BigInt(a) < BigInt(b) ? -1 : BigInt(a) > BigInt(b) ? 1 : 0) : (a < b ? -1 : a > b ? 1 : 0);
  const primary = () => {
    const tok = t[i];
    if (tok === undefined) err('syntax error: missing argument after ‘' + (t[i - 1] ?? '') + '’');
    if (tok === '(') { i++; const v = orE(); if (t[i] !== ')') err('syntax error: expecting \')\''); i++; return v; }
    if (tok === '+') { i++; return t[i++] ?? err('syntax error'); }
    if (tok === 'length') { i++; return String([...primary()].length); }
    if (tok === 'substr') { i++; const s = primary(), p = Number(num(primary())), l = Number(num(primary())); return p < 1 || l < 1 ? '' : [...s].slice(p - 1, p - 1 + l).join(''); }
    if (tok === 'index') { i++; const s = primary(), cs = primary(); const k = [...s].findIndex((c) => cs.includes(c)); return String(k + 1); }
    if (tok === 'match') { i++; const s = primary(), re = primary(); return match(s, re); }
    i++;
    return tok;
  };
  const match = (s, re) => {
    const r = posixRegExp(re);
    const m = new RegExp('^(?:' + r.source + ')').exec(s);
    if (/\\\(/.test(re)) return m ? (m[1] ?? '') : '';
    return String(m ? m[0].length : 0);
  };
  const colon = () => { let v = primary(); while (t[i] === ':') { i++; v = match(v, primary()); } return v; };
  const mul = () => {
    let v = colon();
    while (t[i] === '*' || t[i] === '/' || t[i] === '%') {
      const op = t[i++]; const r = colon();
      const a = num(v), b = num(r);
      if (op !== '*' && b === 0n) err('division by zero');
      v = String(op === '*' ? a * b : op === '/' ? a / b : a % b);
    }
    return v;
  };
  const add = () => { let v = mul(); while (t[i] === '+' || t[i] === '-') { const op = t[i++]; const r = mul(); v = String(op === '+' ? num(v) + num(r) : num(v) - num(r)); } return v; };
  const rel = () => {
    let v = add();
    while (['<', '<=', '=', '==', '!=', '>=', '>'].includes(t[i])) {
      const op = t[i++]; const c = cmpv(v, add());
      v = (op === '<' ? c < 0 : op === '<=' ? c <= 0 : op === '=' || op === '==' ? c === 0 : op === '!=' ? c !== 0 : op === '>=' ? c >= 0 : c > 0) ? '1' : '0';
    }
    return v;
  };
  const andE = () => { let v = rel(); while (t[i] === '&') { i++; const r = rel(); v = truthy(v) && truthy(r) ? v : '0'; } return v; };
  const orE = () => { let v = andE(); while (t[i] === '|') { i++; const r = andE(); v = truthy(v) ? v : (truthy(r) ? r : '0'); } return v; };
  try {
    if (!t.length) return usageError(ctx, 'expr', 'missing operand', 2);
    const v = orE();
    if (i < t.length) err(`syntax error: unexpected argument ‘${t[i]}’`);
    await ctx.stdout(v + '\n');
    return truthy(v) ? 0 : 1;
  } catch (e) {
    await ctx.stderr(`expr: ${e.message}\n`);
    return e.exprSyntax && /division/.test(e.message) ? 2 : (e.exprSyntax ? 2 : 3);
  }
}

// ── yes ──

async function _cuYes(argv, ctx) {
  const word = (argv.length > 1 ? argv.slice(1).filter((a, k) => !(k === 0 && a === '--')).join(' ') : 'y') + '\n';
  const block = word.repeat(Math.max(1, Math.floor(16384 / word.length)));
  try {
    // A terminal never closes the pipe: Ctrl+C (or timeout) stops it, at the checkpoint.
    for (;;) {
      await ctx.stdout(block);
      await checkpoint(ctx.signal);
    }
  } catch (e) { if (e && e._pipeClosed) return 0; throw e; }
}

// ── printenv / whoami / uname / nproc ──

async function _cuPrintenv(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, { z: { s: '0', l: 'null' } });
  if (err) return usageError(ctx, 'printenv', err, 2);
  const end = o.z ? '\0' : '\n';
  if (!pos.length) {
    await ctx.stdout([...ctx.env].map(([k, v]) => `${k}=${v}${end}`).join(''));
    return 0;
  }
  let rc = 0, s = '';
  for (const k of pos) { if (ctx.env.has(k)) s += ctx.env.get(k) + end; else rc = 1; }
  await ctx.stdout(s);
  return rc;
}

async function _cuWhoami(argv, ctx) {
  await ctx.stdout((ctx.env.get('USER') || ctx.env.get('LOGNAME') || 'user') + '\n');
  return 0;
}

async function _cuUname(argv, ctx) {
  const { o, err } = parseOpts(argv, {
    a: { s: 'a', l: 'all' }, s: { s: 's', l: 'kernel-name' }, n: { s: 'n', l: 'nodename' }, r: { s: 'r', l: 'kernel-release' },
    v: { s: 'v', l: 'kernel-version' }, m: { s: 'm', l: 'machine' }, p: { s: 'p', l: 'processor' }, i: { s: 'i', l: 'hardware-platform' },
    o: { s: 'o', l: 'operating-system' },
  });
  if (err) return usageError(ctx, 'uname', err);
  const nav = typeof navigator !== 'undefined' ? navigator : null;
  const isNode = typeof process !== 'undefined' && process.versions && process.versions.node;
  const info = {
    s: 'geas',
    n: ctx.env.get('HOSTNAME') || 'localhost',
    r: ctx.env.get('GEAS_VERSION') || '0',
    v: nav && nav.userAgent ? nav.userAgent : (isNode ? `node ${process.versions.node}` : 'js'),
    m: 'js',
    p: 'unknown', i: 'unknown',
    o: 'GCU',
  };
  const all = o.a;
  const pick = ['s', 'n', 'r', 'v', 'm', 'p', 'i', 'o'].filter((k) => all ? !(k === 'p' || k === 'i') || info[k] !== 'unknown' : o[k]);
  await ctx.stdout((pick.length ? pick : ['s']).map((k) => info[k]).join(' ') + '\n');
  return 0;
}

async function _cuNproc(argv, ctx) {
  const { o, err } = parseOpts(argv, { all: { l: 'all' }, ignore: { l: 'ignore', arg: true } });
  if (err) return usageError(ctx, 'nproc', err);
  let n = (typeof navigator !== 'undefined' && navigator.hardwareConcurrency) || 1;
  if (o.ignore) n = Math.max(1, n - +o.ignore);
  await ctx.stdout(n + '\n');
  return 0;
}

// ── timeout ──

function _cuDuration(s) {
  const m = /^(\d+(?:\.\d+)?|\.\d+)([smhd]?)$/.exec(s);
  if (!m) return null;
  return parseFloat(m[1]) * ({ '': 1, s: 1, m: 60, h: 3600, d: 86400 }[m[2]]) * 1000;
}

async function _cuTimeout(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    s: { s: 's', l: 'signal', arg: true }, k: { s: 'k', l: 'kill-after', arg: true },
    preserve: { l: 'preserve-status' }, fg: { l: 'foreground' }, v: { s: 'v', l: 'verbose' },
  }, { stopAtOperand: true });
  if (err) return usageError(ctx, 'timeout', err, 125);
  if (pos.length < 2) return usageError(ctx, 'timeout', pos.length ? `missing operand after '${pos[0]}'` : 'missing operand', 125);
  const ms = _cuDuration(pos[0]);
  if (ms === null) { await ctx.stderr(`timeout: invalid time interval '${pos[0]}'\n`); return 125; }
  const call = pos.slice(1);
  const name = call[0];
  // The command runs under a signal of its own that also follows the caller's, so Ctrl+C
  // reaches it. After the deadline it stops at its next checkpoint (an output, an input,
  // a sleep, a loop turn); one doing none of those is left running, silenced.
  const ac = childSignal(ctx.signal);
  const dead = () => { throw { _pipeClosed: true }; };
  const guard = (fn) => (v) => (ac.signal.aborted ? dead() : fn(v));
  const child = { ...ctx, signal: ac.signal, stdout: guard(ctx.stdout), stderr: guard(ctx.stderr), _redirectFlush: null };
  let timer;
  const expired = new Promise((r) => { timer = setTimeout(() => { ac.abort(); r('timeout'); }, ms); });
  const run = (async () => {
    try {
      if (ctx.builtins.has(name)) return await ctx.builtins.get(name)(call, child);
      if (ctx.functions && ctx.functions.has(name)) { await ctx.stderr(`timeout: failed to run command '${name}': it is a shell function\n`); return 126; }
      return await ctx.onCommand(name, call, child);
    } catch (e) {
      if (ctx.signal && ctx.signal.aborted) throw interruptError(ctx.signal);   // Ctrl+C: not ours to absorb
      if (ac.signal.aborted && e && (e._pipeClosed || e._interrupt)) return 124;
      throw e;
    }
  })();
  let r;
  try { r = await Promise.race([run, expired]); }
  finally { clearTimeout(timer); }
  if (r === 'timeout') {
    if (o.v) await ctx.stderr(`timeout: sending signal ${o.s ?? 'TERM'} to command '${name}'\n`);
    run.catch(() => {});
    return o.preserve ? 143 : 124;
  }
  return typeof r === 'number' ? r : 0;
}

export function coreutilsBuiltins() {
  return {
    basename: _cuBasename, dirname: _cuDirname, realpath: _cuRealpath, readlink: _cuReadlink,
    rmdir: _cuRmdir, unlink: _cuUnlink, mktemp: _cuMktemp, truncate: _cuTruncate,
    nl: _cuNl, paste: _cuPaste, join: _cuJoin, comm: _cuComm, tac: _cuTac, rev: _cuRev,
    fold: _cuFold, expand: _cuExpand, unexpand: _cuUnexpand, split: _cuSplit, shuf: _cuShuf,
    od: _cuOd, cmp: _cuCmp, expr: _cuExpr, yes: _cuYes,
    printenv: _cuPrintenv, whoami: _cuWhoami, uname: _cuUname, nproc: _cuNproc, timeout: _cuTimeout,
  };
}
