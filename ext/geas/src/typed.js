// Typed pipe protocol — the GCU-distinctive feature.
//
// Pipes carry one of two payload shapes:
//
//   string       — POSIX-shape text (default)
//   Typed object — { __geas_typed: true, kind, value, toString }
//
// When the previous stage's stdout is a Typed value, the next stage's ctx.stdin
// is that Typed object. Stages that recognise its `kind` can read `.value`
// directly without re-parsing. Stages that don't (cat, grep, head, etc.)
// fall back to `String(stdin)` — the Typed object's `toString()` returns
// its text rendering, so the pipe degrades gracefully to POSIX semantics.
//
// Capability negotiation is implicit: producers always emit Typed; consumers
// inspect `__geas_typed`. No explicit handshake. The terminal adapter does
// a separate negotiation via `caps()` for inline rich-block rendering of
// the final pipe stage's typed output.

// ── factory ──

// Construct a Typed value. `text` is the canonical text rendering used by
// downstream non-typed consumers and by terminal adapters without rich-block
// support. Can be a string OR a function () => string for lazy rendering.
export function mkTyped(kind, value, text) {
  const tv = {
    __geas_typed: true,
    kind,
    value,
    toString() { return typeof text === 'function' ? text() : text; },
  };
  // Make sure `'' + tv` / template literals invoke toString correctly.
  // (Object stringification falls back to toString automatically.)
  return tv;
}

export function isTyped(v) {
  return v != null && typeof v === 'object' && v.__geas_typed === true;
}

// Convert any pipe payload to text. Used by builtins that don't understand
// the Typed kind — they read input through here and get a string.
export function toText(v) {
  if (v == null) return '';
  if (typeof v === 'string') return v;
  if (isTyped(v)) return v.toString();
  if (v instanceof Uint8Array) return new TextDecoder().decode(v);
  return String(v);
}

// Drain a pipe-stdin into a single value. Handles the four shapes
// ctx.stdin can take after the streaming-pipes refactor:
//   string             — passed through (initial stdin / heredoc body)
//   Typed object       — passed through (single upstream push)
//   async iterable     — drained: concatenate string items, keep the
//                        last Typed pushed; if any Typed was seen,
//                        return it (matching the prior "last typed
//                        wins" rule); else return the joined text
//   anything else      — String(...) fallback
//
// Builtins that want a string call this then `String(v)`; builtins
// that understand typed values inspect the return.
export async function drainInput(ctx) {
  let s = ctx.stdin;
  if (s && s._gsReader) s = s._gsReader;   // `read` has taken some of it (stream.js readerFor)
  if (s == null) return '';
  if (typeof s === 'string') return s;
  if (isTyped(s)) return s;
  if (s instanceof Uint8Array) return new TextDecoder().decode(s);
  if (s && typeof s[Symbol.asyncIterator] === 'function') {
    // Chunks may be bytes (a file, a binary producer): decode them as one stream, so a
    // character split across two chunks survives.
    const dec = new TextDecoder();
    let typed = null;
    let text = '';
    for await (const v of s) {
      if (isTyped(v)) typed = v;
      else if (v instanceof Uint8Array) text += dec.decode(v, { stream: true });
      else text += dec.decode() + (typeof v === 'string' ? v : String(v));
    }
    text += dec.decode();
    return typed != null ? typed : text;
  }
  return String(s);
}

// ── CSV helpers (minimal) ──
//
// v0 ships a compact CSV parser/serialiser inline so the typed-pipe demo
// works without dragging in sadpan. The format is small but POSIX-friendly:
//
//   parseCSV(text, opts)   → { columns: string[], rows: any[][] }
//   serializeCSV(table)    → string (with trailing newline if rows > 0)
//
// Quoting: double-quote-wrapped fields with ""-doubled embedded quotes.
// Delimiter: comma by default; opts.delim overrides.

export function parseCSV(text, opts = {}) {
  const delim = opts.delim || ',';
  if (!text || text.length === 0) return { columns: [], rows: [] };
  const trimmed = text.endsWith('\n') ? text.slice(0, -1) : text;
  const records = _parseCSVRecords(trimmed, delim);
  if (records.length === 0) return { columns: [], rows: [] };
  const columns = records[0];
  const rows = records.slice(1);
  return { columns, rows };
}

function _parseCSVRecords(text, delim) {
  const out = [];
  let row = [];
  let field = '';
  let inQuote = false;
  for (let i = 0; i < text.length; i++) {
    const c = text[i];
    if (inQuote) {
      if (c === '"') {
        if (text[i + 1] === '"') { field += '"'; i++; }
        else inQuote = false;
      } else {
        field += c;
      }
      continue;
    }
    if (c === '"') { inQuote = true; continue; }
    if (c === delim) { row.push(field); field = ''; continue; }
    if (c === '\n') { row.push(field); out.push(row); row = []; field = ''; continue; }
    if (c === '\r') continue;
    field += c;
  }
  // Last field / row.
  row.push(field);
  if (row.length > 1 || row[0] !== '') out.push(row);
  return out;
}

