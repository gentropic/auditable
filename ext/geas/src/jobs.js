// jobs.js — background jobs and signals: `cmd &`, $!, jobs, wait, fg, bg, kill, ps,
// pgrep, pkill, killall.
//
// A job is a task inside the shell, not a separate process: `cmd &` runs cmd
// concurrently with the shell (geas is asynchronous throughout), in a copy of the
// shell's state as a subshell would be, under an AbortSignal of its own. Ctrl+C doesn't
// reach it (it isn't in the foreground); `kill` does. Its pid comes from the shell's own
// range (10001 up), so it never collides with a host's process table.
//
// Signals stop a job the way Ctrl+C stops the foreground: its signal is aborted with
// the signal's name, and the job stops at its next checkpoint (stream.js), with status
// 128 + the signal's number. KILL can't do more than TERM: a job stuck in pure
// computation holds the whole worker, and only killing the worker stops it (Ctrl+C
// twice, or Ctrl+\, in a terminal).
//
// The shell itself is $$: signalling it ends the foreground command line, as a signal
// to a real shell process would end the script it runs.
//
// A host may plug a process table in (createShell({ processes: { list, kill } })); ps
// -e, pgrep, pkill, killall and kill <pid> then reach its processes too.

import { SIGNALS, signalName, interruptStatus, ShellSignal } from './stream.js';
import { posixRegExp } from './posix-re.js';

const JOB_PID_BASE = 10000;

export class JobTable {
  constructor() {
    this.jobs = [];          // in start order; finished ones stay until reported
    this.nextId = 1;
    this.nextPid = JOB_PID_BASE + 1;
    this.lastPid = null;     // $!
  }

  // Start a job. run(signal) → Promise<exit status>.
  start(cmd, run) {
    const ac = new ShellSignal();
    const job = {
      id: this._freeId(),
      pid: this.nextPid++,
      cmd,
      ac,
      startedAt: Date.now(),
      state: 'running',      // 'running' | 'done'
      status: null,          // exit status once done
      signal: null,          // the signal that ended it, if one did
      reported: false,
      promise: null,
    };
    job.promise = Promise.resolve()
      .then(() => run(ac.signal))
      .then((st) => st, () => 1)
      .then((st) => {
        job.state = 'done';
        job.status = typeof st === 'number' ? st : 0;
        if (ac.signal.aborted) job.signal = typeof ac.signal.reason === 'string' ? ac.signal.reason : 'INT';
        return job.status;
      });
    this.jobs.push(job);
    this.lastPid = job.pid;
    return job;
  }

  _freeId() {
    // bash reuses the lowest free number once the table empties out above it
    const used = new Set(this.jobs.map((j) => j.id));
    let id = 1;
    while (used.has(id)) id++;
    return id;
  }

  running() { return this.jobs.filter((j) => j.state === 'running'); }

  // The current job (+) is the most recent; the previous (-) the one before.
  current() { return this.jobs[this.jobs.length - 1] || null; }
  previous() { return this.jobs[this.jobs.length - 2] || null; }

  // A job spec: %N, %%, %+, %-, %name (command starts with), %?str (contains), or a pid.
  find(spec) {
    const s = String(spec);
    if (s.startsWith('%')) {
      const t = s.slice(1);
      if (t === '' || t === '%' || t === '+') return this.current();
      if (t === '-') return this.previous();
      if (/^\d+$/.test(t)) return this.jobs.find((j) => j.id === Number(t)) || null;
      if (t.startsWith('?')) {
        const m = this.jobs.filter((j) => j.cmd.includes(t.slice(1)));
        return m.length === 1 ? m[0] : (m.length ? 'ambiguous' : null);
      }
      const m = this.jobs.filter((j) => j.cmd.startsWith(t));
      return m.length === 1 ? m[0] : (m.length ? 'ambiguous' : null);
    }
    if (/^\d+$/.test(s)) return this.jobs.find((j) => j.pid === Number(s)) || null;
    return null;
  }

  remove(job) {
    const i = this.jobs.indexOf(job);
    if (i >= 0) this.jobs.splice(i, 1);
  }

