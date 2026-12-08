// stream.js — what flows through geas: bytes.
//
// A pipe carries chunks. A chunk is a Uint8Array (bytes), a string (UTF-8 text, the
// common case for commands that print text), or a Typed value (from-csv and friends).
// A command that reads its input never sees that mix: it asks for bytes
// (`inputChunks`), text (`textChunks`) or lines (`lineBatches`), and the helpers here
// convert. Files are read the same way, a chunk at a time, so `grep x big.log` never
// holds big.log in memory:
//
//   - a backend that streams (`createReadStream`: disk folders, OPFS, Node, fetch) streams;
//   - one that can seek (`readRange`: the bus proxy, IndexedDB…) is read 1 MiB at a time;
//   - the rest (the in-memory backends) are read once — their bytes are resident anyway.
//
// Text is decoded as UTF-8 with replacement (never throws); a multi-byte character split
// across two chunks decodes correctly because the decoder is streaming.
//
// Only the terminal turns bytes into text, at the very end (`stdioTextSink`), and so
// does $(…). A redirect to a file writes the bytes as they are.

import { isTyped } from './typed.js';

export const STREAM_CHUNK = 1 << 20;

const _gsEnc = new TextEncoder();

export function bytesOf(v) {
  if (v instanceof Uint8Array) return v;
  if (typeof v === 'string') return _gsEnc.encode(v);
  if (v instanceof ArrayBuffer) return new Uint8Array(v);
  if (ArrayBuffer.isView(v)) return new Uint8Array(v.buffer, v.byteOffset, v.byteLength);
  return _gsEnc.encode(v == null ? '' : String(v));
}

export function concatBytes(list) {
  if (list.length === 1) return list[0];
  let n = 0;
  for (const b of list) n += b.length;
  const out = new Uint8Array(n);
  let o = 0;
  for (const b of list) { out.set(b, o); o += b.length; }
  return out;
}

// A streaming UTF-8 decoder: push(bytes) → the text that is complete so far; end() → the
// rest (a dangling partial character becomes U+FFFD).
export function utf8Stream() {
  const dec = new TextDecoder('utf-8', { fatal: false, ignoreBOM: true });
  return {
    push(b) { return dec.decode(b, { stream: true }); },
    end() { return dec.decode(); },
  };
}

// Wrap a text sink (the terminal, a test's buffer) so it accepts bytes too: bytes are
// decoded with a decoder that lives as long as the sink, so a character split over two
// writes still prints whole. A string arriving after bytes first flushes the decoder.
export function stdioTextSink(fn) {
  if (typeof fn !== 'function' || fn._gsTextSink) return fn;
  let dec = null;
  const sink = (v) => {
    if (v instanceof Uint8Array) {
      if (!dec) dec = utf8Stream();
      const t = dec.push(v);
      return t ? fn(t) : undefined;
    }
    if (dec) {
      const rest = dec.end();
      dec = null;
      if (rest) {
        const r = fn(rest);
        if (r && typeof r.then === 'function') return r.then(() => fn(v));
      }
    }
    return fn(v);
  };
  sink._gsTextSink = true;
  return sink;
}

// ── interrupts ──
//
// Ctrl+C aborts the foreground command's AbortSignal (ctx.signal). Nothing can stop
// JavaScript from the outside, so the shell stops itself, at checkpoints: every node it
// executes, every chunk a command reads, every write to a sink. A checkpoint that finds
// the signal aborted throws the interrupt — { _interrupt, exitCode: 130 } (128 + SIGINT),
// which unwinds the command like `exit` does and ends the whole command line.
//
// A checkpoint also lets the event loop run now and then. A command that only awaits
// promises (`while true; do :; done`, `seq 1 100000000`) never gives the host's
// keypress — or, in a worker, the interrupt message — a turn; yielding to the
// macrotask queue every few tens of milliseconds does. A builtin busy in pure
// computation, which never reaches a checkpoint, can't be stopped this way: the host
// kills its worker instead (the client's kill()).

// The signals geas delivers, and the status a command line they end has (128 + number).
// They all work the same way — the target's AbortSignal is aborted with the name as its
// reason; a checkpoint ends the command line — so they differ only in that status. (A
// task stuck in pure computation can't be stopped by any of them: only killing the
// worker it runs in does.)
export const SIGNALS = { HUP: 1, INT: 2, QUIT: 3, KILL: 9, TERM: 15 };