export function serializeCSV(table, opts = {}) {
  const delim = opts.delim || ',';
  const escape = (v) => {
    const s = String(v ?? '');
    if (s.includes(delim) || s.includes('"') || s.includes('\n')) {
      return '"' + s.replace(/"/g, '""') + '"';
    }
    return s;
  };
  const lines = [];
  if (table.columns && table.columns.length > 0) {
    lines.push(table.columns.map(escape).join(delim));
  }
  for (const row of table.rows || []) {
    lines.push(row.map(escape).join(delim));
  }
  return lines.length > 0 ? lines.join('\n') + '\n' : '';
}

// ── column types ──
//
// A table is { columns, rows, types? , groupBy? }. `types[j]` is 'number',
// 'bool' or 'string'; a number column holds JS numbers, with null for a blank.
// from-csv infers them (inferTypes); commands that make new columns (calc, agg,
// describe) type them from their values (typeOfValues). A table that arrives
// without `types` (text, or a third-party producer) is inferred on the way in.
//
// A CSV cell is a number when it reads as one in full — except an integer with
// a leading zero ("007", "0012"), which is an ID and stays text. One non-number
// cell in a column keeps the whole column text: no silent mixed columns.

const NUM_RE = /^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?$/;
const ID_RE = /^[+-]?0\d/;

function _isBlank(v) { return v == null || v === '' || (typeof v === 'number' && v !== v); }

export function typeOfValues(values) {
  let kind = null;
  for (const v of values) {
    if (_isBlank(v)) continue;
    let k;
    if (typeof v === 'number') k = 'number';
    else if (typeof v === 'boolean') k = 'bool';
    else if (typeof v === 'string') {
      const s = v.trim();
      k = NUM_RE.test(s) && !ID_RE.test(s) ? 'number' : 'string';
    } else k = 'string';
    if (k === 'string') return 'string';
    if (kind && kind !== k) return 'string';
    kind = k;
  }
  return kind || 'string';
}

function _coerce(v, type) {
  if (_isBlank(v)) return type === 'string' ? (v == null ? '' : v) : null;
  if (type === 'number') return typeof v === 'number' ? v : Number(String(v).trim());
  return v;
}

// Infer every column's type and convert its cells. Returns a new table (rows copied).
export function inferTypes(table, opts = {}) {
  const columns = table.columns || [];
  const src = table.rows || [];
  const types = opts.raw
    ? columns.map(() => 'string')
    : columns.map((_, j) => typeOfValues(src.map((r) => r[j])));
  const rows = src.map((r) => columns.map((_, j) => _coerce(r[j], types[j])));
  const out = { columns, rows, types };
  if (table.groupBy) out.groupBy = table.groupBy;
  return out;
}

// A table with types; inferred only when they're missing.
export function ensureTypes(table) {
  if (table && Array.isArray(table.types) && table.types.length === (table.columns || []).length) return table;
  return inferTypes(table || { columns: [], rows: [] });
}

// A typed table value for the pipe: CSV text for consumers that don't know it.
export function mkTable(table) {
  return mkTyped('table', table, () => serializeCSV(table));
}

// A cell for a human: numbers to 6 significant digits (the CSV keeps all of them).
export function fmtCell(v) {
  if (v == null) return '';
  if (typeof v === 'number') {
    if (v !== v) return '';
    if (Number.isInteger(v) || !Number.isFinite(v)) return String(v);
    return String(Number(v.toPrecision(6)));
  }
  return String(v);
}

// Pretty-format a table as a fixed-width text block, for tty fallback.
// Used by Typed-table.toString() in the absence of structured rendering.
// Number columns are right-aligned.
export function formatTable(table, opts = {}) {
  const max = opts.maxRows ?? 50;
  const cols = table.columns || [];
  const types = table.types || [];
  const rows = (table.rows || []).slice(0, max).map((r) => r.map(fmtCell));
  const widths = cols.map((c, i) => {
    let w = String(c).length;
    for (const r of rows) w = Math.max(w, String(r[i] ?? '').length);
    return w;
  });
  const pad = (s, w, i) => (types[i] === 'number' ? String(s ?? '').padStart(w) : String(s ?? '').padEnd(w));
  const lines = [];
  if (cols.length > 0) {
    lines.push(cols.map((c, i) => pad(c, widths[i], i)).join('  ').replace(/\s+$/, ''));
    lines.push(widths.map(w => '─'.repeat(w)).join('  '));
  }
  for (const r of rows) lines.push(r.map((v, i) => pad(v, widths[i], i)).join('  ').replace(/\s+$/, ''));
  if ((table.rows?.length ?? 0) > max) {
    lines.push(`… (${table.rows.length - max} more rows)`);
  }
  return lines.join('\n') + (lines.length > 0 ? '\n' : '');
}