  // A line as `jobs` prints it.
  line(job, { long = false } = {}) {
    const mark = job === this.current() ? '+' : job === this.previous() ? '-' : ' ';
    const state = job.state === 'running' ? 'Running' : _doneText(job);
    const cmd = job.state === 'running' ? job.cmd + ' &' : job.cmd;
    const pid = long ? ` ${job.pid}` : ' ';
    return `[${job.id}]${mark}${pid} ${state.padEnd(24)}${cmd}`;
  }

  // Finished jobs not reported yet, as `jobs` would print them — and forget them.
  takeNotices() {
    const out = [];
    for (const j of [...this.jobs]) {
      if (j.state === 'done' && !j.reported) {
        out.push(this.line(j));
        j.reported = true;
        this.remove(j);
      }
    }
    return out;
  }
}

function _doneText(job) {
  if (job.signal) return { HUP: 'Hangup', INT: 'Interrupt', QUIT: 'Quit', KILL: 'Killed', TERM: 'Terminated' }[job.signal] || 'Terminated';
  return job.status === 0 ? 'Done' : `Exit ${job.status}`;
}

// The first word of a command line — what ps shows as a process name.
function _name(cmd) {
  const m = /^\s*(?:[A-Za-z_][A-Za-z0-9_]*=\S*\s+)*(\S+)/.exec(cmd || '');
  return m ? m[1] : '';
}

function _elapsed(ms) {
  const s = Math.max(0, Math.floor(ms / 1000));
  const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), r = s % 60;
  const two = (n) => String(n).padStart(2, '0');
  return h ? `${h}:${two(m)}:${two(r)}` : `${two(m)}:${two(r)}`;
}

// Wait for `promise`, unless the foreground is interrupted first.
function _untilInterrupted(promise, signal) {
  if (!signal) return promise;
  if (signal.aborted) return Promise.reject({ _interrupt: true, exitCode: interruptStatus(signal) });
  return new Promise((resolve, reject) => {
    const onAbort = () => reject({ _interrupt: true, exitCode: interruptStatus(signal) });
    signal.addEventListener('abort', onAbort, { once: true });
    promise.then((v) => { signal.removeEventListener('abort', onAbort); resolve(v); },
      (e) => { signal.removeEventListener('abort', onAbort); reject(e); });
  });
}

const err = (ctx, s) => ctx.stderr(s.endsWith('\n') ? s : s + '\n');

// ── jobs ──

async function _jobsCmd(argv, ctx) {
  const t = ctx.jobs;
  let long = false, pidsOnly = false, onlyRunning = false, onlyStopped = false;
  const specs = [];
  for (const a of argv.slice(1)) {
    if (/^-[lprs]+$/.test(a)) {
      for (const c of a.slice(1)) {
        if (c === 'l') long = true; else if (c === 'p') pidsOnly = true;
        else if (c === 'r') onlyRunning = true; else if (c === 's') onlyStopped = true;
      }
    } else if (a.startsWith('-') && a !== '-') { await err(ctx, `jobs: ${a}: invalid option`); return 2; }
    else specs.push(a);
  }
  let list = t.jobs.slice();
  if (specs.length) {
    list = [];
    for (const s of specs) {
      const j = t.find(s);
      if (!j || j === 'ambiguous') { await err(ctx, `jobs: ${s}: ${j ? 'ambiguous job spec' : 'no such job'}`); return 1; }
      list.push(j);
    }
  }
  if (onlyRunning) list = list.filter((j) => j.state === 'running');
  if (onlyStopped) list = [];   // nothing is ever stopped
  let out = '';
  for (const j of list) out += (pidsOnly ? String(j.pid) : t.line(j, { long })) + '\n';
  if (out) await ctx.stdout(out);
  // a finished job is reported once
  for (const j of list) if (j.state === 'done') { j.reported = true; t.remove(j); }
  return 0;
}

// ── wait ──

