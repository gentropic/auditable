// Default built-ins for geas. Each is `async (argv, ctx) => exitCode`.
//
// The shell ships with a small POSIX-shape set covering the everyday
// operations a notebook user reaches for: I/O glue (echo, cat), navigation
// (pwd, cd, ls), env management (env, export, exit, :), and conditionals
// (test / [). More complete coverage lives in `@gcu/coreutils` (separate
// package, dispatched via ctx.onCommand when geas doesn't recognise a name).
//
// Built-ins read input from ctx.stdin (a string, or a stream of chunks: see stream.js) and write
// output through `await ctx.stdout(...)` / `ctx.stderr(...)` rather than
// any other channel — that's how pipeline routing reaches them.

import { defaultTypedBuiltins } from './builtins-typed.js';
import { drainInput } from './typed.js';
import { _pkg } from './pkg-cmd.js';
import { _profile } from './profile-cmd.js';
import { runEd } from '../../ed/src/api.js';
import { archiveBuiltins } from './builtins-archive.js';
import { textBuiltins } from './builtins-text.js';
import { sedCmd } from './sed.js';
import { coreutilsBuiltins } from './builtins-coreutils.js';
import { jobBuiltins } from './jobs.js';
import { readerFor, interruptError } from './stream.js';
import { condUnary } from './cond.js';
import { varBuiltins, describeName, shellQuote } from './builtins-vars.js';
import { manCmd, opCmd } from './ops.js';   // the op doc-projection (man pages + the registry catalog)

// Construct a fresh map of the default builtins. Returns a new Map per call
// so consumers can mutate (add/override) without affecting other shells.
export function defaultBuiltins() {
  return new Map(Object.entries({
    ...defaultTypedBuiltins(),
    ...archiveBuiltins(),
    ':':      _colon,
    echo:     _echo,
    printf:   _printf,
    true:     _true,
    false:    _false,
    pwd:      _pwd,
    cd:       _cd,
    env:      _env,
    export:   _export,
    exit:     _exit,
    set:      _set,
    read:     _read,
    which:    _which,
    command:  _command,
    local:    _local,
    return:   _return,
    break:    _loopCmd('break'),
    continue: _loopCmd('continue'),
    shift:    _shift,
    clear:    _clear,
    eval:     _eval,
    source:   _source,
    '.':      _source,
    getopts:  _getopts,
    ls:       _ls,
    test:     _test,
    '[':      _testBracket,
    // Generators
    seq:      _seq,
    sleep:    _sleep,
    date:     _date,
    // Filesystem
    mkdir:    _mkdir,
    rm:       _rm,
    ln:       _ln,
    touch:    _touch,
    cp:       _cp,
    mv:       _mv,
    stat:     _stat,
    find:     _find,
    tree:     _tree,
    // Text wranglers: builtins-text.js (streaming)
    ...textBuiltins(),
    sed:      sedCmd,
    ...coreutilsBuiltins(),
    ...jobBuiltins(),
    ...varBuiltins(),
    // Disk / hash / encoding
    du:       _du,
    df:       _df,
    // pkg-spec §5: install / list / freeze / remove modules into /lib.
    pkg:      _pkg,
    // gcu-distributions: list / current / export / provision (Works host bridge).
    profile:  _profile,
    // "ed is the standard text editor." POSIX-ish, GNU-sanded defaults.
    ed:       runEd,
    // the op doc-projection: man pages + the queryable op registry, both from GEAS_OPS.
    man:      manCmd,
    op:       opCmd,
  }));
}

// ── individual builtins ──

async function _colon() { return 0; }

async function _echo(argv, ctx) {
  const args = argv.slice(1);
  let newline = true;
  let interpret = false;
  // `-n` no trailing newline; `-e` enable backslash interpretation
  // (bash default off); `-E` explicitly off. Flag combos like `-ne`
  // accepted. Anything else is treated as a positional argument.
  while (args.length && /^-[neE]+$/.test(args[0])) {
    if (args[0].includes('n')) newline = false;
    if (args[0].includes('e')) interpret = true;
    if (args[0].includes('E')) interpret = false;
    args.shift();
  }
  let text = args.join(' ');
  if (interpret) text = _printfBackslashArg(text);
  await ctx.stdout(text + (newline ? '\n' : ''));
  return 0;
}

async function _true() { return 0; }
async function _false() { return 1; }

async function _pwd(_argv, ctx) {
  await ctx.stdout((ctx.cwd || '/') + '\n');
  return 0;
}

async function _cd(argv, ctx) {
  let target = argv[1];
  if (!target || target === '~') {
    target = ctx.env.get('HOME') || '/';
  } else if (target === '-') {
    target = ctx.env.get('OLDPWD');
    if (!target) {
      await ctx.stderr('cd: OLDPWD not set\n');
      return 1;
    }
    await ctx.stdout(target + '\n');
  } else if (target.startsWith('~/')) {
    target = (ctx.env.get('HOME') || '') + target.slice(1);
  }
  // Make absolute via the existing cwd if needed.
  if (!target.startsWith('/')) {
    const base = ctx.cwd.endsWith('/') ? ctx.cwd : ctx.cwd + '/';
    target = base + target;
  }
  // Normalise simple `..` / `.` segments.
  target = _bNormalizePath(target);
  // Verify target exists if we have a VFS (otherwise trust the caller).
  if (ctx.vfs) {
    try {
      const st = await ctx.vfs.stat(target);
      if (st && st.type !== 'directory') {
        await ctx.stderr(`cd: not a directory: ${target}\n`);
        return 1;
      }
    } catch {
      await ctx.stderr(`cd: no such directory: ${target}\n`);
      return 1;
    }
  }
  ctx.env.set('OLDPWD', ctx.cwd);
  ctx.cwd = target;
  ctx.env.set('PWD', target);
  return 0;
}

async function _env(argv, ctx) {
  // `env` with no args lists the environment.
  // `env NAME=value... cmd args...` runs cmd with overlaid env (v0: just
  // sets in current env; no "run" semantics).
  const overlays = [];
  let i = 1;
  while (i < argv.length && /^[A-Za-z_][A-Za-z0-9_]*=/.test(argv[i])) {
    overlays.push(argv[i]);
    i++;
  }
  if (overlays.length === 0 && i >= argv.length) {
    // List.
    for (const [k, v] of ctx.env) {
      await ctx.stdout(`${k}=${v}\n`);
    }
    return 0;
  }
  // Apply overlays.
  for (const a of overlays) {
    const eq = a.indexOf('=');
    ctx.env.set(a.slice(0, eq), a.slice(eq + 1));
  }
  if (i < argv.length) {
    // env NAME=value cmd args… — run the remaining via the builtin lookup.
    const rest = argv.slice(i);
    const name = rest[0];
    if (ctx.builtins.has(name)) {
      return await ctx.builtins.get(name)(rest, ctx);
    }
    if (ctx.onCommand) {
      return await ctx.onCommand(name, rest, ctx);
    }
    await ctx.stderr(`env: ${name}: command not found\n`);
    return 127;
  }
  return 0;
}

async function _export(argv, ctx) {
  // `export NAME=value` — for v0 just sets in ctx.env (POSIX would mark
  // as "exportable to subprocesses"; we don't distinguish).
  // `export NAME` — marks an existing variable for export.
  // `export` (no args) — lists exported vars.
  if (argv.length === 1 || (argv.length === 2 && argv[1] === '-p')) {
    for (const k of [...ctx.env.keys()].sort()) await ctx.stdout(`export ${k}=${shellQuote(ctx.env.get(k))}\n`);
    return 0;
  }
  for (const a of argv.slice(1)) {
    const eq = a.indexOf('=');
    if (eq >= 0) {
      ctx.env.set(a.slice(0, eq), a.slice(eq + 1));
    } else {
      // export of existing var — already in env, no-op
    }
  }
  return 0;
}

async function _exit(argv, _ctx) {
  const code = argv[1] !== undefined ? Number(argv[1]) : 0;
  // Thrown signal; _execProgram catches and stops the script.
  throw { exitCode: Number.isFinite(code) ? (code & 0xff) : 0, _exit: true };
}

async function _ls(argv, ctx) {
  if (!ctx.vfs) {
    await ctx.stderr('ls: no VFS configured\n');
    return 1;
  }
  // Parse args. v0 supports `-l` (long format) and `-a` (show dotfiles).
  let longFmt = false, showHidden = false;
  const paths = [];
  for (const a of argv.slice(1)) {
    if (a.startsWith('-') && a.length > 1 && !a.startsWith('--')) {
      if (a.includes('l')) longFmt = true;
      if (a.includes('a')) showHidden = true;
      continue;
    }
    paths.push(a);
  }
  if (paths.length === 0) paths.push(ctx.cwd || '/');

  let anyError = 0;
  for (let p of paths) {
    const path = _bResolvePath(p, ctx);
    try {
      const st = await ctx.vfs.stat(path);
      if (st.type === 'file') {
        await ctx.stdout(p + '\n');
        continue;
      }
      const entries = await ctx.vfs.readdir(path);
      const names = entries
        .map(e => typeof e === 'string' ? e : e.name)
        .filter(n => showHidden || !n.startsWith('.'))
        .sort();
      if (longFmt) {
        for (const n of names) {
          let line = n;
          try {
            const childPath = path.endsWith('/') ? path + n : path + '/' + n;
            // lstat, so a symlink shows as one (`l … name -> target`), as Unix ls -l does
            const cst = ctx.vfs.lstat ? await ctx.vfs.lstat(childPath) : await ctx.vfs.stat(childPath);
            const flag = cst.type === 'directory' ? 'd' : cst.type === 'symlink' ? 'l' : '-';
            const size = cst.size ?? 0;
            let target = '';
            if (cst.type === 'symlink') { try { target = ' -> ' + (cst.target ?? await ctx.vfs.readlink(childPath)); } catch { /* a link we can't read: name only */ } }
            line = `${flag} ${String(size).padStart(8)}  ${n}${target}`;
          } catch { /* fall through with bare name */ }
          await ctx.stdout(line + '\n');
        }
      } else {
        for (const n of names) await ctx.stdout(n + '\n');
      }
    } catch (e) {
      await ctx.stderr(`ls: ${p}: ${e.message || 'cannot access'}\n`);
      anyError = 1;
    }
  }
  return anyError;
}

// `test` / `[` — POSIX conditional. v0 covers the common operators; full
// POSIX-spec eval (including `-a` / `-o` / parens) is on the roadmap.
async function _testBracket(argv, ctx) {
  // The `[` builtin requires the last arg to be `]`. Strip it then defer.
  if (argv[argv.length - 1] !== ']') {
    await ctx.stderr('[: missing `]\'\n');
    return 2;
  }
  return await _test(argv.slice(0, -1), ctx);
}