export function signalName(spec) {
  if (spec == null) return null;
  const s = String(spec).toUpperCase().replace(/^SIG/, '');
  if (Object.prototype.hasOwnProperty.call(SIGNALS, s)) return s;
  if (/^\d+$/.test(s)) {
    if (s === '0') return '0';
    for (const [k, v] of Object.entries(SIGNALS)) if (String(v) === String(Number(s))) return k;
  }
  return null;
}

// The status of a command line ended by `signal` (aborted with a signal name, or with
// no reason — Ctrl+C — which is INT).
export function interruptStatus(signal) {
  const r = signal && typeof signal.reason === 'string' ? signal.reason : 'INT';
  return 128 + (SIGNALS[r] || SIGNALS.INT);
}

export function interruptError(signal) {
  return {
    _interrupt: true,
    exitCode: interruptStatus(signal),
    sig: signal && typeof signal.reason === 'string' ? signal.reason : 'INT',
    gen: signal && typeof signal.gen === 'number' ? signal.gen : undefined,
  };
}

// The signal a shell's command line (or a job) runs under. AbortController-shaped
// (`.signal`, `.abort(reason)`, and as a signal `.aborted`, `.reason`, 'abort' events),
// but a trap can reset it: `trap 'echo caught' INT` handles Ctrl+C, and the command line
// goes on. `gen` counts deliveries and `handled` the last one a trap has handled, so a
// signal that interrupted several pipeline stages at once runs the trap once.
export class ShellSignal extends EventTarget {
  constructor() {
    super();
    this.aborted = false;
    this.reason = undefined;
    this.gen = 0;
    this.handled = 0;
  }
  get signal() { return this; }
  abort(reason = 'INT') {
    if (this.aborted) return;
    this.aborted = true;
    this.reason = reason;
    this.gen++;
    this.dispatchEvent(new Event('abort'));
  }
  reset() {
    this.aborted = false;
    this.reason = undefined;
    this.handled = this.gen;
  }
}
export function isInterrupt(e) { return !!(e && e._interrupt); }

const _gsMacrotask = typeof setImmediate === 'function'
  ? () => new Promise((r) => setImmediate(r))
  : typeof MessageChannel === 'function'
    ? (() => {
        // A MessageChannel yields without setTimeout's 4 ms clamp.
        let ch = null;
        const waiting = [];
        return () => new Promise((r) => {
          if (!ch) {
            ch = new MessageChannel();
            ch.port1.onmessage = () => { const f = waiting.shift(); if (f) f(); };
          }
          waiting.push(r);
          ch.port2.postMessage(0);
        });
      })()
    : () => new Promise((r) => setTimeout(r, 0));

let _gsLastYield = 0;
export const YIELD_EVERY_MS = 25;

export async function checkpoint(signal) {
  if (signal && signal.aborted) throw interruptError(signal);
  const now = Date.now();
  if (now - _gsLastYield >= YIELD_EVERY_MS) {
    _gsLastYield = now;
    await _gsMacrotask();
    if (signal && signal.aborted) throw interruptError(signal);
  }
}

// A sink that stops writing once its signal is aborted (the write throws the
// interrupt), and lets the event loop in while a command writes in a tight loop.
// `getSignal` is read at each write, so a long-lived shell's sink follows whichever
// command is in the foreground.
export function guardSink(fn, getSignal) {
  if (typeof fn !== 'function') return fn;
  const g = async (v) => {
    await checkpoint(getSignal());
    return fn(v);
  };
  g._gsRaw = fn._gsRaw || fn;
  if (fn._gsTextSink) g._gsTextSink = true;
  return g;
}

// A signal that aborts when `parent` does (Ctrl+C reaches a command under `timeout`),
// or on its own (`timeout` expiring) — without aborting the parent.
export function childSignal(parent) {
  const ac = new AbortController();
  if (parent) {
    if (parent.aborted) ac.abort();
    else parent.addEventListener('abort', () => ac.abort(), { once: true });
  }
  return ac;
}

// ── reading files ──

async function _gsCaps(vfs, path) {
  if (typeof vfs.capabilities !== 'function') return null;
  try { return await vfs.capabilities(path); } catch { return null; }
}