async function _waitCmd(argv, ctx) {
  const t = ctx.jobs;
  let next = false;
  const specs = [];
  for (const a of argv.slice(1)) {
    if (a === '-n') next = true;
    else if (a === '--') continue;
    else specs.push(a);
  }
  if (next) {
    // the next job to finish (of those named, or any)
    let pool = specs.length ? specs.map((s) => t.find(s)).filter((j) => j && j !== 'ambiguous') : t.jobs.slice();
    const done = pool.find((j) => j.state === 'done' && !j.waited);
    if (done) { done.waited = true; t.remove(done); return done.status; }
    pool = pool.filter((j) => j.state === 'running');
    if (!pool.length) return 127;
    const j = await _untilInterrupted(Promise.race(pool.map((p) => p.promise.then(() => p))), ctx.signal);
    j.waited = true;
    t.remove(j);
    return j.status;
  }
  if (!specs.length) {
    // every job; status 0
    for (;;) {
      const run = t.running();
      if (!run.length) break;
      await _untilInterrupted(Promise.all(run.map((j) => j.promise)), ctx.signal);
    }
    for (const j of [...t.jobs]) if (j.state === 'done') t.remove(j);
    return 0;
  }
  let st = 0;
  for (const s of specs) {
    const j = t.find(s);
    if (!j || j === 'ambiguous') {
      await err(ctx, /^\d+$/.test(s) ? `wait: pid ${s} is not a child of this shell` : `wait: ${s}: ${j ? 'ambiguous job spec' : 'no such job'}`);
      st = 127;
      continue;
    }
    st = await _untilInterrupted(j.promise, ctx.signal);
    t.remove(j);
  }
  return st;
}

// ── fg / bg ──

async function _fgCmd(argv, ctx) {
  const t = ctx.jobs;
  const spec = argv[1] ?? '%%';
  const j = t.find(spec);
  if (!j || j === 'ambiguous') { await err(ctx, `fg: ${argv[1] ?? 'current'}: ${j ? 'ambiguous job spec' : 'no such job'}`); return 1; }
  await ctx.stdout(j.cmd + '\n');
  if (j.state === 'done') { t.remove(j); return j.status; }
  // In the foreground now: Ctrl+C reaches it.
  const fg = ctx.signal;
  const pass = () => j.ac.abort(typeof fg.reason === 'string' ? fg.reason : 'INT');
  if (fg) { if (fg.aborted) pass(); else fg.addEventListener('abort', pass, { once: true }); }
  try {
    const st = await j.promise;
    t.remove(j);
    return st;
  } finally {
    if (fg) fg.removeEventListener('abort', pass);
  }
}

async function _bgCmd(argv, ctx) {
  const t = ctx.jobs;
  const spec = argv[1] ?? '%%';
  const j = t.find(spec);
  if (!j || j === 'ambiguous') { await err(ctx, `bg: ${argv[1] ?? 'current'}: ${j ? 'ambiguous job spec' : 'no such job'}`); return 1; }
  await err(ctx, `bg: job ${j.id} already in background`);
  return 0;
}

// ── delivering a signal ──

// Signal a pid or %job. Returns null when delivered, else the error text.
async function _signal(ctx, target, sig) {
  const t = ctx.jobs;
  const s = String(target);
  if (s.startsWith('%')) {
    const j = t.find(s);
    if (!j || j === 'ambiguous') return `${s}: ${j ? 'ambiguous job spec' : 'no such job'}`;
    return _signalJob(j, sig);
  }
  if (!/^-?\d+$/.test(s)) return `${s}: arguments must be process or job IDs`;
  const pid = Number(s);
  if (pid === ctx.pid) {
    if (sig === '0') return null;
    // the shell: end the foreground command line
    if (ctx._fg && !ctx._fg.signal.aborted && !(sig !== 'KILL' && ctx.traps && ctx.traps.get(sig) === '')) ctx._fg.abort(sig);
    return null;
  }
  const j = t.find(s);
  if (j) return _signalJob(j, sig);
  const p = ctx.processes;
  if (p && typeof p.kill === 'function') {
    const known = typeof p.list === 'function' ? (await p.list()).some((x) => Number(x.pid) === pid) : true;
    if (!known) return `(${pid}) - No such process`;
    if (sig !== '0') await p.kill(pid, sig);
    return null;
  }
  return `(${pid}) - No such process`;
}

function _signalJob(j, sig) {
  if (j.state === 'done') return `(${j.pid}) - No such process`;
  if (sig !== '0' && !(sig !== 'KILL' && j.traps && j.traps.get(sig) === '')) j.ac.abort(sig);   // a signal the job ignores (trap '' SIG) is left alone
  return null;
}

