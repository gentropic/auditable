// Typed-pipe-aware built-ins. These produce or consume Typed table values
// instead of (or in addition to) text. The shell auto-registers them via
// defaultBuiltins(); third-party builtins from the GCU stack (e.g. a
// future sadpan-backed `read-csv`) can override.
//
//   from-csv blocks.csv | where 'fe > 50 and rock == "ore"' | calc 'metal = ton * fe / 100'
//     | group-by rock | agg 'n=count' 'metal=sum(metal)' 'fe=wmean(fe, ton)' | sort-by metal:desc
//
// A table is { columns, rows, types, groupBy? } (see typed.js). Columns are
// typed: from-csv decides per column whether it's numbers (`--raw` keeps
// everything text). Expressions — `where`, `calc`, the arguments of `agg` —
// are @gcu/expr, the same language lamina and micro filter with.
//
// Every typed value also reads as text: Typed.toString() is the canonical CSV,
// so `from-csv f.csv | head -n 5` still works, it just slices lines. Commands
// here accept CSV text on stdin too, parsing and typing it on the way in.

import { mkTyped, isTyped, parseCSV, serializeCSV, formatTable, drainInput, inferTypes, ensureTypes, typeOfValues, mkTable } from './typed.js';
import * as _expr from '../../expr/index.js';

export function defaultTypedBuiltins() {
  return {
    'from-csv':  _fromCsv,
    'to-csv':    _toCsv,
    'from-json': _fromJson,
    'to-json':   _toJson,
    where:       _where,
    select:      _select,
    calc:        _calc,
    'sort-by':   _sortBy,
    'group-by':  _groupBy,
    agg:         _agg,
    describe:    _describe,
    'first':     _first,
    'last':      _last,
    display:     _display,
    plot:        _plot,
  };
}

function _abs(ctx, p) {
  return p.startsWith('/') ? p : (ctx.cwd.endsWith('/') ? ctx.cwd : ctx.cwd + '/') + p;
}

// from-csv [--raw] [-d DELIM] [FILE] — read a CSV from FILE (or stdin), emit a
// typed table. --raw: every column stays text. -d: the delimiter (default ,;
// `-d tab` or -d '\t' for TSV).
async function _fromCsv(argv, ctx) {
  let path = null, raw = false, delim = ',';
  for (let i = 1; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--raw') raw = true;
    else if ((a === '-d' || a === '--delimiter') && i + 1 < argv.length) delim = argv[++i];
    else if (a.startsWith('-d') && a.length > 2) delim = a.slice(2);
    else path = a;
  }
  if (delim === 'tab' || delim === '\\t') delim = '\t';
  let text;
  try {
    if (path) {
      if (!ctx.vfs) {
        await ctx.stderr('from-csv: no VFS configured\n');
        return 1;
      }
      text = await ctx.vfs.readFile(_abs(ctx, path), 'text');
    } else {
      // No path → drain stdin (handles string, typed, async-iterable queue).
      const v = await drainInput(ctx);
      text = typeof v === 'string' ? v : String(v);
    }
  } catch (e) {
    await ctx.stderr(`from-csv: ${e.message}\n`);
    return 1;
  }
  await ctx.stdout(mkTable(inferTypes(parseCSV(text, { delim }), { raw })));
  return 0;
}

// Convert Typed table → CSV text. Idempotent on text input.
async function _toCsv(_argv, ctx) {
  const v = await drainInput(ctx);
  if (isTyped(v) && v.kind === 'table') {
    await ctx.stdout(serializeCSV(v.value));
    return 0;
  }
  // Already text — pass through.
  await ctx.stdout(typeof v === 'string' ? v : String(v ?? ''));
  return 0;
}

// Check an expression against a table's columns. → null if fine, else a message.
function _checkExpr(expr, columns) {
  const r = _expr.validate(expr, columns);
  if (r.ok) return null;
  const e = r.errors[0];
  if (e.kind === 'column') {
    const hint = /^[A-Za-z_]\w*$/.test(e.name) ? ` (a text value needs quotes: "${e.name}")` : '';
    return `no column "${e.name}"${hint}`;
  }
  return e.message.replace(/^expr parse error: /, '');
}

// A row-wise result keeps the grouping of its source.
function _keepGroup(src, out) {
  if (src.groupBy) out.groupBy = src.groupBy;
  return out;
}