// Yield a file's bytes a chunk at a time. Throws (before yielding) if it doesn't exist
// or is a directory, with the usual message.
export async function* fileChunks(vfs, path, chunk = STREAM_CHUNK) {
  let st;
  try { st = await vfs.stat(path); }
  catch { throw new Error('No such file or directory'); }
  if (st && st.type === 'directory') throw new Error('Is a directory');
  const caps = await _gsCaps(vfs, path);
  if (caps && caps.streamable && typeof vfs.createReadStream === 'function') {
    const s = vfs.createReadStream(path);
    if (s && typeof s[Symbol.asyncIterator] === 'function') {
      for await (const c of s) if (c && c.length) yield bytesOf(c);
      return;
    }
  }
  if (caps && caps.rangeReadable && caps.type !== 'memory' && typeof vfs.readRange === 'function'
      && typeof st.size === 'number') {
    for (let off = 0; off < st.size; off += chunk) {
      const b = await vfs.readRange(path, off, Math.min(chunk, st.size - off));
      if (b == null) break;
      const bytes = bytesOf(b);
      if (!bytes.length) break;
      yield bytes;
    }
    return;
  }
  const all = bytesOf(await vfs.readFile(path, 'bytes'));
  for (let off = 0; off < all.length; off += chunk) yield all.subarray(off, off + chunk);
}

// A lazy file source for `< file` — iterable, opened on first read.
export function fileSource(vfs, path) {
  return { [Symbol.asyncIterator]() { return fileChunks(vfs, path)[Symbol.asyncIterator](); } };
}

// ── reading stdin ──

// Yield stdin as bytes: a string, a pipe queue, a file source, a StdinReader, a Typed value.
export async function* stdinChunks(ctx) {
  let s = ctx.stdin;
  if (s && s._gsReader) s = s._gsReader;   // `read` has taken some of it already
  if (s == null || s === '') return;
  if (typeof s === 'string') { yield _gsEnc.encode(s); return; }
  if (s instanceof Uint8Array) { yield s; return; }
  if (isTyped(s)) { yield _gsEnc.encode(String(s)); return; }
  if (typeof s[Symbol.asyncIterator] === 'function') {
    for await (const v of s) {
      await checkpoint(ctx.signal);
      if (v == null) continue;
      const b = isTyped(v) ? _gsEnc.encode(String(v)) : bytesOf(v);
      if (b.length) yield b;
    }
    return;
  }
  yield bytesOf(s);
}

// The input of a command that takes FILE operands: the files in order ('-' is stdin),
// or stdin when there are none. A file that can't be read is reported through
// `onError(name, err)` (which prints the message) and skipped, as cat and grep do.
export async function* inputChunks(paths, ctx, onError) {
  if (!paths || paths.length === 0) { yield* stdinChunks(ctx); return; }
  for (const p of paths) {
    if (p === '-') { yield* stdinChunks(ctx); continue; }
    if (!ctx.vfs) throw new Error('VFS not configured');
    const full = p.startsWith('/') ? p : (ctx.cwd.endsWith('/') ? ctx.cwd + p : ctx.cwd + '/' + p);
    try {
      for await (const b of fileChunks(ctx.vfs, full)) {
        await checkpoint(ctx.signal);
        yield b;
      }
    } catch (e) {
      if (!onError || isInterrupt(e)) throw e;
      await onError(p, e);
    }
  }
}

export async function* textChunks(byteIter) {
  const dec = utf8Stream();
  for await (const b of byteIter) {
    const t = dec.push(b);
    if (t) yield t;
  }
  const rest = dec.end();
  if (rest) yield rest;
}

// Lines, a batch per chunk (each without its '\n'). A last line with no newline is
// still a line; `state.unterminated` says whether it had one, for the few commands
// that must preserve that (cat-like ones don't use lines at all).
export async function* lineBatches(byteIter, state = {}, sep = '\n') {
  let carry = '';
  state.unterminated = false;
  for await (const t of textChunks(byteIter)) {
    const s = carry + t;
    const parts = s.split(sep);
    carry = parts.pop();
    if (parts.length) yield parts;
  }
  if (carry !== '') { state.unterminated = true; yield [carry]; }
}

export async function readAllBytes(byteIter) {
  const list = [];
  for await (const b of byteIter) list.push(b);
  return list.length ? concatBytes(list) : new Uint8Array(0);
}

export async function readAllText(byteIter) {
  let s = '';
  for await (const t of textChunks(byteIter)) s += t;
  return s;
}