// POSIX test grammar (precedence low → high):
//
//   expr      := or-expr
//   or-expr   := and-expr ( '-o' and-expr )*
//   and-expr  := not-expr ( '-a' not-expr )*
//   not-expr  := '!' not-expr | atom
//   atom      := '(' expr ')' | unary-atom | binary-atom | nonempty-atom
//
// Recursive descent. The compiled predicate is a `(ctx) → Promise<bool>`
// that the outer _test runs once, then translates bool → exit code
// (0 = true, 1 = false, 2 = parse error).
const _TEST_UNARY_OPS = new Set([
  '-z', '-n', '-e', '-f', '-d', '-s', '-r', '-w', '-x', '-v',
]);
const _TEST_BINARY_OPS = new Set([
  '=', '==', '!=', '<', '>', '-eq', '-ne', '-lt', '-le', '-gt', '-ge',
]);

async function _test(argv, ctx) {
  const args = argv.slice(1);
  if (args.length === 0) return 1;
  // 1-arg fast path: true iff non-empty. Skipping the parser here lets
  // `[ ( ]` or `[ -a ]` etc. work as plain non-empty tests (POSIX-friendly
  // — single-arg test never invokes operator parsing).
  if (args.length === 1) return args[0].length > 0 ? 0 : 1;
  let predicate;
  try {
    predicate = _testCompile(args);
  } catch (e) {
    await ctx.stderr(`test: ${e.message}\n`);
    return 2;
  }
  try {
    const r = await predicate(ctx);
    return r ? 0 : 1;
  } catch (e) {
    await ctx.stderr(`test: ${e.message || e}\n`);
    return 2;
  }
}

function _testCompile(tokens) {
  const state = { tokens, i: 0 };
  const expr = _testParseOr(state);
  if (state.i !== tokens.length) {
    throw new Error(`unexpected token "${tokens[state.i]}"`);
  }
  return expr;
}

function _testParseOr(state) {
  let left = _testParseAnd(state);
  while (state.tokens[state.i] === '-o') {
    state.i++;
    const right = _testParseAnd(state);
    const l = left, r = right;
    left = async (ctx) => (await l(ctx)) || (await r(ctx));
  }
  return left;
}

function _testParseAnd(state) {
  let left = _testParseNot(state);
  while (state.tokens[state.i] === '-a') {
    state.i++;
    const right = _testParseNot(state);
    const l = left, r = right;
    left = async (ctx) => (await l(ctx)) && (await r(ctx));
  }
  return left;
}

function _testParseNot(state) {
  if (state.tokens[state.i] === '!') {
    state.i++;
    const inner = _testParseNot(state);
    return async (ctx) => !(await inner(ctx));
  }
  return _testParseAtom(state);
}

function _testParseAtom(state) {
  const t = state.tokens[state.i];
  if (t === undefined) throw new Error('missing operand');
  if (t === '(') {
    state.i++;
    const inner = _testParseOr(state);
    if (state.tokens[state.i] !== ')') throw new Error("missing ')'");
    state.i++;
    return inner;
  }
  // 3-arg binary atom: lookahead at i+1.
  const next = state.tokens[state.i + 1];
  if (next !== undefined && _TEST_BINARY_OPS.has(next)) {
    const a = state.tokens[state.i];
    const op = state.tokens[state.i + 1];
    const b = state.tokens[state.i + 2];
    if (b === undefined) throw new Error(`${op}: missing right operand`);
    state.i += 3;
    return async (ctx) => (await _testBinary(a, op, b, ctx)) === 0;
  }
  // 2-arg unary atom.
  if (_TEST_UNARY_OPS.has(t)) {
    const op = state.tokens[state.i];
    const val = state.tokens[state.i + 1];
    if (val === undefined) throw new Error(`${op}: missing argument`);
    state.i += 2;
    return async (ctx) => (await _testUnary(op, val, ctx)) === 0;
  }
  // 1-arg atom: true iff non-empty. Consumes one token regardless of
  // its content (so a bare `X` or `Y` inside a larger expr works).
  state.i++;
  return async () => t.length > 0;
}

async function _testUnary(op, val, ctx) {
  if (op === '!') return val.length === 0 ? 0 : 1;   // ! VAL — true iff VAL is empty
  return await condUnary(op, val, ctx);
}

async function _testBinary(a, op, b, _ctx) {
  switch (op) {
    case '=': case '==': return a === b ? 0 : 1;
    case '<':   return a < b ? 0 : 1;
    case '>':   return a > b ? 0 : 1;
    case '!=':  return a !== b ? 0 : 1;
    case '-eq': return _num(a) === _num(b) ? 0 : 1;
    case '-ne': return _num(a) !== _num(b) ? 0 : 1;
    case '-lt': return _num(a) <   _num(b) ? 0 : 1;
    case '-le': return _num(a) <=  _num(b) ? 0 : 1;
    case '-gt': return _num(a) >   _num(b) ? 0 : 1;
    case '-ge': return _num(a) >=  _num(b) ? 0 : 1;
  }
  return 2;
}

function _num(x) { return Number(x); }

// ── helpers ──

function _bResolvePath(p, ctx) {
  if (p.startsWith('/')) return _bNormalizePath(p);
  const base = ctx.cwd && ctx.cwd.endsWith('/') ? ctx.cwd : (ctx.cwd || '/') + '/';
  return _bNormalizePath(base + p);
}

function _bNormalizePath(p) {
  const parts = p.split('/');
  const stack = [];
  for (const seg of parts) {
    if (seg === '' || seg === '.') continue;
    if (seg === '..') { if (stack.length) stack.pop(); continue; }
    stack.push(seg);
  }
  return '/' + stack.join('/');
}

// Argv option parsing helper. Handles `-abc` (combined short flags),
// `-n VALUE` (option arg), `--` (end of options), `-` (stdin placeholder
// kept as a positional). Returns { opts, positionals }.
function _bParseArgs(argv, spec) {
  const opts = {};
  const positionals = [];
  for (const key of Object.keys(spec)) {
    opts[key] = spec[key].default ?? (spec[key].arg ? null : false);
  }
  let i = 1;
  while (i < argv.length) {
    const a = argv[i];
    if (a === '--') { positionals.push(...argv.slice(i + 1)); break; }
    if (a === '-' || !a.startsWith('-') || a.length === 1) {
      positionals.push(a);
      i++;
      continue;
    }
    // Multi-char short cluster: split each.
    const cluster = a.slice(1);
    let consumedNext = false;
    for (let k = 0; k < cluster.length; k++) {
      const ch = cluster[k];
      const matched = Object.keys(spec).find(name => spec[name].short === ch);
      if (!matched) {
        // Unknown flag — let the caller decide. Mark as positional and stop.
        positionals.push('-' + cluster.slice(k));
        break;
      }
      if (spec[matched].arg) {
        // Take the rest of the cluster as the value, or the next argv.
        const rest = cluster.slice(k + 1);
        if (rest.length > 0) { opts[matched] = rest; }
        else { opts[matched] = argv[i + 1]; consumedNext = true; }
        break;
      }
      opts[matched] = true;
    }
    i += consumedNext ? 2 : 1;
  }
  return { opts, positionals };
}

// ── filesystem builtins ──

async function _mkdir(argv, ctx) {
  if (!ctx.vfs) { await ctx.stderr('mkdir: no VFS configured\n'); return 1; }
  const { opts, positionals } = _bParseArgs(argv, { p: { short: 'p' } });
  if (positionals.length === 0) {
    await ctx.stderr('mkdir: missing operand\n');
    return 1;
  }
  let anyError = 0;
  for (const p of positionals) {
    const path = _bResolvePath(p, ctx);
    try {
      await ctx.vfs.mkdir(path, opts.p ? { recursive: true } : undefined);
    } catch (e) {
      await ctx.stderr(`mkdir: ${p}: ${e.message || 'cannot create'}\n`);
      anyError = 1;
    }
  }
  return anyError;
}

// ln -s TARGET LINK   — a symbolic link (TARGET is stored as given, so a
//                       relative target resolves from the link's directory).
// ln -s TARGET DIR    — the link is DIR/basename(TARGET).
// Hard links aren't a VFS notion: plain `ln` says so.
async function _ln(argv, ctx) {
  if (!ctx.vfs) { await ctx.stderr('ln: no VFS configured\n'); return 1; }
  const { opts, positionals } = _bParseArgs(argv, { s: { short: 's' }, f: { short: 'f' } });
  if (!opts.s) { await ctx.stderr('ln: only symbolic links (ln -s TARGET LINK)\n'); return 1; }
  if (positionals.length !== 2) { await ctx.stderr('ln: usage: ln -s TARGET LINK\n'); return 1; }
  const [target, linkArg] = positionals;
  let link = _bResolvePath(linkArg, ctx);
  try {
    const st = await ctx.vfs.stat(link).catch(() => null);
    if (st && st.type === 'directory') link = (link.endsWith('/') ? link : link + '/') + target.replace(/\/+$/, '').split('/').pop();
    if (opts.f) { try { await ctx.vfs.unlink(link); } catch { /* nothing there */ } }
    await ctx.vfs.symlink(target, link);
    return 0;
  } catch (e) {
    await ctx.stderr(`ln: ${linkArg}: ${e.message || 'cannot link'}\n`);
    return 1;
  }
}

async function _rm(argv, ctx) {
  if (!ctx.vfs) { await ctx.stderr('rm: no VFS configured\n'); return 1; }
  const { opts, positionals } = _bParseArgs(argv, {
    r: { short: 'r' }, f: { short: 'f' },
  });
  // POSIX combines -R into -r; bash accepts both. We honour either bit.
  const recursive = opts.r;
  const force = opts.f;
  if (positionals.length === 0 && !force) {
    await ctx.stderr('rm: missing operand\n');
    return 1;
  }
  let anyError = 0;
  for (const p of positionals) {
    const path = _bResolvePath(p, ctx);
    try {
      const st = await ctx.vfs.stat(path);
      if (st.type === 'directory') {
        if (!recursive) {
          await ctx.stderr(`rm: ${p}: is a directory\n`);
          anyError = 1;
          continue;
        }
        // Recursive delete: the VFS's own rm when it has one (a backend may
        // remove a subtree natively — one op, or one that keeps its own
        // rules, like a view over a data model), else walk entries, unlink
        // files, rmdir folders.
        if (typeof ctx.vfs.rm === 'function') await ctx.vfs.rm(path, { recursive: true });
        else await _rmRecursive(ctx.vfs, path);
      } else {
        await ctx.vfs.unlink(path);
      }
    } catch (e) {
      if (!force) {
        await ctx.stderr(`rm: ${p}: ${e.message || 'cannot remove'}\n`);
        anyError = 1;
      }
    }
  }
  return anyError;
}