// where 'EXPR' — keep the rows where EXPR is true (a blank result is false).
// EXPR is @gcu/expr: fe > 50 and rock == "ore", au between 1 and 5,
// rock in ("ox", "tr"), name contains "x", not isblank(fe), ...
async function _where(argv, ctx) {
  const expr = argv.slice(1).join(' ');
  if (!expr.trim()) {
    await ctx.stderr('where: missing expression\n');
    return 2;
  }
  const table = await _consumeTable(ctx);
  const bad = _checkExpr(expr, table.columns);
  if (bad) {
    await ctx.stderr(`where: ${bad}\n`);
    return 2;
  }
  const test = _expr.compileBool(expr, table.columns);
  const out = _keepGroup(table, { columns: table.columns, types: table.types, rows: table.rows.filter((r) => test(r)) });
  await ctx.stdout(mkTable(out));
  return 0;
}

// select COL1 COL2 ... — project columns by name (case-insensitive). Unknown
// columns are warned on stderr and dropped. The grouping survives when its key
// columns are all kept.
async function _select(argv, ctx) {
  const names = argv.slice(1);
  if (names.length === 0) {
    await ctx.stderr('select: missing column names\n');
    return 2;
  }
  const table = await _consumeTable(ctx);
  const indices = [];
  for (const n of names) {
    const i = _colIndex(table, n);
    if (i < 0) await ctx.stderr(`select: warning: no column "${n}"\n`);
    else indices.push(i);
  }
  const out = {
    columns: indices.map((i) => table.columns[i]),
    types: indices.map((i) => table.types[i]),
    rows: table.rows.map((r) => indices.map((i) => r[i])),
  };
  if (table.groupBy && table.groupBy.every((g) => out.columns.includes(g))) out.groupBy = table.groupBy;
  await ctx.stdout(mkTable(out));
  return 0;
}

function _colIndex(table, name) {
  const k = String(name).toLowerCase();
  return table.columns.findIndex((c) => String(c).toLowerCase() === k);
}