// Parse a leading signal option: -SIG, -N, -s SIG, -n N, --signal SIG. Returns
// { sig, rest } or { error }.
function _sigOpt(args, defaultSig = 'TERM') {
  let sig = defaultSig;
  let i = 0;
  while (i < args.length) {
    const a = args[i];
    if (a === '--') { i++; break; }
    if (a === '-s' || a === '-n' || a === '--signal') {
      const v = args[i + 1];
      const n = signalName(v);
      if (!n) return { error: `${v ?? ''}: invalid signal specification` };
      sig = n; i += 2; continue;
    }
    if (/^--signal=/.test(a)) {
      const n = signalName(a.slice(9));
      if (!n) return { error: `${a.slice(9)}: invalid signal specification` };
      sig = n; i++; continue;
    }
    if (/^-[A-Za-z0-9]+$/.test(a) && !/^-[lfxaLeicd]+$/.test(a)) {
      const n = signalName(a.slice(1));
      if (!n) return { error: `${a.slice(1)}: invalid signal specification` };
      sig = n; i++; continue;
    }
    break;
  }
  return { sig, rest: args.slice(i) };
}

const _UNSUPPORTED = new Set(['STOP', 'TSTP', 'CONT', 'TTIN', 'TTOU']);

// ── kill ──

async function _killCmd(argv, ctx) {
  const args = argv.slice(1);
  if (args[0] === '-l' || args[0] === '-L' || args[0] === '--list') {
    if (args.length === 1) {
      await ctx.stdout(Object.entries(SIGNALS).map(([k, v]) => `${String(v).padStart(2)}) SIG${k}`).join('\t') + '\n');
      return 0;
    }
    let st = 0, out = '';
    for (const a of args.slice(1)) {
      // a number (or an exit status 128+n) gives the name; a name gives the number
      const n = /^\d+$/.test(a) ? Number(a) > 128 ? String(Number(a) - 128) : a : a;
      const name = signalName(n);
      if (!name || name === '0') { await err(ctx, `kill: ${a}: invalid signal specification`); st = 1; continue; }
      out += (/^\d+$/.test(a) ? name : String(SIGNALS[name])) + '\n';
    }
    if (out) await ctx.stdout(out);
    return st;
  }
  const o = _sigOpt(args);
  if (o.error) {
    for (const u of _UNSUPPORTED) if (o.error.startsWith(u + ':') || o.error.startsWith('SIG' + u + ':')) {
      await err(ctx, `kill: SIG${u}: stopping and continuing jobs isn't supported`); return 1;
    }
    await err(ctx, `kill: ${o.error}`); return 1;
  }
  if (!o.rest.length) { await err(ctx, 'kill: usage: kill [-s sigspec | -n signum | -sigspec] pid | jobspec ... or kill -l [sigspec]'); return 2; }
  let st = 0;
  for (const target of o.rest) {
    const e = await _signal(ctx, target, o.sig);
    if (e) { await err(ctx, `kill: ${e}`); st = 1; }
  }
  return st;
}

// ── the process list (ps, pgrep, pkill, killall) ──

// Everything there is to see: the shell, its running jobs, and the host's processes.
async function _processes(ctx, { all = false } = {}) {
  const now = Date.now();
  const rows = [{ pid: ctx.pid, stat: 'S', elapsed: now - (ctx._startedAt || now), cmd: ctx.env.get('0') || 'geas', self: true }];
  for (const j of ctx.jobs.running()) rows.push({ pid: j.pid, stat: 'R', elapsed: now - j.startedAt, cmd: j.cmd, job: j });
  if (all && ctx.processes && typeof ctx.processes.list === 'function') {
    let list = [];
    try { list = await ctx.processes.list(); } catch { list = []; }
    for (const p of list) {
      if (Number(p.pid) === ctx.pid) continue;
      rows.push({
        pid: Number(p.pid),
        stat: p.state === 'running' ? 'R' : p.state === 'pending' ? 'S' : 'Z',
        elapsed: typeof p.duration === 'number' ? p.duration : (p.startTime ? now - p.startTime : 0),
        cmd: p.command || p.mode || '?',
        host: true,
      });
    }
  }
  return rows;
}

