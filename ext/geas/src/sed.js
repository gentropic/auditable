// sed.js — the stream editor, GNU flavour, streaming.
//
//   sed [-nEsuz] [-i[SUFFIX]] [-l N] (script | -e script... | -f file...) [file ...]
//
// Addresses: N, $, /re/ and \cREc (flags I, M), first~step, 0,/re/, addr,+N, addr,~N, and
// `!` to negate. Commands: { } = a i c (one-liner and POSIX `a\` forms) b t T : d D g G h H
// x l n N p P q Q r R w W s y z F #. `s` takes g p N i/I m/M w, and its replacement
// & \1–\9 \n \t \L \U \l \u \E. Regexes are POSIX BRE (or ERE with -E), via posix-re.js;
// an empty regex reuses the last one. Input is read a line at a time; `$` is known by
// reading one line ahead. -i edits each file in place (through a temporary file, renamed
// over it; a SUFFIX keeps a backup, `*` in it standing for the name).

import { posixRegExp } from './posix-re.js';
import { stdinChunks, fileChunks, utf8Stream, StdinReader, fileSource, openFileSink, readAllText } from './stream.js';
import { parseOpts, usageError, resolvePathIn, openInput } from './builtins-text.js';

class SedError extends Error {}

// ── parsing ──

function _sedParse(script, ere) {
  let i = 0;
  const n = script.length;
  const err = (msg) => { throw new SedError(`-e expression #1, char ${i}: ${msg}`); };
  const ws = () => { while (i < n && (script[i] === ' ' || script[i] === '\t')) i++; };
  const wsnl = () => { while (i < n && /[ \t\n;]/.test(script[i])) i++; };

  // a regex body up to an unescaped `delim` (bracket expressions may contain it)
  const readRegex = (delim) => {
    let out = '';
    while (i < n && script[i] !== delim) {
      const c = script[i];
      if (c === '\\') {
        const d = script[i + 1];
        if (d === undefined) err('unterminated address regex');
        if (d === delim) out += (delim === '^' || delim === ']') ? '\\' + delim : `[${delim}]`;
        else if (d === '\n') out += '\\n';
        else out += '\\' + d;
        i += 2; continue;
      }
      if (c === '\n' && delim !== '\n') err(`unterminated address regex`);
      if (c === '[') {
        let j = i + 1;
        if (script[j] === '^') j++;
        if (script[j] === ']') j++;
        while (j < n && script[j] !== ']') {
          if (script[j] === '[' && /[:=.]/.test(script[j + 1] || '')) {
            const close = script.indexOf(script[j + 1] + ']', j + 2);
            j = close < 0 ? n : close + 2;
          } else j++;
        }
        out += script.slice(i, j + 1); i = j + 1; continue;
      }
      out += c; i++;
    }
    if (i >= n) err('unterminated regex');
    i++; // the delimiter
    return out;
  };
  const reFlags = () => {
    let f = '';
    while (i < n && (script[i] === 'I' || script[i] === 'M')) { f += script[i] === 'I' ? 'i' : 'm'; i++; }
    return f;
  };
  const compileRe = (src, flags) => {
    if (src === '') return { empty: true, flags };
    try { return { re: posixRegExp(src, { ere }, flags) }; }
    catch (e) { err(e.message); }
  };

  const readAddr = () => {
    const c = script[i];
    if (c === '$') { i++; return { type: 'last' }; }
    if (/\d/.test(c)) {
      const m = /^(\d+)(~(\d+))?/.exec(script.slice(i));
      i += m[0].length;
      if (m[2]) return { type: 'step', first: +m[1], step: +m[3] };
      return { type: 'line', n: +m[1] };
    }
    if (c === '/' || c === '\\') {
      let delim = '/';
      if (c === '\\') { delim = script[i + 1]; i += 2; } else i++;
      const src = readRegex(delim);
      return { type: 're', ...compileRe(src, reFlags()) };
    }
    return null;
  };

  const readLabel = () => {
    ws();
    let s = '';
    while (i < n && script[i] !== '\n' && script[i] !== ';') s += script[i++];
    return s.trim();
  };
  const readFilename = () => {
    ws();
    let s = '';
    while (i < n && script[i] !== '\n') s += script[i++];
    return s;
  };
  // text for a / i / c: `a text`, `a\` newline text, continued by a trailing backslash
  const readText = () => {
    ws();
    if (script[i] === '\\') {
      i++;
      if (script[i] === '\n') i++;   // `a\` newline text; `a\  text` keeps its leading blanks
    }
    let s = '';
    while (i < n) {
      const c = script[i];
      if (c === '\\') {
        const d = script[i + 1];
        if (d === undefined) { i++; break; }
        s += d === '\n' ? '\n' : d; i += 2; continue;
      }
      if (c === '\n') break;
      s += c; i++;
    }
    return s;
  };

  const cmds = [];
  const blocks = [];
  while (true) {
    wsnl();
    if (i >= n) break;
    if (script[i] === '#') { while (i < n && script[i] !== '\n') i++; continue; }
    const cmd = { a1: null, a2: null, neg: false };
    cmd.a1 = readAddr();
    if (cmd.a1) {
      ws();
      if (script[i] === ',') {
        i++; ws();
        if (script[i] === '+' || script[i] === '~') {
          const m = /^([+~])(\d+)/.exec(script.slice(i));
          if (!m) err('expected number');
          i += m[0].length;
          cmd.a2 = { type: m[1] === '+' ? 'plus' : 'mult', n: +m[2] };
        } else {
          cmd.a2 = readAddr();
          if (!cmd.a2) err('unexpected `,\'');
        }
      }
      if (cmd.a1.type === 'line' && cmd.a1.n === 0 && !(cmd.a2 && cmd.a2.type === 're')) err('invalid usage of line address 0');
    }
    ws();
    while (script[i] === '!') { cmd.neg = true; i++; ws(); }
    const c = script[i++];
    if (c === undefined) err('missing command');
    cmd.op = c;
    switch (c) {
      case '{': blocks.push(cmds.length); cmds.push(cmd); continue;
      case '}': {
        if (cmd.a1) err('} doesn\'t want any addresses');
        if (!blocks.length) err('unexpected `}\'');
        cmds[blocks.pop()].end = cmds.length;
        break;
      }
      case '=': case 'd': case 'D': case 'g': case 'G': case 'h': case 'H': case 'x':
      case 'n': case 'N': case 'p': case 'P': case 'z': case 'F':
        break;
      case 'l': case 'q': case 'Q': case 'L': {
        ws();
        const m = /^\d+/.exec(script.slice(i));
        if (m) { cmd.num = +m[0]; i += m[0].length; }
        break;
      }
      case 'a': case 'i': case 'c': cmd.text = readText(); break;
      case ':': {
        if (cmd.a1) err(': doesn\'t want any addresses');
        cmd.label = readLabel();
        if (!cmd.label) err('":" lacks a label');
        break;
      }
      case 'b': case 't': case 'T': cmd.label = readLabel(); break;
      case 'r': case 'R': case 'w': case 'W': cmd.file = readFilename(); break;
      case 's': {
        const delim = script[i++];
        if (!delim || delim === '\n' || delim === '\\') err('unterminated `s\' command');
        const src = readRegex(delim);
        // replacement: keep escapes for compileReplacement, except the delimiter
        let rep = '';
        while (i < n && script[i] !== delim) {
          if (script[i] === '\\') {
            const d = script[i + 1];
            if (d === delim) { rep += d === '&' ? '\\&' : d; i += 2; continue; }
            if (d === '\n') { rep += '\n'; i += 2; continue; }
            rep += '\\' + (d ?? ''); i += 2; continue;
          }
          rep += script[i++];
        }
        if (i >= n) err('unterminated `s\' command');
        i++;
        let g = false, p = 0, nth = 1, flags = '';
        for (;;) {
          const f = script[i];
          if (f === 'g') { g = true; i++; }
          else if (f === 'p') { p++; i++; }
          else if (f === 'i' || f === 'I') { flags += 'i'; i++; }
          else if (f === 'm' || f === 'M') { flags += 'm'; i++; }
          else if (f === 'e') err('the e flag is not supported');
          else if (f && /\d/.test(f)) { const m = /^\d+/.exec(script.slice(i)); nth = +m[0]; if (!nth) err('number option to `s\' command may not be zero'); i += m[0].length; }
          else if (f === 'w') { i++; cmd.file = readFilename(); break; }
          else break;
        }
        Object.assign(cmd, compileRe(src, flags), { rep: _sedReplacement(rep), g, p, nth, sflags: flags });
        break;
      }
      case 'y': {
        const delim = script[i++];
        const part = () => {
          let s = '';
          while (i < n && script[i] !== delim) {
            if (script[i] === '\\') {
              const d = script[i + 1];
              s += d === 'n' ? '\n' : d === 't' ? '\t' : d; i += 2; continue;
            }
            s += script[i++];
          }
          if (i >= n) err('unterminated `y\' command');
          i++;
          return [...s];
        };
        const a = part(), b = part();
        if (a.length !== b.length) err('strings for `y\' command are different lengths');
        cmd.map = new Map(a.map((ch, k) => [ch, b[k]]));
        break;
      }
      case 'e': err('the e command is not supported');
      // falls through (err throws)
      case 'v': readLabel(); break;
      default: i--; err(`unknown command: \`${c}'`);
    }
    cmds.push(cmd);
    // after a command: blanks, then ; newline } # or the end
    ws();
    if (i < n && !/[;\n}#]/.test(script[i])) err(`extra characters after command`);
    if (script[i] === ';') i++;
  }
  if (blocks.length) { i = n; err('unmatched `{\''); }
  // resolve labels
  const labels = new Map();
  cmds.forEach((c, k) => { if (c.op === ':') labels.set(c.label, k); });
  for (const c of cmds) {
    if ('btT'.includes(c.op) && c.label) {
      if (!labels.has(c.label)) throw new SedError(`-e expression #1, char 0: can't find label for jump to \`${c.label}'`);
      c.target = labels.get(c.label);
    }
  }
  return cmds;
}

// The replacement as parts: literal text, group references, and case changes.
function _sedReplacement(rep) {
  const parts = [];
  let lit = '';
  const flush = () => { if (lit) { parts.push({ lit }); lit = ''; } };
  for (let k = 0; k < rep.length; k++) {
    const c = rep[k];
    if (c === '&') { flush(); parts.push({ g: 0 }); continue; }
    if (c !== '\\') { lit += c; continue; }
    const d = rep[++k];
    if (d === undefined) { lit += '\\'; break; }
    if (/\d/.test(d)) { flush(); parts.push({ g: +d }); continue; }
    if ('LUluE'.includes(d)) { flush(); parts.push({ cs: d }); continue; }
    lit += d === 'n' ? '\n' : d === 't' ? '\t' : d === 'r' ? '\r' : d === 'a' ? '\x07' : d === 'f' ? '\f' : d === 'v' ? '\v' : d;
  }
  flush();
  return parts;
}

function _sedExpand(parts, m) {
  let out = '', mode = '', once = '';
  for (const p of parts) {
    if (p.cs) {
      if (p.cs === 'L' || p.cs === 'U') { mode = p.cs; once = ''; }
      else if (p.cs === 'E') { mode = ''; once = ''; }
      else once = p.cs;
      continue;
    }
    let s = p.lit !== undefined ? p.lit : (m[p.g] ?? '');
    if (mode === 'L') s = s.toLowerCase(); else if (mode === 'U') s = s.toUpperCase();
    if (once && s) { s = (once === 'u' ? s[0].toUpperCase() : s[0].toLowerCase()) + s.slice(1); once = ''; }
    out += s;
  }
  return out;
}

// `l`: unambiguous form — escapes, octal for the rest, wrapped with a trailing `\`, ending in $
function _sedL(s, width) {
  const esc = { '\\': '\\\\', '\x07': '\\a', '\b': '\\b', '\f': '\\f', '\n': '\\n', '\r': '\\r', '\t': '\\t', '\v': '\\v' };
  const units = [];
  for (const b of new TextEncoder().encode(s)) {
    const ch = String.fromCharCode(b);
    if (esc[ch]) units.push(esc[ch]);
    else if (b < 32 || b >= 127) units.push('\\' + b.toString(8).padStart(3, '0'));
    else units.push(ch);
  }
  let out = '', col = 0;
  const w = width === 0 ? Infinity : (width || 70) - 1;
  for (const u of units) {
    if (col + u.length > w) { out += '\\\n'; col = 0; }
    out += u; col += u.length;
  }
  return out + '$\n';
}

// ── running ──

// Lines of one or more inputs, one ahead so `$` is known. A line remembers whether it
// ended with a newline, to keep a file's missing final newline missing.
class _SedInput {
  constructor(sources, sep, separate) {
    this.sources = sources; this.sep = sep; this.separate = separate;
    this.si = -1; this.it = null; this.buf = []; this.carry = ''; this.dec = null; this.done = false;
    this.ahead = null; this.file = null;
  }
  async _nextRaw() {
    for (;;) {
      if (this.buf.length) return this.buf.shift();
      if (this.it) {
        const r = await this.it.next();
        if (!r.done) {
          const parts = (this.carry + this.dec.push(r.value)).split(this.sep);
          this.carry = parts.pop();
          for (const p of parts) this.buf.push({ text: p, nl: true, src: this.si });
          continue;
        }
        const rest = this.carry + this.dec.end();
        this.it = null; this.carry = '';
        if (rest !== '') return { text: rest, nl: false, src: this.si };
      }
      if (++this.si >= this.sources.length) return null;
      const s = this.sources[this.si];
      try { this.it = (await s.open())[Symbol.asyncIterator](); }
      catch (e) { await s.onError(e); this.it = null; continue; }
      this.dec = utf8Stream();
    }
  }
  async next() {
    if (this.ahead === null) this.ahead = await this._nextRaw();
    const cur = this.ahead;
    if (!cur) return null;
    this.ahead = await this._nextRaw();
    cur.last = !this.ahead || (this.separate && this.ahead.src !== cur.src);
    cur.fileStart = false;
    return cur;
  }
}

async function _sedRun(cmds, input, out, o, ctx, files) {
  let hold = '', ps = null, lineNo = 0, cur = null, tflag = false, lastRe = null, exitCode = 0;
  let append = [];                      // a / r / R output, flushed at the end of the cycle
  const rangeState = cmds.map(() => ({ active: false, end: 0 }));
  const rReaders = new Map();
  const sinks = files.sinks;
  let prevSrc = -1;

  const write = (s) => out.write(s);
  // the pattern space, with the input's separator — or, for a last line that had none,
  // without, owing it in case anything follows (GNU keeps a missing final newline missing)
  const emitPs = (s) => {
    if (cur && cur.last && !cur.nl) out.writeOwing(s, o.sep);
    else write(s + o.sep);
  };
  const flushAppend = async () => {
    for (const a of append) {
      if (a.text !== undefined) write(a.text + '\n');
      else if (a.file) {
        try { for await (const b of fileChunks(ctx.vfs, resolvePathIn(ctx, a.file))) write(b); } catch { /* r: a missing file is silently skipped */ }
      }
    }
    append = [];
    await out.maybeFlush();
  };
  const reExec = (spec, s) => {
    let re = spec.re;
    if (spec.empty) { if (!lastRe) throw new SedError('no previous regular expression'); re = spec.flags ? new RegExp(lastRe.source, spec.flags) : lastRe; }
    lastRe = re;
    re.lastIndex = 0;
    return re.test(s);
  };
  const addrMatch = (a, k) => {
    switch (a.type) {
      case 'line': return lineNo === a.n;
      case 'last': return !!cur.last;
      case 'step': return a.step <= 0 ? lineNo === a.first : (lineNo >= a.first && (lineNo - a.first) % a.step === 0);
      case 're': return reExec(a, ps);
    }
    return false;
  };
  const selected = (c, k) => {
    if (!c.a1) return true;
    if (!c.a2) return addrMatch(c.a1);
    const st = rangeState[k];
    if (st.active) {
      const a2 = c.a2;
      let endNow = false;
      if (a2.type === 'line') endNow = lineNo >= a2.n;
      else if (a2.type === 'plus') endNow = lineNo >= st.end;
      else if (a2.type === 'mult') endNow = a2.n <= 0 || lineNo % a2.n === 0;
      else if (a2.type === 'last') endNow = !!cur.last;
      else if (a2.type === 're') endNow = reExec(a2, ps);
      if (endNow) st.active = false;
      return true;
    }
    if (c.a1.type === 'line' && c.a1.n === 0) {
      // 0,/re/: the range is open before line 1, so the end regex may match line 1 itself
      if (lineNo !== 1) return false;
      st.active = !reExec(c.a2, ps);
      return true;
    }
    if (!addrMatch(c.a1)) return false;
    const a2 = c.a2;
    if (a2.type === 'line') { st.active = a2.n > lineNo; }
    else if (a2.type === 'plus') { st.end = lineNo + a2.n; st.active = a2.n > 0; }
    else if (a2.type === 'mult') { st.active = !(a2.n <= 0 || lineNo % a2.n === 0); }
    else if (a2.type === 'last') { st.active = !cur.last; }
    else st.active = true;   // a regex end is checked from the next line on
    return true;
  };
  const readLine = async () => {
    const l = await input.next();
    if (!l) return null;
    if (o.separate && l.src !== prevSrc) {
      lineNo = 0;
      rangeState.forEach((s) => { s.active = false; });
      if (files.onFile) await files.onFile(l.src, prevSrc);
    }
    prevSrc = l.src;
    lineNo++;
    cur = l;
    return l;
  };
  const sinkFor = async (name) => {
    if (name === '/dev/stdout') return { write: (s) => write(s) };
    if (name === '/dev/stderr') return { write: (s) => ctx.stderr(s) };
    return sinks.get(name);
  };

  if (!(await readLine())) return { exitCode, quit: false };
  ps = cur.text;
  cycle: for (;;) {
    tflag = false;
    let pc = 0, autoprint = !o.n, restartNoRead = false;
    let quit = null;
    exec: while (pc < cmds.length) {
      const c = cmds[pc];
      const k = pc;
      pc++;
      if (c.op === '}' || c.op === ':') continue;
      let sel = selected(c, k);
      if (c.neg) sel = !sel;
      if (!sel) { if (c.op === '{') pc = c.end + 1; continue; }
      switch (c.op) {
        case '{': break;
        case '=': write(lineNo + '\n'); break;
        case 'a': append.push({ text: c.text }); break;
        case 'i': write(c.text + '\n'); break;
        case 'c': {
          // in a range: the text once, at its end (or every line with !)
          const st = rangeState[k];
          if (!c.a2 || c.neg || !st.active) write(c.text + '\n');
          autoprint = false;
          break exec;
        }
        case 'b': if (c.target !== undefined) pc = c.target; else pc = cmds.length; break;
        case 't': if (tflag) { tflag = false; pc = c.target !== undefined ? c.target : cmds.length; } break;
        case 'T': if (!tflag) pc = c.target !== undefined ? c.target : cmds.length; else tflag = false; break;
        case 'd': autoprint = false; break exec;
        case 'D': {
          const nl = ps.indexOf('\n');
          if (nl < 0) { autoprint = false; break exec; }
          ps = ps.slice(nl + 1);
          autoprint = false;
          restartNoRead = true;
          break exec;
        }
        case 'g': ps = hold; break;
        case 'G': ps += '\n' + hold; break;
        case 'h': hold = ps; break;
        case 'H': hold += '\n' + ps; break;
        case 'x': [ps, hold] = [hold, ps]; break;
        case 'l': write(_sedL(ps, c.num ?? o.lineWrap)); break;
        case 'n': {
          if (!o.n) emitPs(ps, true);
          await flushAppend();
          if (!(await readLine())) { autoprint = false; quit = { code: 0 }; break exec; }
          ps = cur.text;
          break;
        }
        case 'N': {
          await flushAppend();
          const lastPs = ps;
          if (!(await readLine())) {
            // GNU: at the end of input, N prints the pattern space before quitting
            ps = lastPs;
            quit = { code: 0 };
            break exec;
          }
          ps = lastPs + '\n' + cur.text;
          break;
        }
        case 'p': emitPs(ps, true); break;
        case 'P': { const nl = ps.indexOf('\n'); write((nl < 0 ? ps : ps.slice(0, nl)) + '\n'); break; }
        case 'q': quit = { code: c.num ?? 0 }; break exec;
        case 'Q': quit = { code: c.num ?? 0, silent: true }; autoprint = false; break exec;
        case 'r': append.push({ file: c.file }); break;
        case 'R': {
          let rd = rReaders.get(c.file);
          if (!rd) {
            const full = resolvePathIn(ctx, c.file);
            let ok = true;
            try { await ctx.vfs.stat(full); } catch { ok = false; }
            rd = ok ? new StdinReader(fileSource(ctx.vfs, full)) : null;
            rReaders.set(c.file, rd);
          }
          if (rd) { const l = await rd.readRecord('\n'); if (l !== null) append.push({ text: l }); }
          break;
        }
        case 'w': { const s = await sinkFor(c.file); await s.write(ps + '\n'); break; }
        case 'W': { const s = await sinkFor(c.file); const nl = ps.indexOf('\n'); await s.write((nl < 0 ? ps : ps.slice(0, nl)) + '\n'); break; }
        case 'z': ps = ''; break;
        case 'F': write((files.names[cur.src] ?? '-') + '\n'); break;
        case 's': {
          let re = c.re;
          if (c.empty) { if (!lastRe) throw new SedError('no previous regular expression'); re = lastRe; }
          lastRe = re;
          const flags = (c.sflags || re.flags.replace(/[gy]/g, '')) ;
          const g = new RegExp(re.source, [...new Set((flags + 'g').split(''))].join(''));
          // replace the nth match (and, with g, every one after it)
          let count = 0, replaced = false, res = '', last = 0, m;
          g.lastIndex = 0;
          while ((m = g.exec(ps)) !== null) {
            count++;
            if (count >= c.nth) {
              res += ps.slice(last, m.index) + _sedExpand(c.rep, m);
              last = m.index + m[0].length;
              replaced = true;
              if (!c.g) break;
            }
            if (m[0] === '') g.lastIndex++;
          }
          if (replaced) {
            ps = res + ps.slice(last);
            tflag = true;
            for (let k2 = 0; k2 < c.p; k2++) emitPs(ps);
            if (c.file) { const s = await sinkFor(c.file); await s.write(ps + '\n'); }
          }
          break;
        }
        case 'y': { let r = ''; for (const ch of ps) r += c.map.get(ch) ?? ch; ps = r; break; }
      }
    }
    if (autoprint) emitPs(ps, true);
    if (quit && !quit.silent) await flushAppend();
    if (quit) { await out.maybeFlush(); return { exitCode: quit.code, quit: true }; }
    await flushAppend();
    if (restartNoRead) continue cycle;
    if (!(await readLine())) break;
    ps = cur.text;
  }
  return { exitCode, quit: false };
}

class _SedOut {
  constructor(write) { this.w = write; this.parts = []; this.n = 0; this.owed = null; }
  write(s) {
    if (this.owed !== null) { this.parts.push(this.owed); this.owed = null; }
    this.parts.push(s); this.n += s.length;
  }
  writeOwing(s, sep) { this.write(s); this.owed = sep; }
  async maybeFlush() { if (this.n >= 65536) await this.flush(); }
  async flush() {
    if (!this.n) return;
    const parts = this.parts; this.parts = []; this.n = 0;
    let text = '';
    for (const p of parts) {
      if (typeof p === 'string') { text += p; continue; }
      if (text) { await this.w(text); text = ''; }
      await this.w(p);
    }
    if (text) await this.w(text);
  }
}

export async function sedCmd(argv, ctx) {
  const { o, pos, err } = parseOpts(argv, {
    n: { s: 'n', l: ['quiet', 'silent'] }, e: { s: 'e', l: 'expression', arg: true, multi: true },
    f: { s: 'f', l: 'file', arg: true, multi: true }, E: { s: 'E', l: 'regexp-extended' }, r: { s: 'r' },
    i: { s: 'i', l: 'in-place', arg: true, optArg: '' }, s: { s: 's', l: 'separate' }, z: { s: 'z', l: 'null-data' },
    u: { s: 'u', l: 'unbuffered' }, l: { s: 'l', l: 'line-length', arg: true }, posix: { l: 'posix' },
    debug: { l: 'debug' }, sandbox: { l: 'sandbox' }, b: { s: 'b', l: 'binary' },
  });
  // (-i takes its SUFFIX only attached, -i.bak: a separate word is the script)
  if (err) return usageError(ctx, 'sed', err);
  const opt = o;
  let files = pos;
  let script = opt.e.join('\n');
  for (const f of opt.f) {
    try { script += (script ? '\n' : '') + (await readAllText(await openInput(f, ctx))).replace(/\n$/, ''); }
    catch (e) { await ctx.stderr(`sed: couldn't open file ${f}: ${e.message}\n`); return 1; }
  }
  if (!opt.e.length && !opt.f.length) {
    if (!files.length) return usageError(ctx, 'sed', 'no script specified');
    script = files[0]; files = files.slice(1);
  }
  let cmds;
  try { cmds = _sedParse(script, opt.E || opt.r); }
  catch (e) { await ctx.stderr(`sed: ${e.message}\n`); return 1; }
  const inPlace = opt.i !== null && opt.i !== false;
  if (inPlace && !files.length) { await ctx.stderr('sed: no input files\n'); return 1; }
  if (!files.length) files = ['-'];
  const sep = opt.z ? '\0' : '\n';
  const o2 = { n: opt.n, sep, separate: opt.s || inPlace, lineWrap: opt.l != null ? +opt.l : 70 };

  // w files: GNU creates (truncates) them before reading any input
  const sinks = new Map();
  for (const c of cmds) {
    if ((c.op === 'w' || c.op === 'W' || (c.op === 's' && c.file)) && c.file && c.file !== '/dev/stdout' && c.file !== '/dev/stderr' && !sinks.has(c.file)) {
      try { sinks.set(c.file, await openFileSink(ctx.vfs, resolvePathIn(ctx, c.file))); }
      catch (e) { await ctx.stderr(`sed: couldn't open file ${c.file}: ${e.message}\n`); return 4; }
    }
  }

  let rc = 0;
  const sources = files.map((name) => ({
    name,
    open: async () => {
      if (name === '-') return stdinChunks(ctx);
      const full = resolvePathIn(ctx, name);
      let st;
      try { st = await ctx.vfs.stat(full); } catch { throw new Error('No such file or directory'); }
      if (st.type === 'directory') throw new Error(inPlace ? 'Is a directory' : 'read error on ' + name + ': Is a directory');
      return fileChunks(ctx.vfs, full);
    },
    onError: async (e) => { await ctx.stderr(`sed: can't read ${name}: ${e.message}\n`); rc = 2; },
  }));

  let result;
  if (!inPlace) {
    const out = new _SedOut((s) => ctx.stdout(s));
    const input = new _SedInput(sources, sep, o2.separate);
    try {
      result = await _sedRun(cmds, input, out, o2, ctx, { sinks, names: files });
    } catch (e) {
      await out.flush();
      if (e instanceof SedError) { await ctx.stderr(`sed: ${e.message}\n`); return 1; }
      throw e;
    } finally {
      for (const s of sinks.values()) await s.close();
    }
    await out.flush();
    return result.exitCode || rc;
  }

  // -i: each file through its own temporary, renamed over it at the end
  const suffix = opt.i;
  let quit = false;
  for (let k = 0; k < files.length && !quit; k++) {
    const name = files[k];
    if (name === '-') { await ctx.stderr('sed: couldn\'t edit -: not a regular file\n'); rc = 4; continue; }
    const full = resolvePathIn(ctx, name);
    let st;
    try { st = await ctx.vfs.stat(full); } catch { await ctx.stderr(`sed: can't read ${name}: No such file or directory\n`); rc = 2; continue; }
    if (st.type === 'directory') { await ctx.stderr(`sed: couldn't edit ${name}: not a regular file\n`); rc = 4; continue; }
    const tmp = full + '.sed' + Math.random().toString(36).slice(2, 8);
    const sink = await openFileSink(ctx.vfs, tmp);
    const out = new _SedOut((s) => sink.write(s));
    const input = new _SedInput([sources[k]], sep, true);
    try {
      result = await _sedRun(cmds, input, out, o2, ctx, { sinks, names: [name] });
      await out.flush();
      await sink.close();
    } catch (e) {
      await sink.close();
      try { await ctx.vfs.unlink(tmp); } catch { /* ignore */ }
      for (const s of sinks.values()) await s.close();
      if (e instanceof SedError) { await ctx.stderr(`sed: ${e.message}\n`); return 1; }
      throw e;
    }
    if (suffix) {
      const base = full.slice(full.lastIndexOf('/') + 1);
      const dir = full.slice(0, full.lastIndexOf('/') + 1);
      const bak = suffix.includes('*') ? (suffix.includes('/') ? resolvePathIn(ctx, suffix.replace(/\*/g, base)) : dir + suffix.replace(/\*/g, base)) : full + suffix;
      try { await ctx.vfs.unlink(bak); } catch { /* none yet */ }
      await ctx.vfs.rename(full, bak);
    } else {
      await ctx.vfs.unlink(full);
    }
    await ctx.vfs.rename(tmp, full);
    if (result.quit) { quit = true; rc = result.exitCode || rc; }
  }
  for (const s of sinks.values()) await s.close();
  return rc;
}
