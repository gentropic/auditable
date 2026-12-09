// Brace expansion (bash): `a{b,c}d` → abd acd, `{1..5}`, `{a..e}`, `{01..10..3}`.
//
// It runs first, before every other expansion, on the word's PARTS: only braces
// and commas in unquoted literal text are syntax, so `"{a,b}"`, `'{a,b}'` and
// `\{a,b}` stay as they are, while `{$x,$y}` expands to two words that are then
// expanded as usual. A brace with no top-level comma and no valid sequence
// (`{}`, `{a}`, `{a..}`) is literal, as is an unmatched one (`{a,b`).
//
// braceExpand(parts) → [parts, ...] — one parts list per resulting word, in
// bash's order (left to right, so `{a,b}{1,2}` → a1 a2 b1 b2).

const BRACE_LIMIT = 1_000_000;   // words one expansion may produce

// Items: each char of an unquoted literal is its own { ch }, anything else
// (quotes, escapes, $… parts) is { part } and never syntax.
function _toItems(parts) {
  const items = [];
  for (const p of parts) {
    if (p.kind === 'lit') for (const ch of p.value) items.push({ ch });
    else items.push({ part: p });
  }
  return items;
}

function _toParts(items) {
  const parts = [];
  let buf = '';
  for (const it of items) {
    if (it.ch !== undefined) { buf += it.ch; continue; }
    if (buf) { parts.push({ kind: 'lit', value: buf }); buf = ''; }
    parts.push(it.part);
  }
  if (buf) parts.push({ kind: 'lit', value: buf });
  return parts;
}

export function hasBraceCandidate(parts) {
  return !!parts && parts.some(p => p.kind === 'lit' && p.value.includes('{'))
      && parts.some(p => p.kind === 'lit' && p.value.includes('}'));
}

export function braceExpand(parts) {
  if (!hasBraceCandidate(parts)) return [parts];
  const out = [];
  _expand(_toItems(parts), out);
  return out.map(_toParts);
}

function _expand(items, out) {
  for (let i = 0; i < items.length; i++) {
    if (items[i].ch !== '{') continue;
    const j = _matchClose(items, i);
    if (j < 0) continue;
    const alts = _alternatives(items, i + 1, j);
    if (!alts) continue;                       // not an expansion: keep scanning
    const pre = items.slice(0, i), post = items.slice(j + 1);
    for (const alt of alts) {
      _expand(pre.concat(alt, post), out);
      if (out.length > BRACE_LIMIT) throw new Error('brace expansion: too many words');
    }
    return;
  }
  out.push(items);
}

// The `}` closing the `{` at i, counting nested unquoted braces; -1 if none.
function _matchClose(items, i) {
  let depth = 0;
  for (let k = i; k < items.length; k++) {
    const c = items[k].ch;
    if (c === '{') depth++;
    else if (c === '}' && --depth === 0) return k;
  }
  return -1;
}

// The alternatives between items[a..b), or null when it isn't an expansion.
function _alternatives(items, a, b) {
  const alts = [];
  let depth = 0, start = a;
  for (let k = a; k < b; k++) {
    const c = items[k].ch;
    if (c === '{') depth++;
    else if (c === '}') depth--;
    else if (c === ',' && depth === 0) { alts.push(items.slice(start, k)); start = k + 1; }
  }
  if (alts.length) { alts.push(items.slice(start, b)); return alts; }
  // A sequence: the inside must be all unquoted literal text.
  let text = '';
  for (let k = a; k < b; k++) {
    if (items[k].ch === undefined) return null;
    text += items[k].ch;
  }
  const seq = _sequence(text);
  return seq ? seq.map(s => Array.from(s, ch => ({ ch }))) : null;
}

const INT_SEQ = /^([-+]?\d+)\.\.([-+]?\d+)(?:\.\.([-+]?\d+))?$/;
const CHR_SEQ = /^([^\d\s.])\.\.([^\d\s.])(?:\.\.([-+]?\d+))?$/;

function _sequence(text) {
  let m = INT_SEQ.exec(text);
  if (m) {
    const x = parseInt(m[1], 10), y = parseInt(m[2], 10);
    let step = Math.abs(m[3] !== undefined ? parseInt(m[3], 10) : 1) || 1;
    // Zero-padding: either end written with a leading zero pads every number to
    // the wider of the two as written (bash counts the sign in the width).
    const padded = /^[-+]?0\d/.test(m[1]) || /^[-+]?0\d/.test(m[2]);
    const width = padded ? Math.max(m[1].length, m[2].length) : 0;
    const out = [];
    const dir = x <= y ? 1 : -1;
    for (let v = x; dir > 0 ? v <= y : v >= y; v += dir * step) {
      out.push(width ? _pad(v, width) : String(v));
      if (out.length > BRACE_LIMIT) throw new Error('brace expansion: too many words');
    }
    return out;
  }
  m = CHR_SEQ.exec(text);
  if (m) {
    const x = m[1].codePointAt(0), y = m[2].codePointAt(0);
    const step = Math.abs(m[3] !== undefined ? parseInt(m[3], 10) : 1) || 1;
    const out = [];
    const dir = x <= y ? 1 : -1;
    for (let v = x; dir > 0 ? v <= y : v >= y; v += dir * step) out.push(String.fromCodePoint(v));
    return out;
  }
  return null;
}

function _pad(v, width) {
  const neg = v < 0;
  let s = String(Math.abs(v));
  while (s.length < width - (neg ? 1 : 0)) s = '0' + s;
  return (neg ? '-' : '') + s;
}