async function _psCmd(argv, ctx) {
  let all = false, full = false;
  for (const a of argv.slice(1)) {
    if (/^-?[eAaxuf]+$/.test(a)) { if (/[eAax]/.test(a)) all = true; if (/[fu]/.test(a)) full = true; }
    else { await err(ctx, `ps: ${a}: unsupported option (geas ps takes -e, -A, -f, aux)`); return 1; }
  }
  const rows = await _processes(ctx, { all });
  const w = Math.max(5, ...rows.map((r) => String(r.pid).length));
  let out = `${'PID'.padStart(w)} STAT  ELAPSED ${full ? 'COMMAND' : 'CMD'}\n`;
  for (const r of rows) {
    out += `${String(r.pid).padStart(w)} ${r.stat.padEnd(4)} ${_elapsed(r.elapsed).padStart(8)} ${full ? r.cmd : _name(r.cmd)}\n`;
  }
  await ctx.stdout(out);
  return 0;
}

// Options shared by pgrep/pkill: -f (match the whole command line), -x (exact), -i,
// -l (pgrep: show names), -a (pgrep: show command lines), -d DELIM, -c (count).
function _matchOpts(args, isKill) {
  const o = { full: false, exact: false, icase: false, list: false, listFull: false, delim: '\n', count: false, sig: 'TERM' };
  let rest = args;
  if (isKill) {
    const s = _sigOpt(args);
    if (s.error) return { error: s.error };
    o.sig = s.sig; rest = s.rest;
  }
  const pats = [];
  for (let i = 0; i < rest.length; i++) {
    const a = rest[i];
    if (a === '-d' && !isKill) { o.delim = rest[++i] ?? '\n'; continue; }
    if (/^-[fxilac]+$/.test(a)) {
      for (const c of a.slice(1)) {
        if (c === 'f') o.full = true; else if (c === 'x') o.exact = true; else if (c === 'i') o.icase = true;
        else if (c === 'l' && !isKill) o.list = true; else if (c === 'a' && !isKill) o.listFull = true;
        else if (c === 'c') o.count = true;
        else return { error: `invalid option -- '${c}'` };
      }
      continue;
    }
    if (a.startsWith('-') && a.length > 1) return { error: `invalid option -- '${a.slice(1)}'` };
    pats.push(a);
  }
  if (pats.length !== 1) return { error: pats.length ? 'only one pattern can be provided' : 'no matching criteria specified' };
  o.pattern = pats[0];
  return o;
}

async function _matching(ctx, o) {
  let re;
  try { re = posixRegExp(o.exact ? `^(${o.pattern})$` : o.pattern, { ere: true }, o.icase ? 'i' : ''); }
  catch (e) { return { error: `invalid pattern: ${e.message || e}` }; }
  const rows = (await _processes(ctx, { all: true })).filter((r) => !r.self);
  return { rows: rows.filter((r) => re.test(o.full ? r.cmd : _name(r.cmd))) };
}

async function _pgrepCmd(argv, ctx) {
  const o = _matchOpts(argv.slice(1), false);
  if (o.error) { await err(ctx, `pgrep: ${o.error}`); return 2; }
  const m = await _matching(ctx, o);
  if (m.error) { await err(ctx, `pgrep: ${m.error}`); return 2; }
  if (o.count) { await ctx.stdout(m.rows.length + '\n'); return m.rows.length ? 0 : 1; }
  if (m.rows.length) {
    const items = m.rows.map((r) => o.listFull ? `${r.pid} ${r.cmd}` : o.list ? `${r.pid} ${_name(r.cmd)}` : String(r.pid));
    await ctx.stdout(items.join(o.delim) + '\n');
  }
  return m.rows.length ? 0 : 1;
}

async function _pkillCmd(argv, ctx) {
  const o = _matchOpts(argv.slice(1), true);
  if (o.error) { await err(ctx, `pkill: ${o.error}`); return 2; }
  const m = await _matching(ctx, o);
  if (m.error) { await err(ctx, `pkill: ${m.error}`); return 2; }
  let n = 0;
  for (const r of m.rows) if (!(await _signal(ctx, r.pid, o.sig))) n++;
  if (o.count) await ctx.stdout(n + '\n');
  return n ? 0 : 1;
}