async function _rmRecursive(vfs, dir) {
  const entries = await vfs.readdir(dir);
  for (const e of entries) {
    const name = typeof e === 'string' ? e : e.name;
    const child = dir.endsWith('/') ? dir + name : dir + '/' + name;
    const st = await vfs.stat(child);
    if (st.type === 'directory') await _rmRecursive(vfs, child);
    else await vfs.unlink(child);
  }
  await vfs.rmdir(dir);
}

// ── cp / mv / stat — thin wrappers over the VFS surface ──
//
// cp [-r] SRC... DST
//   Single SRC, DST is file → copy SRC's bytes to DST (overwrite ok).
//   Multiple SRC or DST is a directory → copy each SRC into DST/<basename>.
//   -r recurses through directory sources, recreating the tree.
//
// mv SRC... DST
//   Same destination rules as cp. Uses vfs.rename when source and dest
//   resolve to the same backend; falls back to copy-then-unlink across
//   backends (the VFS layer typically handles this transparently when
//   you call rename, so we lean on that and fall back only on error).
//
// stat PATH...
//   Prints type, size, and path. Default format is one line per file.
async function _cp(argv, ctx) {
  if (!ctx.vfs) { await ctx.stderr('cp: no VFS configured\n'); return 1; }
  const { opts, positionals } = _bParseArgs(argv, {
    r: { short: 'r' }, R: { short: 'R' }, f: { short: 'f' },
  });
  const recursive = opts.r || opts.R;
  if (positionals.length < 2) {
    await ctx.stderr('cp: missing operand (need SRC... DST)\n');
    return 1;
  }
  const dst = positionals[positionals.length - 1];
  const srcs = positionals.slice(0, -1);
  const dstPath = _bResolvePath(dst, ctx);
  let dstIsDir = false;
  try {
    const st = await ctx.vfs.stat(dstPath);
    dstIsDir = st.type === 'directory';
  } catch { /* dst doesn't exist; treat as a file target if single src */ }
  if (srcs.length > 1 && !dstIsDir) {
    await ctx.stderr(`cp: ${dst}: not a directory (need multi-source destination)\n`);
    return 1;
  }
  let anyError = 0;
  for (const src of srcs) {
    const srcPath = _bResolvePath(src, ctx);
    const target = dstIsDir
      ? _bJoinPath(dstPath, _bBasename(srcPath))
      : dstPath;
    try {
      await _cpEntry(ctx, srcPath, target, recursive);
    } catch (e) {
      await ctx.stderr(`cp: ${src}: ${e.message || 'cannot copy'}\n`);
      anyError = 1;
    }
  }
  return anyError;
}

async function _cpEntry(ctx, srcPath, dstPath, recursive) {
  const st = await ctx.vfs.stat(srcPath);
  if (st.type === 'directory') {
    if (!recursive) throw new Error('is a directory (use -r)');
    await ctx.vfs.mkdir(dstPath, { recursive: true });
    const entries = await ctx.vfs.readdir(srcPath);
    for (const e of entries) {
      const name = typeof e === 'string' ? e : e.name;
      await _cpEntry(ctx, _bJoinPath(srcPath, name), _bJoinPath(dstPath, name), recursive);
    }
    return;
  }
  // File: copy bytes. Try binary first, fall back to text if the
  // backend doesn't support a raw binary read (some don't).
  let content;
  try {
    content = await ctx.vfs.readFile(srcPath);
  } catch {
    content = await ctx.vfs.readFile(srcPath, 'text');
  }
  await ctx.vfs.writeFile(dstPath, content);
}

async function _mv(argv, ctx) {
  if (!ctx.vfs) { await ctx.stderr('mv: no VFS configured\n'); return 1; }
  const { positionals } = _bParseArgs(argv, {
    f: { short: 'f' }, n: { short: 'n' },
  });
  if (positionals.length < 2) {
    await ctx.stderr('mv: missing operand (need SRC... DST)\n');
    return 1;
  }
  const dst = positionals[positionals.length - 1];
  const srcs = positionals.slice(0, -1);
  const dstPath = _bResolvePath(dst, ctx);
  let dstIsDir = false;
  try {
    const st = await ctx.vfs.stat(dstPath);
    dstIsDir = st.type === 'directory';
  } catch { /* dst doesn't exist */ }
  if (srcs.length > 1 && !dstIsDir) {
    await ctx.stderr(`mv: ${dst}: not a directory (need multi-source destination)\n`);
    return 1;
  }
  let anyError = 0;
  for (const src of srcs) {
    const srcPath = _bResolvePath(src, ctx);
    const target = dstIsDir
      ? _bJoinPath(dstPath, _bBasename(srcPath))
      : dstPath;
    try {
      // VFS.rename handles same-backend moves natively and may also
      // handle cross-backend (some implementations do copy+unlink
      // internally). If it fails, fall back to recursive copy + remove.
      try {
        await ctx.vfs.rename(srcPath, target);
        continue;
      } catch { /* fall through to copy+unlink */ }
      await _cpEntry(ctx, srcPath, target, /*recursive*/ true);
      // Unlink source (recursive for directories).
      const st = await ctx.vfs.stat(srcPath);
      if (st.type === 'directory') await _rmRecursive(ctx.vfs, srcPath);
      else await ctx.vfs.unlink(srcPath);
    } catch (e) {
      await ctx.stderr(`mv: ${src}: ${e.message || 'cannot move'}\n`);
      anyError = 1;
    }
  }
  return anyError;
}

async function _stat(argv, ctx) {
  if (!ctx.vfs) { await ctx.stderr('stat: no VFS configured\n'); return 1; }
  const { opts, positionals } = _bParseArgs(argv, {
    c: { short: 'c', arg: true }, // -c FORMAT: a stripped-down strftime-like spec
  });
  if (positionals.length === 0) {
    await ctx.stderr('stat: missing operand\n');
    return 1;
  }
  let anyError = 0;
  for (const p of positionals) {
    const path = _bResolvePath(p, ctx);
    try {
      const st = await ctx.vfs.stat(path);
      const line = opts.c
        ? _statFormat(opts.c, st, p)
        : _statDefault(st, p);
      await ctx.stdout(line + '\n');
    } catch (e) {
      await ctx.stderr(`stat: ${p}: ${e.message || 'cannot stat'}\n`);
      anyError = 1;
    }
  }
  return anyError;
}

function _statDefault(st, displayPath) {
  // GNU stat prints a multi-line block; we use a single-line shape
  // that's friendlier to shell pipelines (still parseable). Format:
  //   "<type> <size> <path>"
  // type is one of 'file', 'directory', 'link' (when VFS exposes it).
  const type = st.type || 'unknown';
  const size = st.size ?? 0;
  return `${type.padEnd(9)} ${String(size).padStart(10)}  ${displayPath}`;
}

function _statFormat(fmt, st, displayPath) {
  // POSIX-ish format codes — a subset of GNU's `stat -c`:
  //   %n  filename
  //   %s  size in bytes
  //   %F  type ("regular file", "directory", ...)
  //   %y  mtime (when VFS exposes it; falls back to '-')
  //   %%  literal %
  return fmt.replace(/%./g, (m) => {
    switch (m) {
      case '%n': return displayPath;
      case '%s': return String(st.size ?? 0);
      case '%F': return st.type === 'directory' ? 'directory'
                       : st.type === 'file'      ? 'regular file'
                       : (st.type || 'unknown');
      case '%y': return st.mtime ?? '-';
      case '%%': return '%';
      default:   return m;
    }
  });
}

function _bJoinPath(a, b) {
  return a.endsWith('/') ? a + b : a + '/' + b;
}

function _bBasename(p) {
  const i = p.lastIndexOf('/');
  return i < 0 ? p : p.slice(i + 1);
}

// ── find — recursive directory walk with predicates ──
//
// find [PATH...] [EXPR...]
//
// Walks each PATH (default: cwd), evaluates EXPR against every entry,
// prints matches one per line. Supported predicates:
//
//   -name PAT       basename glob (* ? [...])
//   -path PAT       full-path glob
//   -iname PAT      case-insensitive -name
//   -type f|d       file vs directory
//   -maxdepth N     don't descend beyond N levels (PATH itself is depth 0)
//   -mindepth N     skip entries shallower than N
//   -size [+-]N[ckMG]  size comparison (c=bytes, k=KiB, M=MiB, G=GiB; default c)
//   -empty          shorthand for `( -type f -size 0c ) -or ( -type d -empty-dir )`
//                   (v0: only the file case; empty directories not detected)
//   -print          explicit print (default action)
//   -print0         null-separated output (-exec scripts love it)
//
// Logical combinators (precedence: ! > -and > -or; -and is implicit):
//
//   ! EXPR | -not EXPR
//   EXPR -and EXPR | EXPR EXPR
//   EXPR -or EXPR
//   ( EXPR )       (each paren needs to be its own argv element)
//
// Notable v0 omissions: -exec, -execdir, -prune, -newer/-mtime, -user,
// regex predicates beyond glob. These are sized-by-need additions.
async function _find(argv, ctx) {
  if (!ctx.vfs) { await ctx.stderr('find: no VFS configured\n'); return 1; }
  // Split argv into start paths + predicate tokens. POSIX: paths come
  // first, predicates start at the first arg beginning with `-`, `!`,
  // `(`, or matching a known token. (We keep it simple — assume the
  // first arg starting with `-`/`!`/`(`/`,` is the predicate start.)
  const args = argv.slice(1);
  const paths = [];
  let predStart = 0;
  while (predStart < args.length) {
    const a = args[predStart];
    if (a.startsWith('-') || a === '!' || a === '(' || a === ')' || a === ',') break;
    paths.push(a);
    predStart++;
  }
  if (paths.length === 0) paths.push('.');
  const predTokens = args.slice(predStart);
  let predicate;
  try {
    predicate = _findCompile(predTokens);
  } catch (e) {
    await ctx.stderr(`find: ${e.message}\n`);
    return 1;
  }
  const sep = predicate.print0 ? '\0' : '\n';
  let anyError = 0;
  for (const startPath of paths) {
    const abs = _bResolvePath(startPath, ctx);
    try {
      const st = await ctx.vfs.stat(abs);
      await _findWalk({
        absPath: abs,
        displayPath: startPath,
        type: st.type,
        size: st.size ?? 0,
        depth: 0,
      }, predicate, ctx, sep);
    } catch (e) {
      await ctx.stderr(`find: ${startPath}: ${e.message || 'cannot access'}\n`);
      anyError = 1;
    }
  }
  return anyError;
}