// calc 'NAME = EXPR' ... — add (or replace) computed columns. Several in one
// stage may be listed in any order and read each other: @gcu/expr's
// calcColumns orders them by what they read.
async function _calc(argv, ctx) {
  const specs = argv.slice(1);
  if (specs.length === 0) {
    await ctx.stderr("calc: usage: calc 'NAME = EXPR' ...\n");
    return 2;
  }
  const calcs = [];
  for (const s of specs) {
    const m = s.match(/^\s*([A-Za-z_][\w]*|"[^"]+")\s*=(?!=)\s*([\s\S]+?)\s*$/);
    if (!m) {
      await ctx.stderr(`calc: expected NAME = EXPR, got "${s}"\n`);
      return 2;
    }
    calcs.push({ name: m[1].replace(/^"|"$/g, ''), expr: m[2] });
  }
  const table = await _consumeTable(ctx);
  const cc = _expr.calcColumns(calcs, table.columns);
  if (cc.errors.length) {
    await ctx.stderr(`calc: ${cc.errors[0].name}: ${cc.errors[0].message.replace(/^expr parse error: /, '')}\n`);
    return 2;
  }
  for (const c of calcs) {
    const bad = _checkExpr(c.expr, cc.columns);
    if (bad) {
      await ctx.stderr(`calc: ${c.name}: ${bad}\n`);
      return 2;
    }
  }
  const rows = table.rows.map((r) => cc.extend(r));
  const nb = table.columns.length;
  const replaced = new Set(cc.order.map((o) => o.slot));
  const types = cc.columns.map((_, j) => (j < nb && !replaced.has(j) ? table.types[j] : typeOfValues(rows.map((r) => r[j]))));
  const out = _keepGroup(table, { columns: cc.columns, types, rows });
  await ctx.stdout(mkTable(out));
  return 0;
}

// sort-by KEY... [-r] — sort rows, stably. A key is a column name, optionally
// :desc or :asc; -r reverses every key. Numbers sort as numbers; blanks go
// last in either direction.
async function _sortBy(argv, ctx) {
  let reverse = false;
  const keys = [];
  for (const a of argv.slice(1)) {
    if (a === '-r' || a === '--reverse') { reverse = true; continue; }
    const m = a.match(/^(.*?)(?::(asc|desc))?$/i);
    keys.push({ name: m[1], desc: (m[2] || '').toLowerCase() === 'desc' });
  }
  if (keys.length === 0) {
    await ctx.stderr('sort-by: missing column names\n');
    return 2;
  }
  const table = await _consumeTable(ctx);
  const ks = [];
  for (const k of keys) {
    const i = _colIndex(table, k.name);
    if (i < 0) {
      await ctx.stderr(`sort-by: no column "${k.name}"\n`);
      return 2;
    }
    ks.push({ i, dir: (k.desc !== reverse) ? -1 : 1 });
  }
  const rows = table.rows.map((r, n) => ({ r, n }));
  rows.sort((A, B) => {
    for (const { i, dir } of ks) {
      const c = _cmpCells(A.r[i], B.r[i], dir);
      if (c) return c;
    }
    return A.n - B.n;
  });
  const out = _keepGroup(table, { columns: table.columns, types: table.types, rows: rows.map((x) => x.r) });
  await ctx.stdout(mkTable(out));
  return 0;
}

function _blank(v) { return v == null || v === '' || (typeof v === 'number' && v !== v); }

// Compare two cells; blanks last whatever the direction, numbers before text.
function _cmpCells(a, b, dir) {
  const ba = _blank(a), bb = _blank(b);
  if (ba || bb) return ba === bb ? 0 : (ba ? 1 : -1);
  const na = typeof a === 'number', nb = typeof b === 'number';
  if (na !== nb) return na ? -1 : 1;
  if (na) return a === b ? 0 : (a < b ? -dir : dir);
  const sa = String(a), sb = String(b);
  return sa === sb ? 0 : (sa < sb ? -dir : dir);
}

// group-by KEY... — mark the table as grouped by those columns. The rows are
// brought together by group (groups in order of first appearance, rows in
// their original order inside each), so the text view reads grouped too.
// `agg` reduces each group; `first`/`last` take N rows per group; `where`,
// `calc` and `sort-by` keep the grouping.
async function _groupBy(argv, ctx) {
  const names = argv.slice(1);
  if (names.length === 0) {
    await ctx.stderr('group-by: missing column names\n');
    return 2;
  }
  const table = await _consumeTable(ctx);
  const keys = [];
  for (const n of names) {
    const i = _colIndex(table, n);
    if (i < 0) {
      await ctx.stderr(`group-by: no column "${n}"\n`);
      return 2;
    }
    keys.push(table.columns[i]);
  }
  const groups = _groups(table, keys);
  const out = { columns: table.columns, types: table.types, rows: groups.flatMap((g) => g.rows), groupBy: keys };
  await ctx.stdout(mkTable(out));
  return 0;
}

// Split a table's rows into groups by the key columns, first-appearance order.
function _groups(table, keys) {
  const idx = keys.map((k) => _colIndex(table, k));
  const map = new Map(), list = [];
  for (const r of table.rows) {
    const vals = idx.map((i) => r[i]);
    const id = JSON.stringify(vals.map((v) => (_blank(v) ? null : v)));
    let g = map.get(id);
    if (!g) { g = { key: vals, rows: [] }; map.set(id, g); list.push(g); }
    g.rows.push(r);
  }
  return list;
}

// agg 'SPEC'... — reduce each group (or the whole table, if not grouped) to one
// row. A SPEC is [NAME=]FN(EXPR) or count:
//   count            rows in the group           count(EXPR)   non-blank values
//   sum mean min max median std var             (std/var: sample, n-1)
//   first last nunique
//   wmean(EXPR, W)   weighted mean — sum(EXPR·W)/sum(W) over rows where both are set
// EXPR is any @gcu/expr expression over the columns: sum(ton * fe / 100).
// Without a NAME the column is called fn_col (mean_fe), or count.
const AGG_FNS = new Set(['count', 'sum', 'mean', 'min', 'max', 'median', 'std', 'var', 'first', 'last', 'nunique', 'wmean']);

async function _agg(argv, ctx) {
  const specs = argv.slice(1);
  if (specs.length === 0) {
    await ctx.stderr("agg: usage: agg 'NAME=FN(EXPR)' ...  (count sum mean min max median std var first last nunique wmean)\n");
    return 2;
  }
  const table = await _consumeTable(ctx);
  const parsed = [];
  for (const s of specs) {
    const m = s.match(/^\s*(?:([A-Za-z_]\w*)\s*=)?\s*([A-Za-z_]\w*)\s*(?:\(([\s\S]*)\))?\s*$/);
    const fn = m && m[2].toLowerCase();
    if (!m || !AGG_FNS.has(fn)) {
      await ctx.stderr(`agg: cannot read "${s}" — expected NAME=FN(EXPR), FN one of ${[...AGG_FNS].join(' ')}\n`);
      return 2;
    }
    const args = m[3] != null && m[3].trim() !== '' ? _splitArgs(m[3]) : [];
    const want = fn === 'wmean' ? 2 : (fn === 'count' ? (args.length <= 1 ? args.length : -1) : 1);
    if (args.length !== want) {
      await ctx.stderr(`agg: ${fn}() takes ${fn === 'wmean' ? 'two arguments (value, weight)' : fn === 'count' ? 'zero or one argument' : 'one argument'}: "${s}"\n`);
      return 2;
    }
    for (const a of args) {
      const bad = _checkExpr(a, table.columns);
      if (bad) {
        await ctx.stderr(`agg: ${s}: ${bad}\n`);
        return 2;
      }
    }
    const name = m[1] || (args.length === 0 ? fn
      : /^[A-Za-z_]\w*$/.test(args[0].trim()) ? `${fn}_${args[0].trim()}` : s.trim());
    parsed.push({ name, fn, fns: args.map((a) => _expr.compile(a, table.columns)) });
  }
  const keys = table.groupBy || [];
  const groups = keys.length ? _groups(table, keys) : [{ key: [], rows: table.rows }];
  const rows = groups.map((g) => [...g.key, ...parsed.map((p) => _reduce(p, g.rows))]);
  const columns = [...keys, ...parsed.map((p) => p.name)];
  const types = columns.map((_, j) => (j < keys.length ? table.types[_colIndex(table, keys[j])] : typeOfValues(rows.map((r) => r[j]))));
  await ctx.stdout(mkTable({ columns, types, rows }));
  return 0;
}

// Split "a, f(b, c), 'x,y'" at top-level commas.
function _splitArgs(s) {
  const out = [];
  let depth = 0, quote = null, cur = '';
  for (const ch of s) {
    if (quote) { cur += ch; if (ch === quote) quote = null; continue; }
    if (ch === '"' || ch === "'") { quote = ch; cur += ch; continue; }
    if (ch === '(') depth++;
    else if (ch === ')') depth--;
    if (ch === ',' && depth === 0) { out.push(cur.trim()); cur = ''; continue; }
    cur += ch;
  }
  if (cur.trim() !== '' || out.length) out.push(cur.trim());
  return out;
}

function _tnum(v) {
  if (typeof v === 'number') return v === v ? v : null;
  if (typeof v === 'boolean') return v ? 1 : 0;
  if (_blank(v)) return null;
  const n = Number(String(v).trim());
  return Number.isFinite(n) ? n : null;
}

function _reduce(p, rows) {
  const { fn, fns } = p;
  if (fn === 'count') {
    if (!fns.length) return rows.length;
    let n = 0;
    for (const r of rows) if (!_blank(fns[0](r))) n++;
    return n;
  }
  if (fn === 'wmean') {
    let sw = 0, swx = 0;
    for (const r of rows) {
      const x = _tnum(fns[0](r)), w = _tnum(fns[1](r));
      if (x === null || w === null) continue;
      sw += w; swx += w * x;
    }
    return sw !== 0 ? swx / sw : null;
  }
  const vals = rows.map((r) => fns[0](r));
  if (fn === 'first') { for (const v of vals) if (!_blank(v)) return v; return null; }
  if (fn === 'last') { for (let i = vals.length - 1; i >= 0; i--) if (!_blank(vals[i])) return vals[i]; return null; }
  if (fn === 'nunique') return new Set(vals.filter((v) => !_blank(v)).map((v) => (typeof v === 'number' ? v : String(v)))).size;
  if (fn === 'min' || fn === 'max') {
    // numbers compare as numbers; a text column compares as text
    let best = null;
    for (const v of vals) {
      if (_blank(v)) continue;
      if (best === null || _cmpCells(v, best, fn === 'min' ? 1 : -1) < 0) best = v;
    }
    return best;
  }
  const xs = [];
  for (const v of vals) { const n = _tnum(v); if (n !== null) xs.push(n); }
  if (fn === 'sum') { let s = 0; for (const x of xs) s += x; return xs.length ? s : null; }
  if (!xs.length) return null;
  if (fn === 'mean') return _mean(xs);
  if (fn === 'median') return _quantile(xs.slice().sort((a, b) => a - b), 0.5);
  if (fn === 'var') return _var(xs);
  if (fn === 'std') { const v = _var(xs); return v === null ? null : Math.sqrt(v); }
  return null;
}

function _mean(xs) { let s = 0; for (const x of xs) s += x; return s / xs.length; }
function _var(xs) {
  if (xs.length < 2) return null;
  const m = _mean(xs);
  let s = 0;
  for (const x of xs) s += (x - m) * (x - m);
  return s / (xs.length - 1);
}
// linear interpolation between order statistics (the pandas / numpy default)
function _quantile(sorted, q) {
  const pos = (sorted.length - 1) * q, lo = Math.floor(pos), hi = Math.ceil(pos);
  return sorted[lo] + (sorted[hi] - sorted[lo]) * (pos - lo);
}

// describe — summary statistics of the number columns, one column per input
// column: count mean std min 25% 50% 75% max (count = non-blank values, std
// the sample one). A table with no number columns gets count, unique, top,
// freq per column instead. Grouped input is described as a whole.
async function _describe(_argv, ctx) {
  const table = await _consumeTable(ctx);
  const numIdx = table.columns.map((_, j) => j).filter((j) => table.types[j] === 'number');
  let out;
  if (numIdx.length) {
    const stats = ['count', 'mean', 'std', 'min', '25%', '50%', '75%', 'max'];
    const cols = numIdx.map((j) => {
      const xs = [];
      for (const r of table.rows) { const n = _tnum(r[j]); if (n !== null) xs.push(n); }
      const s = xs.slice().sort((a, b) => a - b);
      if (!s.length) return [0, null, null, null, null, null, null, null];
      return [s.length, _mean(s), (() => { const v = _var(s); return v === null ? null : Math.sqrt(v); })(),
        s[0], _quantile(s, 0.25), _quantile(s, 0.5), _quantile(s, 0.75), s[s.length - 1]];
    });
    out = {
      columns: ['stat', ...numIdx.map((j) => table.columns[j])],
      types: ['string', ...numIdx.map(() => 'number')],
      rows: stats.map((name, k) => [name, ...cols.map((c) => c[k])]),
    };
  } else {
    const stats = ['count', 'unique', 'top', 'freq'];
    const cols = table.columns.map((_, j) => {
      const counts = new Map();
      let n = 0;
      for (const r of table.rows) {
        const v = r[j];
        if (_blank(v)) continue;
        n++;
        counts.set(String(v), (counts.get(String(v)) || 0) + 1);
      }
      let top = null, freq = 0;
      for (const [v, c] of counts) if (c > freq) { top = v; freq = c; }
      return [n, counts.size, top, freq];
    });
    out = {
      columns: ['stat', ...table.columns],
      types: ['string', ...table.columns.map(() => 'string')],
      rows: stats.map((name, k) => [name, ...cols.map((c) => c[k])]),
    };
  }
  await ctx.stdout(mkTable(out));
  return 0;
}

// first [N] / last [N] — the first/last N rows (default 5); per group when grouped.
async function _first(argv, ctx) { return _slice(argv, ctx, (rows, n) => rows.slice(0, n)); }
async function _last(argv, ctx) { return _slice(argv, ctx, (rows, n) => (n === 0 ? [] : rows.slice(-n))); }
async function _slice(argv, ctx, take) {
  const n = argv[1] ? Math.max(0, parseInt(argv[1], 10) || 0) : 5;
  const table = await _consumeTable(ctx);
  const rows = table.groupBy
    ? _groups(table, table.groupBy).flatMap((g) => take(g.rows, n))
    : take(table.rows, n);
  await ctx.stdout(mkTable(_keepGroup(table, { columns: table.columns, types: table.types, rows })));
  return 0;
}

// Common: pull a typed table out of ctx.stdin, parsing text if needed. Drains
// a streaming-pipe queue down to a single value first (typed if any was
// seen, else concatenated text).
async function _consumeTable(ctx) {
  const v = await drainInput(ctx);
  if (isTyped(v) && v.kind === 'table') return ensureTypes(v.value);
  if (isTyped(v) && v.kind === 'array'
      && Array.isArray(v.value)
      && v.value.length > 0
      && typeof v.value[0] === 'object'
      && !Array.isArray(v.value[0])) {
    return ensureTypes(_objectArrayToTable(v.value));
  }
  const text = isTyped(v) ? String(v) : (typeof v === 'string' ? v : String(v));
  return inferTypes(parseCSV(text));
}

// ── from-json / to-json ──
//
// from-json [FILE]: read JSON from FILE or stdin, emit a Typed value
// shaped to the JSON's structure:
//   - array of flat objects → kind='table' (where/select usable)
//   - array of primitives or mixed → kind='array'
//   - object → kind='object'
//   - scalar → text (no typing needed)
//
// to-json: consume any Typed value (or JSON text) and serialize to JSON
// text. `--pretty` (or `-p`) for indented output. Tables serialize as
// arrays of objects keyed by column name (the canonical JSON shape).
async function _fromJson(argv, ctx) {
  const path = argv[1];
  let text;
  try {
    if (path) {
      if (!ctx.vfs) {
        await ctx.stderr('from-json: no VFS configured\n');
        return 1;
      }
      text = await ctx.vfs.readFile(_abs(ctx, path), 'text');
    } else {
      const v = await drainInput(ctx);
      text = typeof v === 'string' ? v : String(v);
    }
  } catch (e) {
    await ctx.stderr(`from-json: ${e.message}\n`);
    return 1;
  }
  let parsed;
  try { parsed = JSON.parse(text); }
  catch (e) {
    await ctx.stderr(`from-json: parse error: ${e.message}\n`);
    return 1;
  }
  // Shape-routing: array of homogeneous flat objects becomes a table.
  if (Array.isArray(parsed) && parsed.length > 0
      && parsed.every(r => r != null && typeof r === 'object' && !Array.isArray(r))) {
    const table = inferTypes(_objectArrayToTable(parsed));
    await ctx.stdout(mkTyped('table', table, () => JSON.stringify(parsed)));
    return 0;
  }
  if (Array.isArray(parsed)) {
    await ctx.stdout(mkTyped('array', parsed, () => JSON.stringify(parsed)));
    return 0;
  }
  if (parsed !== null && typeof parsed === 'object') {
    await ctx.stdout(mkTyped('object', parsed, () => JSON.stringify(parsed)));
    return 0;
  }
  // Scalars: just emit as text.
  await ctx.stdout(JSON.stringify(parsed) + '\n');
  return 0;
}

async function _toJson(argv, ctx) {
  const pretty = argv.slice(1).some(a => a === '--pretty' || a === '-p');
  const indent = pretty ? 2 : 0;
  const v = await drainInput(ctx);
  let obj;
  if (isTyped(v)) {
    if (v.kind === 'table') obj = _tableToObjectArray(v.value);
    else obj = v.value;
  } else if (typeof v === 'string') {
    try { obj = JSON.parse(v); }
    catch { obj = v; }
  } else if (v == null) {
    obj = null;
  } else {
    obj = v;
  }
  await ctx.stdout(JSON.stringify(obj, null, indent) + '\n');
  return 0;
}

// Convert an array of flat objects into a {columns, rows} table.
// Column order = first-seen order across all rows.
function _objectArrayToTable(arr) {
  const colSet = new Set();
  for (const r of arr) for (const k of Object.keys(r)) colSet.add(k);
  const columns = [...colSet];
  const rows = arr.map(r => columns.map(c => r[c] ?? ''));
  return { columns, rows };
}

function _tableToObjectArray(table) {
  const cols = table.columns || [];
  return (table.rows || []).map(row => {
    const obj = {};
    for (let i = 0; i < cols.length; i++) obj[cols[i]] = row[i];
    return obj;
  });
}

// ── display / plot ──
//
// display: render whatever's in the pipe as text. Tables get
// fixed-width column layout; arrays/objects get JSON; everything
// else passes through as text. Useful for forcing a human-readable
// rendering mid-pipeline or before saving.
//
// plot [--kind line|scatter|bar|hist] [--x COL] [--y COL]: emit a
// Typed 'plot' descriptor that an adapter capable of rich-block
// rendering can show as a chart. Fallback text rendering is an ASCII
// sparkline + summary (min/max/n), so degradation to terminal is
// graceful.
async function _display(_argv, ctx) {
  const v = await drainInput(ctx);
  if (v == null || v === '') return 0;
  if (isTyped(v)) {
    if (v.kind === 'table') {
      await ctx.stdout(formatTable(ensureTypes(v.value)));
      return 0;
    }
    if (v.kind === 'array' || v.kind === 'object') {
      await ctx.stdout(JSON.stringify(v.value, null, 2) + '\n');
      return 0;
    }
    // Unknown typed kind: fall back to its text rendering.
    await ctx.stdout(String(v));
    return 0;
  }
  await ctx.stdout(typeof v === 'string' ? v : String(v));
  return 0;
}

async function _plot(argv, ctx) {
  const opts = { kind: 'line', x: null, y: null };
  const cols = [];
  let i = 1;
  while (i < argv.length) {
    const a = argv[i];
    if (a === '--x' && i + 1 < argv.length) { opts.x = argv[++i]; i++; continue; }
    if (a === '--y' && i + 1 < argv.length) { opts.y = argv[++i]; i++; continue; }
    if (a === '--kind' && i + 1 < argv.length) { opts.kind = argv[++i]; i++; continue; }
    if (a.startsWith('--')) { i++; continue; }
    cols.push(a);
    i++;
  }
  const table = await _consumeTable(ctx);
  // Resolve x/y. Default behaviour:
  //   1-positional COL → y=COL, x=row index
  //   2-positional X Y → x=X, y=Y
  //   --y / --x override
  let xCol = opts.x;
  let yCol = opts.y ?? cols[cols.length - 1] ?? table.columns[0];
  if (!opts.x && cols.length >= 2) xCol = cols[0];
  const yIdx = _colIndex(table, yCol);
  if (yIdx < 0) {
    await ctx.stderr(`plot: no column "${yCol}"\n`);
    return 2;
  }
  const xIdx = xCol ? _colIndex(table, xCol) : -1;
  if (xCol && xIdx < 0) {
    await ctx.stderr(`plot: no column "${xCol}"\n`);
    return 2;
  }
  const ys = table.rows.map(r => _tnum(r[yIdx])).filter(n => n !== null);
  const xs = xIdx >= 0
    ? table.rows.map(r => Number(r[xIdx]))
    : ys.map((_, k) => k);
  const spec = { kind: opts.kind, xCol: xCol ?? '_index', yCol, xs, ys };
  await ctx.stdout(mkTyped('plot', spec, () => _plotAscii(spec)));
  return 0;
}

function _plotAscii(spec) {
  if (spec.ys.length === 0) return '(no data)\n';
  if (spec.kind === 'hist') return _histAscii(spec);
  const min = Math.min(...spec.ys);
  const max = Math.max(...spec.ys);
  const range = max - min || 1;
  const blocks = '▁▂▃▄▅▆▇█';
  let bar = '';
  for (const v of spec.ys) {
    const t = (v - min) / range;
    const k = Math.min(blocks.length - 1, Math.max(0, Math.floor(t * blocks.length)));
    bar += blocks[k];
  }
  const head = `${spec.kind} ${spec.yCol}`;
  const footer = `min=${_fmtNum(min)} max=${_fmtNum(max)} n=${spec.ys.length}`;
  return `${head}\n${bar}\n${footer}\n`;
}

function _histAscii(spec) {
  const n = spec.ys.length;
  if (n === 0) return '(no data)\n';
  const min = Math.min(...spec.ys);
  const max = Math.max(...spec.ys);
  const bins = Math.min(20, Math.max(5, Math.ceil(Math.sqrt(n))));
  const w = (max - min) / bins || 1;
  const counts = new Array(bins).fill(0);
  for (const v of spec.ys) {
    let k = Math.floor((v - min) / w);
    if (k >= bins) k = bins - 1;
    if (k < 0) k = 0;
    counts[k]++;
  }
  const peak = Math.max(...counts);
  const blocks = '▁▂▃▄▅▆▇█';
  let bar = '';
  for (const c of counts) {
    const t = peak ? c / peak : 0;
    const i = Math.min(blocks.length - 1, Math.max(0, Math.floor(t * blocks.length)));
    bar += blocks[i];
  }
  return `hist ${spec.yCol}\n${bar}\nmin=${_fmtNum(min)} max=${_fmtNum(max)} bins=${bins} n=${n}\n`;
}

function _fmtNum(n) {
  if (Number.isInteger(n)) return String(n);
  return n.toFixed(3);
}