// A stdin that `read` consumes a record at a time without draining the rest — so
// `big | while read l; do …; done` streams. It is itself a byte source: whatever `read`
// didn't take flows on to the next command (`{ read header; cat; }`).
export class StdinReader {
  constructor(source) {
    this._src = source;
    this._it = null;
    this._dec = utf8Stream();
    this._buf = '';
    this._eof = false;
    this._gsStdinReader = true;
  }
  async _fill() {
    if (this._eof) return false;
    if (!this._it) {
      const s = this._src;
      this._it = (s && typeof s[Symbol.asyncIterator] === 'function'
        ? (async function* () { for await (const v of s) if (v != null) yield isTyped(v) ? _gsEnc.encode(String(v)) : bytesOf(v); })()
        : (async function* () { if (s != null && s !== '') yield bytesOf(isTyped(s) ? String(s) : s); })())[Symbol.asyncIterator]();
    }
    const r = await this._it.next();
    if (r.done) { this._eof = true; this._buf += this._dec.end(); return false; }
    this._buf += this._dec.push(r.value);
    return true;
  }
  async empty() {
    while (this._buf === '' && await this._fill()) { /* pull */ }
    return this._buf === '';
  }
  // Up to (not including) the first `delim` character; '' delim = to EOF. null at EOF.
  async readRecord(delim) {
    for (;;) {
      const i = delim ? this._buf.indexOf(delim) : -1;
      if (i >= 0) { const out = this._buf.slice(0, i); this._buf = this._buf.slice(i + 1); return out; }
      if (!(await this._fill())) {
        if (this._buf === '') return null;
        const out = this._buf; this._buf = ''; return out;
      }
    }
  }
  async readChars(n) {
    while ([...this._buf].length < n && await this._fill()) { /* pull */ }
    const cps = [...this._buf];
    if (!cps.length) return null;
    const out = cps.slice(0, n).join('');
    this._buf = cps.slice(n).join('');
    return out;
  }
  async *[Symbol.asyncIterator]() {
    if (this._buf) { const b = this._buf; this._buf = ''; yield _gsEnc.encode(b); }
    if (this._eof) return;
    if (!this._it) { yield* stdinChunks({ stdin: this._src }); this._eof = true; return; }
    for (;;) {
      const r = await this._it.next();
      if (r.done) { this._eof = true; return; }
      yield r.value;
    }
  }
}

// The reader for a stream source, made once and kept ON the source: every context that
// shares the stream (a command with `IFS=, read …` gets a copy of its context) shares
// the read position, and a later `cat` continues after what `read` took.
export function readerFor(src) {
  if (src && src._gsStdinReader) return src;
  if (src && typeof src === 'object') {
    if (!src._gsReader) src._gsReader = new StdinReader(src);
    return src._gsReader;
  }
  return new StdinReader(src);
}

// ── writing files ──

// A byte sink onto a file, for `>`/`>>` (and tee): where the backend can write in place
// it lands a chunk every STREAM_CHUNK bytes, so a long-running producer never holds its
// whole output; otherwise it writes once, at close.
export async function openFileSink(vfs, path, { append = false } = {}) {
  const caps = await _gsCaps(vfs, path);
  const inPlace = !!(caps && caps.rangeWritable && typeof vfs.writeRange === 'function');
  let offset = 0;
  if (append) {
    try { const st = await vfs.stat(path); offset = st.size || 0; } catch { offset = 0; }
  }
  const pending = [];
  let pendingBytes = 0;
  let started = false;
  const flush = async () => {
    if (!pendingBytes) return;
    const data = concatBytes(pending);
    pending.length = 0; pendingBytes = 0;
    await vfs.writeRange(path, offset, data);
    offset += data.length;
  };
  return {
    async write(v) {
      const b = bytesOf(isTyped(v) ? String(v) : v);
      if (!b.length) return;
      pending.push(b); pendingBytes += b.length;
      if (inPlace && pendingBytes >= STREAM_CHUNK) {
        if (!started && !append) { await vfs.truncate(path, 0); started = true; }
        await flush();
      }
    },
    async close() {
      if (inPlace) {
        if (!started && !append) { await vfs.truncate(path, 0); started = true; }
        await flush();
        return;
      }
      const data = pending.length ? concatBytes(pending) : new Uint8Array(0);
      if (append) {
        if (!data.length && offset > 0) return;
        try { await vfs.writeRange(path, offset, data); return; }
        catch { /* no writeRange here: read, append, write */ }
        let prior = new Uint8Array(0);
        try { prior = bytesOf(await vfs.readFile(path, 'bytes')); } catch { /* new file */ }
        await vfs.writeFile(path, concatBytes([prior, data]));
      } else {
        await vfs.writeFile(path, data);
      }
    },
  };
}