async function _findWalk(entry, predicate, ctx, sep) {
  // Apply predicate to this entry. The compiled predicate is a function:
  //   (entry) => { match: bool, print: bool }
  // When `print` is true (explicit -print/-print0 in the expr, or the
  // default action because no print-equivalent appeared), we emit the
  // path. We do this BEFORE descending so directory output matches
  // POSIX find pre-order traversal.
  if (entry.depth >= predicate.minDepth) {
    const r = predicate.fn(entry);
    if (r) {
      await ctx.stdout(entry.displayPath + sep);
    }
  }
  if (entry.type !== 'directory') return;
  if (predicate.maxDepth >= 0 && entry.depth >= predicate.maxDepth) return;
  let names;
  try {
    const entries = await ctx.vfs.readdir(entry.absPath);
    names = entries.map(e => typeof e === 'string' ? e : e.name).sort();
  } catch {
    return;
  }
  for (const name of names) {
    const childAbs = entry.absPath.endsWith('/') ? entry.absPath + name : entry.absPath + '/' + name;
    const childDisp = entry.displayPath.endsWith('/') ? entry.displayPath + name : entry.displayPath + '/' + name;
    let stat;
    try { stat = await ctx.vfs.stat(childAbs); }
    catch { continue; }
    await _findWalk({
      absPath: childAbs,
      displayPath: childDisp,
      type: stat.type,
      size: stat.size ?? 0,
      depth: entry.depth + 1,
    }, predicate, ctx, sep);
  }
}

// Compile a predicate-token list into { fn, maxDepth, minDepth, print0 }.
// fn(entry) returns true iff the entry should be printed. maxDepth/
// minDepth/print0 are pulled out of the token stream rather than
// being encoded in fn — depth gates traversal, separators format output.
// An empty token list matches everything (POSIX `find .` behaviour).
function _findCompile(tokens) {
  const state = { tokens, i: 0, maxDepth: -1, minDepth: 0, print0: false };
  if (tokens.length === 0) {
    return { fn: () => true, maxDepth: -1, minDepth: 0, print0: false };
  }
  const fn = _findParseOr(state);
  if (state.i !== state.tokens.length) {
    throw new Error(`unexpected token "${state.tokens[state.i]}"`);
  }
  return {
    fn,
    maxDepth: state.maxDepth,
    minDepth: state.minDepth,
    print0: state.print0,
  };
}

// Grammar (recursive descent):
//   or   := and ( -or and )*
//   and  := not ( ( -and | <implicit> ) not )*
//   not  := ( '!' | -not ) not | primary
//   primary := '(' or ')' | predicate | action
function _findParseOr(s) {
  let left = _findParseAnd(s);
  while (s.i < s.tokens.length && (s.tokens[s.i] === '-or' || s.tokens[s.i] === '-o')) {
    s.i++;
    const right = _findParseAnd(s);
    const l = left, r = right;
    left = (e) => l(e) || r(e);
  }
  return left;
}

function _findParseAnd(s) {
  let left = _findParseNot(s);
  while (s.i < s.tokens.length) {
    const t = s.tokens[s.i];
    if (t === '-or' || t === '-o' || t === ')' || t === ',') break;
    if (t === '-and' || t === '-a') s.i++;
    const right = _findParseNot(s);
    const l = left, r = right;
    left = (e) => l(e) && r(e);
  }
  return left;
}

function _findParseNot(s) {
  const t = s.tokens[s.i];
  if (t === '!' || t === '-not') {
    s.i++;
    const inner = _findParseNot(s);
    return (e) => !inner(e);
  }
  return _findParsePrimary(s);
}

function _findParsePrimary(s) {
  const t = s.tokens[s.i];
  if (t === undefined) throw new Error('unexpected end of expression');
  if (t === '(') {
    s.i++;
    const inner = _findParseOr(s);
    if (s.tokens[s.i] !== ')') throw new Error("missing ')'");
    s.i++;
    return inner;
  }
  // Predicates & actions: each consumes its tokens and returns a
  // matcher. Actions set s.hadPrint when relevant.
  switch (t) {
    case '-name': {
      const pat = s.tokens[++s.i]; s.i++;
      const re = _findGlobToRe(pat, false);
      return (e) => re.test(_basename(e.displayPath));
    }
    case '-iname': {
      const pat = s.tokens[++s.i]; s.i++;
      const re = _findGlobToRe(pat, true);
      return (e) => re.test(_basename(e.displayPath));
    }
    case '-path': case '-wholename': {
      const pat = s.tokens[++s.i]; s.i++;
      const re = _findGlobToRe(pat, false);
      return (e) => re.test(e.displayPath);
    }
    case '-type': {
      const tp = s.tokens[++s.i]; s.i++;
      return (e) => (tp === 'f' && e.type === 'file') || (tp === 'd' && e.type === 'directory');
    }
    case '-size': {
      const spec = s.tokens[++s.i]; s.i++;
      const cmp = _findCompileSize(spec);
      return (e) => cmp(e.size);
    }
    case '-empty': {
      s.i++;
      return (e) => e.type === 'file' && e.size === 0;
    }
    case '-maxdepth': {
      s.maxDepth = parseInt(s.tokens[++s.i], 10); s.i++;
      return () => true;
    }
    case '-mindepth': {
      s.minDepth = parseInt(s.tokens[++s.i], 10); s.i++;
      return () => true;
    }
    case '-print': {
      s.i++;
      return () => true;
    }
    case '-print0': {
      s.i++;
      s.print0 = true;
      return () => true;
    }
    case '-true': { s.i++; return () => true; }
    case '-false': { s.i++; return () => false; }
    default:
      throw new Error(`unknown predicate "${t}"`);
  }
}

function _basename(p) {
  const slash = p.lastIndexOf('/');
  return slash < 0 ? p : p.slice(slash + 1);
}

function _findGlobToRe(pattern, ignoreCase) {
  let re = '';
  for (let i = 0; i < pattern.length; i++) {
    const ch = pattern[i];
    if (ch === '*') re += '.*';
    else if (ch === '?') re += '.';
    else if (ch === '[') {
      const close = pattern.indexOf(']', i + 1);
      if (close < 0) { re += '\\['; }
      else {
        let cls = pattern.slice(i + 1, close);
        if (cls.startsWith('!') || cls.startsWith('^')) cls = '^' + cls.slice(1);
        re += '[' + cls + ']';
        i = close;
      }
    }
    else if ('.+^$(){}|\\'.includes(ch)) re += '\\' + ch;
    else re += ch;
  }
  return new RegExp('^' + re + '$', ignoreCase ? 'i' : '');
}

function _findCompileSize(spec) {
  // POSIX -size spec: [+-]N[bckwMG]. We honour c (bytes), k (KiB),
  // M (MiB), G (GiB). Defaults to 512-byte blocks per POSIX, but we
  // diverge: default unit is bytes — matches everyone's mental model.
  const m = String(spec).match(/^([+-])?(\d+)([ckMG]?)$/);
  if (!m) return () => false;
  const sign = m[1];
  const n = parseInt(m[2], 10);
  const unit = m[3] || 'c';
  const mult = unit === 'k' ? 1024 : unit === 'M' ? 1024 * 1024 : unit === 'G' ? 1024 * 1024 * 1024 : 1;
  const threshold = n * mult;
  if (sign === '+') return (sz) => sz > threshold;
  if (sign === '-') return (sz) => sz < threshold;
  return (sz) => sz === threshold;
}

// tree — list contents of a directory in a tree-like, box-drawn format.
// Flags: `-L N` depth limit, `-a` show dotfiles, `-d` directories only,
// `--noreport` suppress the trailing summary. Multiple roots are walked
// in turn. The summary counts only directories *encountered while walking*
// (excludes the root, matching real `tree`).
async function _tree(argv, ctx) {
  if (!ctx.vfs) { await ctx.stderr('tree: no VFS configured\n'); return 1; }

  let maxDepth = Infinity, showHidden = false, dirsOnly = false, noReport = false;
  const paths = [];
  const args = argv.slice(1);
  for (let i = 0; i < args.length; i++) {
    const a = args[i];
    if (a === '-L' || a === '--level') {
      const n = parseInt(args[++i], 10);
      if (!Number.isFinite(n) || n < 1) {
        await ctx.stderr(`tree: invalid level: ${args[i]}\n`);
        return 1;
      }
      maxDepth = n;
    } else if (a === '--noreport') {
      noReport = true;
    } else if (a.startsWith('-') && a.length > 1 && !a.startsWith('--')) {
      // Short flag cluster: -a, -d, -da, -ad, etc.
      for (const ch of a.slice(1)) {
        if (ch === 'a') showHidden = true;
        else if (ch === 'd') dirsOnly = true;
        else {
          await ctx.stderr(`tree: unknown option: -${ch}\n`);
          return 1;
        }
      }
    } else {
      paths.push(a);
    }
  }
  if (paths.length === 0) paths.push('.');

  let dirCount = 0, fileCount = 0;

  async function walk(dir, prefix, depth) {
    if (depth > maxDepth) return;
    let entries;
    try { entries = await ctx.vfs.readdir(dir, { stat: true }); }
    catch (e) {
      await ctx.stderr(`tree: ${dir}: ${e.message || 'cannot read'}\n`);
      return;
    }
    entries = entries
      .map((e) => typeof e === 'string' ? { name: e, type: 'file' } : e)
      .filter((e) => showHidden || !e.name.startsWith('.'))
      .filter((e) => !dirsOnly || e.type === 'directory')
      .sort((a, b) => a.name.localeCompare(b.name));
    for (let i = 0; i < entries.length; i++) {
      const e = entries[i];
      const last = (i === entries.length - 1);
      const branch = last ? '└── ' : '├── ';
      const slash = e.type === 'directory' ? '/' : '';
      await ctx.stdout(prefix + branch + e.name + slash + '\n');
      if (e.type === 'directory') {
        dirCount++;
        const childPath = dir === '/' ? '/' + e.name : dir + '/' + e.name;
        await walk(childPath, prefix + (last ? '    ' : '│   '), depth + 1);
      } else {
        fileCount++;
      }
    }
  }

  for (const p of paths) {
    const abs = _bResolvePath(p, ctx);
    try {
      const st = await ctx.vfs.stat(abs);
      await ctx.stdout(p + '\n');
      if (st.type === 'directory') await walk(abs, '', 1);
      else fileCount++;
    } catch (e) {
      await ctx.stderr(`tree: ${p}: ${e.message || 'cannot access'}\n`);
      return 1;
    }
  }

  if (!noReport) {
    const dPlural = dirCount === 1 ? 'directory' : 'directories';
    const fPlural = fileCount === 1 ? 'file' : 'files';
    await ctx.stdout(`\n${dirCount} ${dPlural}, ${fileCount} ${fPlural}\n`);
  }
  return 0;
}