async function _killallCmd(argv, ctx) {
  const o = _sigOpt(argv.slice(1));
  if (o.error) { await err(ctx, `killall: ${o.error}`); return 1; }
  if (!o.rest.length) { await err(ctx, 'killall: no process name specified'); return 1; }
  const rows = (await _processes(ctx, { all: true })).filter((r) => !r.self);
  let st = 0;
  for (const name of o.rest) {
    const hit = rows.filter((r) => _name(r.cmd) === name);
    if (!hit.length) { await err(ctx, `${name}: no process found`); st = 1; continue; }
    for (const r of hit) await _signal(ctx, r.pid, o.sig);
  }
  return st;
}

// ── trap ──
//
// trap ACTION SIG ...   set: when SIG ends a command, ACTION runs and the command line
//                       goes on (executor.js, "traps"); '' ignores SIG
// trap - SIG ... / trap SIG   reset to the default (end the command line)
// trap [-p [SIG ...]]   print the traps, as commands that would set them
// trap -l               list the signals
// SIG: HUP INT QUIT TERM (by name, SIGname or number), EXIT (0) — when the shell exits,
// or a subshell or job ends — and ERR — after a command fails where errexit would apply.
// KILL can't be trapped.

function _trapName(spec) {
  const s = String(spec).toUpperCase().replace(/^SIG/, '');
  if (s === 'EXIT' || s === '0') return 'EXIT';
  if (s === 'ERR') return 'ERR';
  if (s === 'DEBUG' || s === 'RETURN') return { unsupported: s };
  const n = signalName(s);
  return n && n !== '0' ? n : null;
}

const _trapShown = (name) => (name === 'EXIT' || name === 'ERR' ? name : 'SIG' + name);
const _shq = (s) => "'" + String(s).replace(/'/g, "'\\''") + "'";

async function _trapCmd(argv, ctx) {
  const traps = ctx.traps;
  let args = argv.slice(1);
  if (args[0] === '--') args = args.slice(1);
  if (args[0] === '-l') {
    await ctx.stdout(Object.entries(SIGNALS).map(([k, v]) => `${String(v).padStart(2)}) SIG${k}`).join('\t') + '\n');
    return 0;
  }
  const show = async (names) => {
    let out = '';
    for (const n of names) if (traps.has(n)) out += `trap -- ${_shq(traps.get(n))} ${_trapShown(n)}\n`;
    if (out) await ctx.stdout(out);
  };
  const order = ['EXIT', ...Object.keys(SIGNALS), 'ERR'];
  if (!args.length) { await show(order); return 0; }
  if (args[0] === '-p') {
    const names = [];
    for (const a of args.slice(1)) {
      const n = _trapName(a);
      if (!n || typeof n === 'object') { await err(ctx, `trap: ${a}: invalid signal specification`); return 1; }
      names.push(n);
    }
    await show(names.length ? names : order);
    return 0;
  }
  // `trap SIG ...` (the first word a signal and nothing else) and `trap - SIG ...` reset
  let action, specs;
  if (args[0] === '-') { action = null; specs = args.slice(1); }
  else if (args.length === 1 && _trapName(args[0]) && typeof _trapName(args[0]) === 'string') { action = null; specs = args; }
  else { action = args[0]; specs = args.slice(1); }
  if (!specs.length) { await err(ctx, 'trap: usage: trap [-lp] [[action] signal_spec ...]'); return 2; }
  let st = 0;
  for (const s of specs) {
    const n = _trapName(s);
    if (n && typeof n === 'object') { await err(ctx, `trap: ${n.unsupported}: not supported`); st = 1; continue; }
    if (!n) { await err(ctx, `trap: ${s}: invalid signal specification`); st = 1; continue; }
    if (n === 'KILL') { await err(ctx, 'trap: SIGKILL: cannot be trapped'); st = 1; continue; }
    if (action === null) traps.delete(n);
    else traps.set(n, action);
  }
  return st;
}

export function jobBuiltins() {
  return {
    jobs: _jobsCmd, wait: _waitCmd, fg: _fgCmd, bg: _bgCmd,
    kill: _killCmd, ps: _psCmd, pgrep: _pgrepCmd, pkill: _pkillCmd, killall: _killallCmd,
    trap: _trapCmd,
  };
}

export { _untilInterrupted as untilInterrupted };