async function _touch(argv, ctx) {
  if (!ctx.vfs) { await ctx.stderr('touch: no VFS configured\n'); return 1; }
  const { positionals } = _bParseArgs(argv, { c: { short: 'c' } });
  if (positionals.length === 0) {
    await ctx.stderr('touch: missing operand\n');
    return 1;
  }
  let anyError = 0;
  for (const p of positionals) {
    const path = _bResolvePath(p, ctx);
    try {
      try { await ctx.vfs.stat(path); /* exists — POSIX would update mtime; v0 no-op */ }
      catch { await ctx.vfs.writeFile(path, ''); }
    } catch (e) {
      await ctx.stderr(`touch: ${p}: ${e.message || 'cannot touch'}\n`);
      anyError = 1;
    }
  }
  return anyError;
}

// ── text wranglers ──

// ── set — shell options ──
//
// POSIX set covers two responsibilities: flipping shell options (`-e` /
// `-u` / `-o pipefail` / …) and rewriting the positional parameters
// (`set -- a b c` makes `$1=a $2=b $3=c`). With no arguments, lists
// environment variables (the POSIX behaviour; bash also includes shell
// variables — close enough for v0).
async function _set(argv, ctx) {
  if (!ctx.options) ctx.options = { errexit: false, nounset: false, pipefail: false, xtrace: false };
  const knownLong = { errexit: 'errexit', nounset: 'nounset', pipefail: 'pipefail', xtrace: 'xtrace' };
  const knownShort = { e: 'errexit', u: 'nounset', x: 'xtrace' };
  let i = 1;
  let resetPositional = false;
  while (i < argv.length) {
    const a = argv[i];
    if (a === '--') { i++; resetPositional = true; break; }
    if (a === '-' || a === '+') { i++; continue; }
    if (a.startsWith('-o') || a.startsWith('+o')) {
      const off = a[0] === '+';
      let opt = a.length > 2 ? a.slice(2) : (argv[++i] || '');
      if (!opt) {
        // List: `set -o` prints each shell option's state.
        for (const k of Object.keys(knownLong)) {
          await ctx.stdout(`${k.padEnd(12)} ${ctx.options[k] ? 'on' : 'off'}\n`);
        }
        i++;
        continue;
      }
      if (!knownLong[opt]) {
        await ctx.stderr(`set: ${opt}: invalid option name\n`);
        return 2;
      }
      ctx.options[knownLong[opt]] = !off;
      i++;
      continue;
    }
    if ((a.startsWith('-') || a.startsWith('+')) && a.length > 1) {
      const off = a[0] === '+';
      for (let k = 1; k < a.length; k++) {
        const ch = a[k];
        if (!knownShort[ch]) {
          await ctx.stderr(`set: -${ch}: unknown option\n`);
          return 2;
        }
        ctx.options[knownShort[ch]] = !off;
      }
      i++;
      continue;
    }
    // First non-option argument: stop parsing flags and treat the rest
    // as positional parameters (POSIX-shape, even without an explicit `--`).
    resetPositional = true;
    break;
  }
  if (resetPositional) {
    ctx.positional = argv.slice(i);
    return 0;
  }
  if (argv.length === 1) {
    const keys = [...ctx.env.keys()].sort();
    for (const k of keys) await ctx.stdout(`${k}=${ctx.env.get(k)}\n`);
  }
  return 0;
}

// ── printf — POSIX format strings ──
//
// printf FORMAT [ARGS...]
//
// Supports %s %d %i %u %o %x %X %e %E %f %F %g %G %c %b %% — plus flags
// (- + space # 0), width (number), precision (.N). The format string is
// reused if there are extra args; if there are no specifiers in the
// format, it's printed once. Backslash escapes in the format are
// interpreted (\n \t \r \\ \a \b \f \v \xHH \0OOO).
async function _printf(argv, ctx) {
  if (argv.length < 2) {
    await ctx.stderr('printf: usage: printf format [arguments]\n');
    return 1;
  }
  const fmt = argv[1];
  const args = argv.slice(2);
  let out = '';
  let argIdx = 0;
  // Apply the format at least once. If specifiers consumed arguments and
  // more remain, reapply (POSIX "reuse" semantics). Guard against
  // formats with zero specifiers so we don't loop.
  let pass = 0;
  while (pass === 0 || argIdx < args.length) {
    const result = _printfApply(fmt, args, argIdx);
    out += result.text;
    pass++;
    if (result.consumed === 0) break;
    argIdx += result.consumed;
    if (pass > 10000) break; // belt-and-braces guard
  }
  await ctx.stdout(_printfBytes(out));
  return 0;
}

// An octal or hex escape is a BYTE, not a character: \303\251 is two bytes (é in
// UTF-8), not two Latin-1 characters. Escapes are carried through the text as code
// points U+10FF00 + byte and turned into raw bytes here; the rest is UTF-8.
const _PF_BYTE = 0x10FF00;
function _printfByte(n) { return String.fromCodePoint(_PF_BYTE + (n & 0xFF)); }
function _printfBytes(str) {
  const enc = new TextEncoder();
  const parts = [];
  let run = '';
  let raw = [];
  const flushRun = () => { if (run) { parts.push(enc.encode(run)); run = ''; } };
  const flushRaw = () => { if (raw.length) { parts.push(Uint8Array.from(raw)); raw = []; } };
  for (const ch of str) {
    const cp = ch.codePointAt(0);
    if (cp >= _PF_BYTE) { flushRun(); raw.push(cp - _PF_BYTE); }
    else { flushRaw(); run += ch; }
  }
  flushRun(); flushRaw();
  if (parts.length === 0) return '';
  if (parts.length === 1) return parts[0];
  let n = 0; for (const b of parts) n += b.length;
  const out = new Uint8Array(n);
  let o = 0;
  for (const b of parts) { out.set(b, o); o += b.length; }
  return out;
}

function _printfApply(fmt, args, startIdx) {
  let out = '';
  let consumed = 0;
  let hadSpecifier = false;
  let i = 0;
  while (i < fmt.length) {
    const c = fmt[i];
    if (c === '\\' && i + 1 < fmt.length) {
      const r = _printfReadEscape(fmt, i);
      out += r.text;
      i = r.next;
      continue;
    }
    if (c === '%') {
      const spec = _printfParseSpec(fmt, i);
      if (spec.literal) { out += '%'; i = spec.end; continue; }
      hadSpecifier = true;
      const arg = args[startIdx + consumed];
      consumed++;
      out += _printfFormat(spec, arg);
      i = spec.end;
      continue;
    }
    out += c;
    i++;
  }
  return { text: out, consumed: hadSpecifier ? consumed : 0 };
}

// inB: the escapes of %b's argument, where an octal byte is \0NNN; in the format
// itself it is \NNN (one to three digits), as in GNU printf.
function _printfReadEscape(fmt, i, inB = false) {
  const next = fmt[i + 1];
  if (!inB && /[0-7]/.test(next || '')) {
    let oct = '';
    let j = i + 1;
    while (oct.length < 3 && /[0-7]/.test(fmt[j] || '')) { oct += fmt[j]; j++; }
    return { text: _printfByte(parseInt(oct, 8)), next: j };
  }
  switch (next) {
    case 'n': return { text: '\n', next: i + 2 };
    case 't': return { text: '\t', next: i + 2 };
    case 'r': return { text: '\r', next: i + 2 };
    case '\\': return { text: '\\', next: i + 2 };
    case '"': return { text: '"', next: i + 2 };
    case "'": return { text: "'", next: i + 2 };
    case 'a': return { text: '\x07', next: i + 2 };
    case 'b': return { text: '\b', next: i + 2 };
    case 'f': return { text: '\f', next: i + 2 };
    case 'v': return { text: '\v', next: i + 2 };
    case '0': {
      let oct = '';
      let j = i + 2;
      while (oct.length < 3 && /[0-7]/.test(fmt[j] || '')) { oct += fmt[j]; j++; }
      return { text: _printfByte(parseInt(oct || '0', 8)), next: j };
    }
    case 'x': {
      let hex = '';
      let j = i + 2;
      while (hex.length < 2 && /[0-9a-fA-F]/.test(fmt[j] || '')) { hex += fmt[j]; j++; }
      if (hex.length === 0) return { text: '\\x', next: j };
      return { text: _printfByte(parseInt(hex, 16)), next: j };
    }
    default: return { text: '\\' + (next ?? ''), next: i + 2 };
  }
}

function _printfParseSpec(fmt, start) {
  let i = start + 1;
  if (fmt[i] === '%') return { literal: true, end: i + 1 };
  const flags = { left: false, plus: false, space: false, hash: false, zero: false };
  while (i < fmt.length && '-+ #0'.includes(fmt[i])) {
    if (fmt[i] === '-') flags.left = true;
    else if (fmt[i] === '+') flags.plus = true;
    else if (fmt[i] === ' ') flags.space = true;
    else if (fmt[i] === '#') flags.hash = true;
    else if (fmt[i] === '0') flags.zero = true;
    i++;
  }
  let width = -1;
  while (/[0-9]/.test(fmt[i] || '')) {
    width = width < 0 ? 0 : width;
    width = width * 10 + Number(fmt[i]);
    i++;
  }
  let precision = -1;
  if (fmt[i] === '.') {
    i++;
    precision = 0;
    while (/[0-9]/.test(fmt[i] || '')) {
      precision = precision * 10 + Number(fmt[i]);
      i++;
    }
  }
  const conv = fmt[i] || '';
  i++;
  return { literal: false, flags, width, precision, conv, end: i };
}

function _printfFormat(spec, rawArg) {
  const { flags, width, precision, conv } = spec;
  const arg = rawArg ?? '';
  let s;
  let isNumeric = true;
  switch (conv) {
    case 's': {
      s = String(arg);
      if (precision >= 0) s = s.slice(0, precision);
      isNumeric = false;
      break;
    }
    case 'b': {
      s = _printfBackslashArg(String(arg));
      if (precision >= 0) s = s.slice(0, precision);
      isNumeric = false;
      break;
    }
    case 'c': {
      s = String(arg).charAt(0);
      isNumeric = false;
      break;
    }
    case 'd': case 'i': {
      let n = parseInt(arg, 10);
      if (Number.isNaN(n)) n = 0;
      const neg = n < 0;
      let v = String(Math.abs(n));
      if (precision >= 0) v = v.padStart(precision, '0');
      if (neg) s = '-' + v;
      else if (flags.plus) s = '+' + v;
      else if (flags.space) s = ' ' + v;
      else s = v;
      break;
    }
    case 'u': {
      let n = parseInt(arg, 10);
      if (!Number.isFinite(n) || n < 0) n = 0;
      s = String(n);
      if (precision >= 0) s = s.padStart(precision, '0');
      break;
    }
    case 'o': {
      let n = parseInt(arg, 10);
      if (Number.isNaN(n)) n = 0;
      s = n.toString(8);
      if (flags.hash && s[0] !== '0') s = '0' + s;
      if (precision >= 0) s = s.padStart(precision, '0');
      break;
    }
    case 'x': case 'X': {
      let n = parseInt(arg, 10);
      if (Number.isNaN(n)) n = 0;
      s = n.toString(16);
      if (conv === 'X') s = s.toUpperCase();
      if (precision >= 0) s = s.padStart(precision, '0');
      if (flags.hash && n !== 0) s = (conv === 'X' ? '0X' : '0x') + s;
      break;
    }
    case 'e': case 'E': {
      let n = parseFloat(arg);
      if (Number.isNaN(n)) n = 0;
      const p = precision >= 0 ? precision : 6;
      s = n.toExponential(p);
      if (conv === 'E') s = s.toUpperCase();
      if (flags.plus && n >= 0) s = '+' + s;
      else if (flags.space && n >= 0) s = ' ' + s;
      break;
    }
    case 'f': case 'F': {
      let n = parseFloat(arg);
      if (Number.isNaN(n)) n = 0;
      const p = precision >= 0 ? precision : 6;
      s = n.toFixed(p);
      if (flags.plus && n >= 0) s = '+' + s;
      else if (flags.space && n >= 0) s = ' ' + s;
      break;
    }
    case 'g': case 'G': {
      let n = parseFloat(arg);
      if (Number.isNaN(n)) n = 0;
      const p = precision >= 0 ? (precision === 0 ? 1 : precision) : 6;
      s = n.toPrecision(p);
      if (conv === 'G') s = s.toUpperCase();
      break;
    }
    default: s = '%' + conv;
  }
  if (width > 0 && s.length < width) {
    const padCh = (flags.zero && !flags.left && isNumeric) ? '0' : ' ';
    if (flags.left) s = s.padEnd(width, ' ');
    else if (padCh === '0' && (s[0] === '-' || s[0] === '+' || s[0] === ' ')) {
      s = s[0] + s.slice(1).padStart(width - 1, '0');
    } else {
      s = s.padStart(width, padCh);
    }
  }
  return s;
}

function _printfBackslashArg(s) {
  let out = '';
  for (let i = 0; i < s.length; i++) {
    if (s[i] === '\\' && i + 1 < s.length) {
      const r = _printfReadEscape(s, i, true);
      out += r.text;
      i = r.next - 1;
    } else {
      out += s[i];
    }
  }
  return out;
}

// ── read — line input ──
//
// read [-r] [-p prompt] [-d delim] [-n nchars] [-s] [-t timeout] [VAR...]
//
// v0 reads a single line from ctx.stdin, splits on $IFS, and binds the
// resulting fields to the named variables (last var absorbs any trailing
// content). Without VARs, reads into $REPLY. `-r` skips backslash
// processing. `-p PROMPT` writes the prompt to stderr before reading.
// `-s`/`-n`/`-t`/`-d` are accepted for compatibility but not all honoured
// (they need an async input channel from the adapter — coming with the
// worker-side interactive read protocol).
async function _read(argv, ctx) {
  let raw = false, prompt = '';
  let nChars = -1;        // -n N: read at most N chars (default: full line)
  let delim = '\n';       // -d D: terminate on first char of D (bash uses D[0])
  let optS = false;       // -s: silent — passed to the interactive readLine hook
  let optT = null;        // -t SECONDS: timeout, also handled by the hook
  let i = 1;
  while (i < argv.length && argv[i].startsWith('-') && argv[i] !== '--' && argv[i].length > 1) {
    const flag = argv[i];
    if (flag === '-r') { raw = true; i++; continue; }
    if (flag === '-p') { prompt = argv[i + 1] ?? ''; i += 2; continue; }
    if (flag.startsWith('-p') && flag.length > 2) { prompt = flag.slice(2); i++; continue; }
    if (flag === '-s') { optS = true; i++; continue; }
    if (flag === '-n') {
      const n = parseInt(argv[i + 1], 10);
      if (!Number.isFinite(n) || n < 0) {
        await ctx.stderr(`read: -n: invalid count\n`);
        return 2;
      }
      nChars = n;
      i += 2;
      continue;
    }
    if (flag === '-d') {
      delim = argv[i + 1] ?? '\n';
      i += 2;
      continue;
    }
    if (flag === '-t') {
      const t = parseFloat(argv[i + 1]);
      if (!Number.isFinite(t) || t < 0) {
        await ctx.stderr(`read: -t: invalid timeout\n`);
        return 2;
      }
      optT = t;
      i += 2;
      continue;
    }
    if (flag === '--') { i++; break; }
    await ctx.stderr(`read: ${flag}: unknown option\n`);
    return 2;
  }
  const vars = argv.slice(i);
  const varNames = vars.length > 0 ? vars : ['REPLY'];
  // A stream (a pipe, `< file`): take one record off it and leave the rest
  // for the next `read` — or the next command — without reading ahead more
  // than a chunk. The reader lives on the stream (readerFor), so copies of ctx share it.
  if (typeof ctx.stdin !== 'string') {
    const reader = readerFor(ctx.stdin);
    if (await reader.empty()) {
      if (prompt) { try { await ctx.stderr(prompt); } catch { /* ignore */ } }
      return 1;
    }
    if (prompt) { try { await ctx.stderr(prompt); } catch { /* ignore */ } }
    const rec = nChars >= 0
      ? await reader.readChars(nChars)
      : await reader.readRecord(delim.length > 0 ? delim[0] : '');
    return await _readBindVars(rec ?? '', ctx, varNames, raw);
  }
  // No stdin queued? Fall through to the interactive `readLine` hook
  // if the host wired one up — that's the path the worker shim uses
  // to bridge to the adapter's line editor (prompt, echo, backspace).
  // Without a hook, EOF is the only answer.
  if (ctx.stdin.length === 0) {
    if (typeof ctx.readLine !== 'function') {
      // Show prompt before reporting EOF — matches bash's `read -p P`
      // shape, which prints the prompt unconditionally.
      if (prompt) {
        try { await ctx.stderr(prompt); } catch { /* ignore */ }
      }
      return 1;
    }
    let res;
    try {
      res = await ctx.readLine({
        prompt,
        silent: optS,
        nChars: nChars >= 0 ? nChars : null,
        delim: delim === '\n' ? null : delim,
        timeout: optT,
        raw,
      });
    } catch (e) {
      await ctx.stderr(`read: ${e.message || e}\n`);
      return 1;
    }
    if (!res || res.eof) return 1;
    if (res.timeout) return 142; // bash convention for -t timeout expiry
    const lineFromHost = typeof res.line === 'string' ? res.line : '';
    return await _readBindVars(lineFromHost, ctx, varNames, raw);
  }
  if (prompt) {
    try { await ctx.stderr(prompt); } catch { /* ignore */ }
  }
  // Consume one record from stdin. Mutate ctx.stdin so subsequent reads
  // in the same command context (e.g. `while read; do ...; done < file`)
  // continue from where we left off.
  let line;
  if (nChars >= 0) {
    // -n: read up to N characters, ignoring delim. nChars=0 reads
    // nothing but still returns 0 (consistent with bash).
    const take = Math.min(nChars, ctx.stdin.length);
    line = ctx.stdin.slice(0, take);
    ctx.stdin = ctx.stdin.slice(take);
  } else {
    // -d (default '\n'): terminate on first occurrence of delim[0].
    // Empty delim ('') means read everything until EOF.
    const ch = delim.length > 0 ? delim[0] : '';
    const idx = ch === '' ? -1 : ctx.stdin.indexOf(ch);
    if (idx < 0) {
      line = ctx.stdin;
      ctx.stdin = '';
    } else {
      line = ctx.stdin.slice(0, idx);
      ctx.stdin = ctx.stdin.slice(idx + 1);
    }
  }
  return await _readBindVars(line, ctx, varNames, raw);
}

// Apply the post-acquire processing common to both stdin-slice and
// interactive-readLine paths: optional backslash de-escape (skipped
// under -r), then IFS-aware splitting into var bindings.
async function _readBindVars(line, ctx, varNames, raw) {
  if (!raw) {
    let processed = '';
    for (let k = 0; k < line.length; k++) {
      if (line[k] === '\\' && k + 1 < line.length) {
        processed += line[k + 1];
        k++;
      } else {
        processed += line[k];
      }
    }
    line = processed;
  }
  const ifs = ctx.env.get('IFS') ?? ' \t\n';
  if (varNames.length === 1) {
    const trimmed = _readTrimIfsWs(line, ifs);
    ctx.env.set(varNames[0], trimmed);
  } else {
    const fields = _readSplitFields(line, ifs, varNames.length);
    for (let k = 0; k < varNames.length; k++) {
      ctx.env.set(varNames[k], fields[k] ?? '');
    }
  }
  return 0;
}

function _readTrimIfsWs(line, ifs) {
  const wsSet = new Set();
  for (const c of ifs) if (c === ' ' || c === '\t' || c === '\n') wsSet.add(c);
  if (wsSet.size === 0) return line;
  let start = 0, end = line.length;
  while (start < end && wsSet.has(line[start])) start++;
  while (end > start && wsSet.has(line[end - 1])) end--;
  return line.slice(start, end);
}

function _readSplitFields(line, ifs, maxFields) {
  const wsSet = new Set(), otherSet = new Set();
  for (const c of ifs) {
    if (c === ' ' || c === '\t' || c === '\n') wsSet.add(c);
    else otherSet.add(c);
  }
  const out = [];
  let i = 0;
  while (i < line.length && wsSet.has(line[i])) i++;
  let cur = '';
  while (i < line.length) {
    if (out.length === maxFields - 1) {
      cur = line.slice(i);
      // Trim trailing whitespace-IFS from the last absorbed field (POSIX read).
      if (wsSet.size > 0) {
        let end = cur.length;
        while (end > 0 && wsSet.has(cur[end - 1])) end--;
        cur = cur.slice(0, end);
      }
      out.push(cur);
      return out;
    }
    const c = line[i];
    if (wsSet.has(c)) {
      out.push(cur);
      cur = '';
      i++;
      while (i < line.length && wsSet.has(line[i])) i++;
      continue;
    }
    if (otherSet.has(c)) {
      out.push(cur);
      cur = '';
      i++;
      continue;
    }
    cur += c;
    i++;
  }
  if (cur || out.length < maxFields) out.push(cur);
  while (out.length < maxFields) out.push('');
  return out;
}

// ── eval / source / getopts — script-time builtins ──
//
// `eval` joins its args with spaces and re-parses+executes that string
// in the CURRENT shell context. Mutations to env / cwd / functions
// leak to the caller — that's the whole point. Re-parsing means the
// argument can contain pipes, redirects, control flow, etc.
//
// `source FILE [ARG...]` (and the POSIX `.` alias) reads FILE from
// the VFS and runs its contents in the current scope. Optional args
// after the filename become positional params for the duration of
// the source, then restore on return (mirroring how a function call
// scopes positional). Locals defined in the sourced file leak out
// unless declared `local` inside a function in that file.
async function _eval(argv, ctx) {
  if (argv.length < 2) return 0;
  const source = argv.slice(1).join(' ');
  const { parse } = await import('./parser.js');
  const { execute } = await import('./executor.js');
  const savedPropagate = ctx._propagateExit;
  ctx._propagateExit = true;
  try {
    const ast = parse(source, { aliases: ctx.aliases });
    const r = await execute(ast, ctx);
    return r.exitCode;
  } catch (e) {
    if (e && e._exit) throw e;
    if (e && e._return) throw e;
    await ctx.stderr(`eval: ${e.message || e}\n`);
    return 1;
  } finally {
    ctx._propagateExit = savedPropagate;
  }
}

async function _source(argv, ctx) {
  if (argv.length < 2) {
    await ctx.stderr('source: filename required\n');
    return 2;
  }
  if (!ctx.vfs) {
    await ctx.stderr('source: no VFS configured\n');
    return 1;
  }
  const file = argv[1];
  const path = _bResolvePath(file, ctx);
  let text;
  try {
    text = await ctx.vfs.readFile(path, 'text');
  } catch (e) {
    await ctx.stderr(`source: ${file}: ${e.message || 'cannot read'}\n`);
    return 1;
  }
  // Args after the filename rebind $1..$N for the duration. Save the
  // caller's positional, restore in finally so an early `return` or
  // `exit` from the sourced file still unwinds cleanly.
  const sourceArgs = argv.slice(2);
  const savedPositional = ctx.positional;
  const savedPropagate = ctx._propagateExit;
  if (sourceArgs.length > 0) ctx.positional = sourceArgs;
  ctx._propagateExit = true;
  const { parse } = await import('./parser.js');
  const { execute } = await import('./executor.js');
  let exitCode = 0;
  try {
    const ast = parse(text, { aliases: ctx.aliases });
    const r = await execute(ast, ctx);
    exitCode = r.exitCode;
  } catch (e) {
    if (e && e._exit) throw e;
    if (e && e._return) {
      exitCode = e.exitCode;
    } else {
      await ctx.stderr(`source: ${e.message || e}\n`);
      exitCode = 1;
    }
  } finally {
    ctx.positional = savedPositional;
    ctx._propagateExit = savedPropagate;
  }
  return exitCode;
}

// getopts OPTSTRING NAME [ARG...]
//
// POSIX flag-parsing helper for shell scripts. OPTSTRING is a letter
// per allowed flag (`a` = bare `-a`, `b:` = `-b ARG`). NAME receives
// the current flag letter; $OPTARG receives the value (when required);
// $OPTIND tracks the next position. Returns 0 while more options
// remain, 1 when done. Typical usage:
//
//   while getopts "n:v" opt; do
//     case "$opt" in
//       n) name=$OPTARG ;;
//       v) verbose=1 ;;
//       *) echo bad; exit 2 ;;
//     esac
//   done
//   shift $((OPTIND - 1))
//
// Args default to $@. State (OPTIND) persists in env between calls.
async function _getopts(argv, ctx) {
  if (argv.length < 3) {
    await ctx.stderr('getopts: usage: getopts optstring name [arg...]\n');
    return 2;
  }
  const optstring = argv[1];
  const name = argv[2];
  // Arg source: explicit > positional.
  const args = argv.length > 3 ? argv.slice(3) : (ctx.positional || []);
  // OPTIND is 1-based in POSIX.
  let optind = parseInt(ctx.env.get('OPTIND') || '1', 10);
  if (!Number.isFinite(optind) || optind < 1) optind = 1;
  const argIdx = optind - 1;
  if (argIdx >= args.length) return 1;
  const cur = args[argIdx];
  if (typeof cur !== 'string' || cur.length < 2 || cur[0] !== '-' || cur === '--') {
    if (cur === '--') ctx.env.set('OPTIND', String(optind + 1));
    return 1;
  }
  const ch = cur[1];
  // Find ch in optstring; treat leading ':' as silent-error mode (we accept it
  // but don't differentiate output styles).
  const silent = optstring.startsWith(':');
  const search = silent ? optstring.slice(1) : optstring;
  const pos = search.indexOf(ch);
  if (pos < 0 || ch === ':') {
    ctx.env.set(name, '?');
    ctx.env.set('OPTARG', ch);
    if (!silent) await ctx.stderr(`getopts: illegal option -- ${ch}\n`);
    ctx.env.set('OPTIND', String(optind + 1));
    return 0;
  }
  const takesArg = search[pos + 1] === ':';
  if (takesArg) {
    // Value can be glued (-nVAL) or in the next argv slot.
    if (cur.length > 2) {
      ctx.env.set('OPTARG', cur.slice(2));
      ctx.env.set(name, ch);
      ctx.env.set('OPTIND', String(optind + 1));
    } else if (argIdx + 1 < args.length) {
      ctx.env.set('OPTARG', args[argIdx + 1]);
      ctx.env.set(name, ch);
      ctx.env.set('OPTIND', String(optind + 2));
    } else {
      // Missing required arg.
      if (silent) {
        ctx.env.set(name, ':');
        ctx.env.set('OPTARG', ch);
      } else {
        await ctx.stderr(`getopts: option requires argument -- ${ch}\n`);
        ctx.env.set(name, '?');
        ctx.env.set('OPTARG', '');
      }
      ctx.env.set('OPTIND', String(optind + 1));
    }
    return 0;
  }
  // Bare flag. May be clustered (`-abc` = -a -b -c) but POSIX says each
  // call returns ONE letter; we handle clustering by consuming chars
  // from the same argv slot until exhausted, only advancing OPTIND
  // when the slot is done.
  if (cur.length > 2) {
    // More flags in this slot — strip the first char and put the rest back.
    args[argIdx] = '-' + cur.slice(2);
    // Note: this mutates the args array. For ctx.positional that's fine
    // (POSIX getopts canonically mutates the positional view).
  } else {
    ctx.env.set('OPTIND', String(optind + 1));
  }
  ctx.env.set(name, ch);
  ctx.env.set('OPTARG', '');
  return 0;
}

// ── local / return / shift — function-frame builtins ──
//
// local NAME[=value] ... — only valid inside a function. Shadows any
// caller binding of NAME for the duration of the current frame; on
// frame pop, the executor restores the prior value (or deletes the
// name if it was previously unset). `local NAME` without `=` keeps
// the existing visible value but still marks it for shadowed
// restoration (so the caller is insulated from later mutation).
async function _local(argv, ctx) {
  if (!ctx._localFrames || ctx._localFrames.length === 0) {
    await ctx.stderr('local: can only be used inside a function\n');
    return 1;
  }
  const frame = ctx._localFrames[ctx._localFrames.length - 1];
  let anyError = 0;
  for (const arg of argv.slice(1)) {
    const eq = arg.indexOf('=');
    const name = eq < 0 ? arg : arg.slice(0, eq);
    if (!/^[a-zA-Z_][a-zA-Z0-9_]*$/.test(name)) {
      await ctx.stderr(`local: ${name}: not a valid identifier\n`);
      anyError = 1;
      continue;
    }
    if (!frame.savedBindings.has(name)) {
      frame.savedBindings.set(name, ctx.env.has(name) ? ctx.env.get(name) : undefined);
    }
    if (eq >= 0) {
      ctx.env.set(name, arg.slice(eq + 1));
    } else if (!ctx.env.has(name)) {
      // `local NAME` with no = and no prior binding: initialize empty,
      // matching bash/dash. (POSIX is silent; this is the consensus.)
      ctx.env.set(name, '');
    }
  }
  return anyError;
}

// return [N] — exit the current function with status N (defaults to
// the last command's exit code). Outside a function, behaves as `exit`
// would (POSIX leaves this undefined; we follow bash's pragmatic shape).
async function _return(argv, ctx) {
  const raw = argv[1];
  const n = raw !== undefined ? Number(raw) : ctx.lastStatus;
  const code = Number.isFinite(n) ? (n & 0xff) : 0;
  // Outside any function frame, treat as exit (POSIX-undefined; bash
  // says "error", but exit-shape is more useful in scripts that get
  // sourced via `.`).
  if (!ctx._localFrames || ctx._localFrames.length === 0) {
    throw { exitCode: code, _exit: true };
  }
  throw { exitCode: code, _return: true };
}

// break [N] / continue [N] — leave (or go round) the Nth enclosing loop.
// The executor's loops catch the signal (executor.js _loopSignal). Outside a
// loop: bash's message, status 0.
function _loopCmd(kind) {
  return async (argv, ctx) => {
    const raw = argv[1] ?? '1';
    const n = /^\d+$/.test(raw) ? Number(raw) : NaN;
    if (!(n >= 1)) { await ctx.stderr(`${kind}: ${raw}: loop count out of range\n`); return 1; }
    const depth = ctx._loopDepth || 0;
    if (depth === 0) {
      await ctx.stderr(`${kind}: only meaningful in a 'for', 'while', or 'until' loop\n`);
      return 0;
    }
    throw { _geasLoop: kind, levels: Math.min(n, depth) };
  };
}

// shift [N] — drop the first N positional parameters (default 1).
// Returns 1 if N is larger than the current count (no shift performed),
// matching POSIX. Useful with `local x=$1; shift` to consume args.
async function _shift(argv, ctx) {
  const n = argv[1] !== undefined ? parseInt(argv[1], 10) : 1;
  if (!Number.isFinite(n) || n < 0) {
    await ctx.stderr('shift: invalid count\n');
    return 1;
  }
  const cur = ctx.positional || [];
  if (n > cur.length) return 1;
  ctx.positional = cur.slice(n);
  return 0;
}

// clear — wipe the terminal. VT100: ESC[2J clears the screen, ESC[H
// homes the cursor. Pure stdout — works on any terminal-shaped sink.
async function _clear(_argv, ctx) {
  await ctx.stdout('\x1b[2J\x1b[H');
  return 0;
}

// ── which / command — name lookup ──

async function _which(argv, ctx) {
  let anyError = 0;
  for (const name of argv.slice(1)) {
    if (ctx.builtins.has(name)) {
      await ctx.stdout(`${name}: shell built-in\n`);
    } else if (ctx.functions.has(name)) {
      await ctx.stdout(`${name}: shell function\n`);
    } else {
      anyError = 1;
    }
  }
  return anyError;
}

async function _command(argv, ctx) {
  // command [-v|-V] NAME [args...] — runs NAME bypassing function lookup,
  // or with -v/-V prints how the name would be resolved.
  let mode = null;
  let i = 1;
  while (i < argv.length && argv[i].startsWith('-') && argv[i] !== '--' && argv[i].length > 1) {
    if (argv[i] === '-v') { mode = 'v'; i++; continue; }
    if (argv[i] === '-V') { mode = 'V'; i++; continue; }
    if (argv[i] === '--') { i++; break; }
    i++;
  }
  if (i >= argv.length) return 0;
  const name = argv[i];
  if (mode) {
    // bash's answers: -v gives an alias as the command that would define it, anything
    // else by name; -V says what it is
    const d = describeName(name, ctx)[0];
    if (!d) {
      if (mode === 'V') await ctx.stderr(`command: ${name}: not found\n`);
      return 1;
    }
    if (mode === 'v') {
      await ctx.stdout(d.kind === 'alias' ? `alias ${name}=${shellQuote(d.text)}\n` : `${name}\n`);
    } else {
      const what = {
        alias: `aliased to \`${d.text}'`, keyword: 'a shell keyword',
        function: 'a function', builtin: 'a shell builtin',
      }[d.kind];
      await ctx.stdout(`${name} is ${what}\n`);
    }
    return 0;
  }
  const rest = argv.slice(i);
  if (ctx.builtins.has(name)) {
    return await ctx.builtins.get(name)(rest, ctx);
  }
  return await ctx.onCommand(name, rest, ctx);
}

// ── seq / sleep / date ──

async function _seq(argv, ctx) {
  const positional = [];
  let sep = '\n';
  let i = 1;
  while (i < argv.length) {
    if (argv[i] === '-s' && i + 1 < argv.length) { sep = argv[++i]; i++; continue; }
    if (argv[i].startsWith('-s') && argv[i].length > 2) { sep = argv[i].slice(2); i++; continue; }
    positional.push(argv[i]);
    i++;
  }
  if (positional.length === 0) {
    await ctx.stderr('seq: missing operand\n');
    return 1;
  }
  let first = 1, increment = 1, last = 0;
  if (positional.length === 1) { last = Number(positional[0]); }
  else if (positional.length === 2) { first = Number(positional[0]); last = Number(positional[1]); }
  else { first = Number(positional[0]); increment = Number(positional[1]); last = Number(positional[2]); }
  if (!Number.isFinite(first) || !Number.isFinite(last) || !Number.isFinite(increment)) {
    await ctx.stderr('seq: invalid number\n');
    return 1;
  }
  if (increment === 0) {
    await ctx.stderr('seq: increment must be non-zero\n');
    return 1;
  }
  // Streams, a batch at a time: `seq 1 100000000` never holds its output, and stops at
  // Ctrl+C (or when `head` has had enough). Each term is first + k·increment, so no
  // rounding error accumulates over a long run.
  const inRange = increment > 0 ? (n) => n <= last + 1e-12 : (n) => n >= last - 1e-12;
  let out = [];
  let any = false;
  try {
    for (let k = 0; ; k++) {
      const n = first + k * increment;
      if (!inRange(n)) break;
      out.push(_seqFormatNum(n));
      if (out.length >= 8192) {
        await ctx.stdout((any ? sep : '') + out.join(sep));
        any = true;
        out = [];
      }
    }
    if (out.length) { await ctx.stdout((any ? sep : '') + out.join(sep)); any = true; }
    if (any) await ctx.stdout('\n');
  } catch (e) { if (e && e._pipeClosed) return 0; throw e; }
  return 0;
}

function _seqFormatNum(n) {
  if (Number.isInteger(n)) return String(n);
  // Round to ~6 sig-figs for fractional sequences; trims runaway FP noise.
  const r = Math.round(n * 1e6) / 1e6;
  return String(r);
}

async function _sleep(argv, ctx) {
  const arg = argv[1];
  if (arg == null) {
    await ctx.stderr('sleep: missing operand\n');
    return 1;
  }
  const m = String(arg).match(/^(\d+(?:\.\d+)?)([smhd])?$/);
  if (!m) {
    await ctx.stderr(`sleep: invalid duration "${arg}"\n`);
    return 1;
  }
  const n = parseFloat(m[1]);
  const unit = m[2] || 's';
  const mult = unit === 'm' ? 60 : unit === 'h' ? 3600 : unit === 'd' ? 86400 : 1;
  // an abort (timeout, an interrupt) ends the sleep early
  await new Promise((r) => {
    const t = setTimeout(done, n * mult * 1000);
    function done() { clearTimeout(t); if (ctx.signal) ctx.signal.removeEventListener?.('abort', done); r(); }
    if (ctx.signal) { if (ctx.signal.aborted) return done(); ctx.signal.addEventListener?.('abort', done); }
  });
  if (ctx.signal && ctx.signal.aborted) throw interruptError(ctx.signal);   // ends the line: 128 + the signal
  return 0;
}

async function _date(argv, ctx) {
  let fmt = '%a %b %e %T %Y'; // POSIX default
  for (const a of argv.slice(1)) {
    if (a.startsWith('+')) fmt = a.slice(1);
  }
  const d = new Date();
  await ctx.stdout(_formatDate(d, fmt) + '\n');
  return 0;
}

function _formatDate(d, fmt) {
  const pad = (n, len = 2) => String(n).padStart(len, '0');
  const dayShort = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'];
  const dayFull = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];
  const monShort = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
  const monFull = ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October', 'November', 'December'];
  return fmt.replace(/%./g, (m) => {
    switch (m) {
      case '%Y': return String(d.getFullYear());
      case '%y': return pad(d.getFullYear() % 100);
      case '%m': return pad(d.getMonth() + 1);
      case '%d': return pad(d.getDate());
      case '%H': return pad(d.getHours());
      case '%I': return pad(((d.getHours() + 11) % 12) + 1);
      case '%M': return pad(d.getMinutes());
      case '%S': return pad(d.getSeconds());
      case '%p': return d.getHours() < 12 ? 'AM' : 'PM';
      case '%a': return dayShort[d.getDay()];
      case '%A': return dayFull[d.getDay()];
      case '%b': case '%h': return monShort[d.getMonth()];
      case '%B': return monFull[d.getMonth()];
      case '%e': return String(d.getDate()).padStart(2, ' ');
      case '%j': return pad(_dayOfYear(d), 3);
      case '%T': return `${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`;
      case '%R': return `${pad(d.getHours())}:${pad(d.getMinutes())}`;
      case '%D': return `${pad(d.getMonth() + 1)}/${pad(d.getDate())}/${pad(d.getFullYear() % 100)}`;
      case '%F': return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}`;
      case '%s': return String(Math.floor(d.getTime() / 1000));
      case '%n': return '\n';
      case '%t': return '\t';
      case '%%': return '%';
      case '%z': {
        const off = -d.getTimezoneOffset();
        const sign = off >= 0 ? '+' : '-';
        const h = pad(Math.floor(Math.abs(off) / 60));
        const mm = pad(Math.abs(off) % 60);
        return `${sign}${h}${mm}`;
      }
      default: return m;
    }
  });
}

function _dayOfYear(d) {
  const start = new Date(d.getFullYear(), 0, 0);
  return Math.floor((d - start) / 86400000);
}

const _TR_CLASSES = {
  alpha: 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz',
  alnum: 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789',
  digit: '0123456789',
  lower: 'abcdefghijklmnopqrstuvwxyz',
  upper: 'ABCDEFGHIJKLMNOPQRSTUVWXYZ',
  space: ' \t\n\r\v\f',
  punct: '!"#$%&\'()*+,-./:;<=>?@[\\]^_`{|}~',
  xdigit: '0123456789ABCDEFabcdef',
};

// ── du / df — disk usage ──
//
// du [-s] [-h] [PATH...]     total bytes per PATH (recursive); -s = summary
// df [-h]                    per-mount usage; size from VFS where exposed
//
// We don't have real block sizes — just sum file sizes from stat. -h
// (human) formats with K/M/G/T suffixes. df enumerates VFS mounts;
// without a real "total" / "used" surface from the VFS, we just report
// what we can walk.
async function _du(argv, ctx) {
  if (!ctx.vfs) { await ctx.stderr('du: no VFS configured\n'); return 1; }
  const { opts, positionals } = _bParseArgs(argv, {
    s: { short: 's' }, h: { short: 'h' },
  });
  const paths = positionals.length > 0 ? positionals : ['.'];
  let anyError = 0;
  for (const p of paths) {
    try {
      const abs = _bResolvePath(p, ctx);
      const total = await _duWalk(ctx, abs, opts);
      const size = opts.h ? _humanSize(total) : String(total);
      await ctx.stdout(`${size.padEnd(8)}${p}\n`);
    } catch (e) {
      await ctx.stderr(`du: ${p}: ${e.message || 'cannot access'}\n`);
      anyError = 1;
    }
  }
  return anyError;
}

async function _duWalk(ctx, path, opts) {
  const st = await ctx.vfs.stat(path);
  if (st.type !== 'directory') return st.size ?? 0;
  let total = 0;
  let entries;
  try { entries = await ctx.vfs.readdir(path); } catch { return 0; }
  for (const e of entries) {
    const name = typeof e === 'string' ? e : e.name;
    const child = path.endsWith('/') ? path + name : path + '/' + name;
    let cst;
    try { cst = await ctx.vfs.stat(child); } catch { continue; }
    if (cst.type === 'directory') {
      const sub = await _duWalk(ctx, child, opts);
      total += sub;
      if (!opts.s) {
        const sizeStr = opts.h ? _humanSize(sub) : String(sub);
        await ctx.stdout(`${sizeStr.padEnd(8)}${child}\n`);
      }
    } else {
      total += cst.size ?? 0;
    }
  }
  return total;
}

async function _df(argv, ctx) {
  if (!ctx.vfs) { await ctx.stderr('df: no VFS configured\n'); return 1; }
  const { opts } = _bParseArgs(argv, { h: { short: 'h' } });
  const mounts = (ctx.vfs._mounts && typeof ctx.vfs._mounts.entries === 'function')
    ? [...ctx.vfs._mounts.entries()]
    : [['/', null]];
  await ctx.stdout('Mount     Used    \n');
  for (const [path /*, backend */] of mounts) {
    let used = 0;
    try { used = await _duWalk(ctx, path, { s: true }); } catch { /* ignore */ }
    const usedStr = opts.h ? _humanSize(used) : String(used);
    await ctx.stdout(`${String(path).padEnd(9)} ${usedStr.padEnd(8)}\n`);
  }
  return 0;
}

function _humanSize(n) {
  if (n < 1024) return `${n}`;
  const units = ['K', 'M', 'G', 'T', 'P'];
  let v = n / 1024;
  let i = 0;
  while (v >= 1024 && i < units.length - 1) { v /= 1024; i++; }
  return (v < 10 ? v.toFixed(1) : Math.round(v)) + units[i];
}
