// @gcu/lamina — detect: sniff a file's KIND from a head sample, so the harness
// picks the right view (delimited→grid, text→lines, binary→hand to hex). recon's
// `sniff` is INJECTED for richer schema (types/units/roles); a solid builtin runs
// without it. Zero-dep.

const DELIMS = [',', '\t', ';', '|', ' '];   // ' ' = whitespace-run mode (GSLIB / scientific dumps)

// Split a line by a delimiter; ' ' means split on whitespace runs (trimmed).
function splitBy(line, delim, q = '"') {
  if (delim === ' ') { const t = line.trim(); return t === '' ? [] : t.split(/\s+/); }
  if (!line.includes(q)) return line.split(delim);
  // quote-aware, as the scanner reads it (RFC 4180): a delimiter inside "…" is text, "" is a quote
  const out = []; let cur = '', inQ = false;
  for (let i = 0; i < line.length; i++) {
    const ch = line[i];
    if (inQ) { if (ch === q) { if (line[i + 1] === q) { cur += q; i++; } else inQ = false; } else cur += ch; }
    else if (ch === q && cur === '') inQ = true;
    else if (line.startsWith(delim, i)) { out.push(cur); cur = ''; i += delim.length - 1; }
    else cur += ch;
  }
  out.push(cur);
  return out;
}

// The sample as RECORDS, not lines: a quoted field may hold a line break (`"two\nlines"`), and splitting
// there typed the halves (an `id` column read as text). Lines join while a quote is open — as the scanner
// joins them — up to JOIN_MAX lines, so a stray quote (a 5" pipe) can't swallow the sample; a record the
// sample cut off mid-quote is dropped.
const JOIN_MAX = 50;
// Is a quote still open at the end of `text`? RFC 4180: a quote OPENS only at a field's start (the line's
// start or just after a delimiter — any of , ; tab | here, as the delimiter isn't known yet); inside, "" is a
// quote and a lone " closes. A " in the middle of a field (5" pipe) is just a character.
function quoteOpen(text, q = '"') {
  let inQ = false;
  for (let i = 0; i < text.length; i++) {
    const ch = text[i];
    if (inQ) { if (ch === q) { if (text[i + 1] === q) i++; else inQ = false; } }
    else if (ch === q && (i === 0 || ',;\t|\n'.includes(text[i - 1]))) inQ = true;
  }
  return inQ;
}
function joinQuoted(lines, q = '"') {
  const out = [];
  for (let i = 0; i < lines.length; i++) {
    let rec = lines[i], j = i, open = quoteOpen(rec, q);
    while (open && j + 1 < lines.length && j - i < JOIN_MAX) { j++; rec += '\n' + lines[j]; open = quoteOpen(rec, q); }
    if (open && j + 1 >= lines.length) break;                        // cut off by the sample's end
    if (open) { out.push(lines[i]); continue; }                       // never closed within JOIN_MAX: take the line as it is
    out.push(rec); i = j;
  }
  return out;
}

// Binary = a NUL byte (text files don't have them) or a high ratio of control
// bytes (excluding \t \n \r). Cheap + reliable on a head sample.
function looksBinary(sample) {
  const n = Math.min(sample.length, 8192);
  let ctrl = 0;
  for (let i = 0; i < n; i++) {
    const b = sample[i];
    if (b === 0) return true;
    if (b < 9 || (b > 13 && b < 32)) ctrl++;
  }
  return n > 0 && ctrl / n > 0.3;
}

function isNumeric(s, decimal) {
  let t = String(s).trim();
  if (t === '') return false;
  if (decimal === ',') t = t.replace(/\./g, '').replace(',', '.');   // 1.234,56 → 1234.56
  return /^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$/.test(t);
}

// Pick the delimiter with a consistent, >0 column count across the sample lines.
function sniffDelimiter(lines) {
  let best = null, bestScore = 0;
  const cand = new Map();   // delimiter → { mode, consistent }
  for (const d of DELIMS) {
    const counts = lines.map((l) => splitBy(l, d).length - 1).filter((c, i) => lines[i] !== '');
    if (!counts.length) continue;
    const mode = counts.sort((a, b) => a - b)[Math.floor(counts.length / 2)]; // median count
    if (mode < 1) continue;
    const consistent = counts.filter((c) => c === mode).length / counts.length;
    // Whitespace is the fallback delimiter and would also "split" prose, so gate
    // it on the data being NUMERIC (geology/scientific whitespace dumps are) — and
    // discount it so a real punctuation delimiter on the same data wins.
    if (d === ' ') {
      const toks = lines.flatMap((l) => splitBy(l, d));
      const numFrac = toks.length ? toks.filter(isNumeric).length / toks.length : 0;
      if (numFrac < 0.5) continue;                    // prose / non-numeric → not whitespace-delimited
    }
    cand.set(d, { mode, consistent });
    const score = mode * consistent * (d === ' ' ? 0.9 : 1);
    if (score > bestScore) { bestScore = score; best = { delimiter: d, columns: mode + 1, consistent }; }
  }
  // An all-number file written with DECIMAL COMMAS and another delimiter (620000,5;7780000,5;400,0) has a
  // comma in every field, so ',' out-scores the real ';' or tab. When that other delimiter splits the lines
  // just as consistently and leaves decimal-comma numbers behind, the commas are decimals.
  if (best && best.delimiter === ',') {
    for (const d of [';', '\t']) {
      const o = cand.get(d);
      if (!o || o.consistent < 0.9 || o.consistent + 1e-9 < best.consistent) continue;
      const fields = lines.slice(0, 60).flatMap((l) => (l === '' ? [] : splitBy(l, d))).map((v) => v.trim()).filter((v) => v !== '');
      const decComma = fields.filter((v) => /^-?\d+(\.\d{3})*,\d+$/.test(v)).length;
      if (decComma >= 3 && decComma >= fields.length * 0.5) return { delimiter: d, columns: o.mode + 1, consistent: o.consistent };
    }
  }
  return best;   // best candidate (may be low-consistency); the caller gates it
}

// Build a delimited result (schema + header guess) for a known delimiter. Header:
// forced (true/false) or guessed (row 0 all-text + a later numeric). Column count
// = the median row length (robust to a stray ragged row). Shared by auto + forced.
// The decimal COMMA, when nobody said: with a delimiter that isn't ',' and numbers written 45,2 —
// several of them, and next to none written 45.2 — it's the Brazilian / European export default.
function guessDecimal(lines, delimiter) {
  if (delimiter === ',') return '.';
  let comma = 0, point = 0;
  for (const l of lines.slice(0, 60)) for (const v of splitBy(l, delimiter)) {
    const t = v.trim();
    if (/^-?\d+(\.\d{3})*,\d+$/.test(t)) comma++;
    else if (/^-?\d+\.\d+$/.test(t)) point++;
  }
  return comma >= 3 && comma > point * 4 ? ',' : '.';
}
function buildDelimited(lines, delimiter, forceHeader, decimal, csvHint = false) {
  const rows = lines.filter((l) => l !== '').map((l) => splitBy(l, delimiter));
  const lens = rows.map((r) => r.length).sort((a, b) => a - b);
  const columns = Math.max(1, lens[Math.floor(lens.length / 2)] || 1);
  const head = rows[0] || [];
  let hasHeader;
  if (forceHeader === true || forceHeader === false) hasHeader = forceHeader;
  else {
    hasHeader = head.length > 0 && head.every((c) => !isNumeric(c, decimal)) && rows.slice(1, 20).some((r) => r.some((v) => isNumeric(v, decimal)));
    // an all-TEXT table (codes and descriptions) has no number to tell its header by: in a .csv, a first
    // row that is complete, unique, and never seen again in its columns below is taken as the header
    if (!hasHeader && csvHint && head.length > 1 && head.every((c) => c !== '' && !isNumeric(c, decimal)) && new Set(head).size === head.length
      && rows.slice(1, 50).every((r) => r.every((v, i) => v !== head[i]))) hasHeader = true;
  }
  const dataRows = rows.slice(hasHeader ? 1 : 0, hasHeader ? 21 : 20);
  const schema = [];
  for (let c = 0; c < columns; c++) {
    const name = hasHeader && head[c] != null && head[c] !== '' ? head[c] : `col ${c + 1}`;
    const vals = dataRows.map((r) => r[c]).filter((v) => v != null && v !== '');
    schema.push({ name, type: vals.length && vals.every((v) => isNumeric(v, decimal)) ? 'number' : 'string' });
  }
  return { kind: 'delimited', delimiter, quote: '"', hasHeader, schema };
}

// How many leading lines to skip as a comment/preamble (the geology-export norm:
// a block of `# …` metadata before the real header). Auto: a `comment` prefix
// (forced, or `#` when line 0 starts with it) → skip leading lines that match.
function leadingSkip(lines, f) {
  if (f.skip != null) return { skip: f.skip | 0, comment: f.comment || null };
  const comment = f.comment != null ? f.comment : (lines[0] && lines[0].startsWith('#') ? '#' : null);
  if (!comment) return { skip: 0, comment: null };
  let skip = 0;
  while (skip < lines.length && lines[skip].startsWith(comment)) skip++;
  return { skip, comment };
}

// GSLIB / Geo-EAS: line 0 = title, line 1 = an integer N (column count), lines
// 2..N+1 = one column NAME per line, then N-column (usually whitespace) data.
// Column names come from the preamble, not a header row → schema + dataStart=N+2.
function detectGeoEAS(lines, decimal) {
  if (lines.length < 4) return null;
  const n = Number((lines[1] || '').trim());
  if (!Number.isInteger(n) || n < 1 || n > 1000 || lines.length < n + 3) return null;
  const names = lines.slice(2, 2 + n).map((l) => l.trim());
  if (names.some((nm) => nm === '')) return null;
  const first = lines[2 + n] || '';
  for (const delim of [' ', ',', '\t']) {              // data delimiter (whitespace is the norm)
    if (delim === ',' && decimal === ',') continue;     // can't be both delimiter and decimal
    const tok = splitBy(first, delim);
    if (tok.length === n && tok.some((v) => isNumeric(v, decimal))) {
      const dataRows = lines.slice(2 + n, 2 + n + 20).map((l) => splitBy(l, delim));
      const schema = names.map((nm, c) => {
        const vals = dataRows.map((r) => r[c]).filter((v) => v != null && v !== '');
        return { name: nm, type: vals.length && vals.every((v) => isNumeric(v, decimal)) ? 'number' : 'string' };
      });
      return { kind: 'delimited', delimiter: delim, quote: '"', hasHeader: false, schema, dataStart: 2 + n, geoeas: true, skip: 0, comment: null, decimal };
    }
  }
  return null;
}

/**
 * @param {Uint8Array} sample  the file's head (e.g. first 64 KB)
 * @param {object} opts  { sniff?, force? }
 *   force overrides auto-detection (when the user corrects a wrong guess):
 *   { kind?: 'delimited'|'text'|'binary', delimiter?, hasHeader?, skip?, comment? }
 *   name = the filename (a .csv/.tsv/.tab extension biases an ambiguous file to a table).
 * @returns {{ kind, delimiter?, quote?, schema?, hasHeader?, skip?, comment?, dataStart? }}
 *   dataStart = records to skip before the first DATA row (preamble + header).
 */
export function detectKind(sample, { sniff, force, name } = {}) {
  const f = force || {};
  if (f.kind === 'binary') return { kind: 'binary' };
  if (!f.kind && !f.delimiter && looksBinary(sample)) return { kind: 'binary' };

  const forcedDec = f.decimal === ',' || f.decimal === '.' ? f.decimal : null;   // '' / absent = auto
  const decimal = forcedDec || '.';                // the GeoEAS + header guesses before a delimiter is known
  let text; try { text = new TextDecoder(f.encoding || 'utf-8').decode(sample); } catch { text = new TextDecoder().decode(sample); }   // forced encoding → correct header names
  const all = text.split('\n').slice(0, 200).map((l) => (l.endsWith('\r') ? l.slice(0, -1) : l));

  // GSLIB / Geo-EAS structured preamble (only when nothing is forced).
  if (!f.kind && !f.delimiter && f.skip == null) { const g = detectGeoEAS(all, decimal); if (g) return g; }

  const { skip, comment } = leadingSkip(all, f);
  const lines = joinQuoted(all.slice(skip));       // the body, past the preamble — as records (a quoted line break joined)

  if (f.kind === 'text') return { kind: 'text', skip, comment, dataStart: skip };

  const finish = (r) => ({ ...r, skip, comment, decimal: r.decimal || decimal, dataStart: skip + (r.hasHeader ? 1 : 0) });
  const csvHint = /\.(csv|tsv|tab|lam|lamina)$/i.test(name || '');   // .lam/.lamina = lamina's marker ext (delimited data)
  const build = (delim) => { const dec = forcedDec || guessDecimal(lines, delim); return { ...buildDelimited(lines, delim, f.hasHeader, dec, csvHint), decimal: dec }; };
  if (f.delimiter) return finish(build(f.delimiter));

  // recon enrichment (best-effort): if it finds a delimiter + fields, prefer it.
  if (typeof sniff === 'function') {
    try {
      const m = sniff(lines);
      if (m && m.delimiter && Array.isArray(m.fields) && m.fields.length > 1) {
        return finish({
          kind: 'delimited', delimiter: m.delimiter, quote: '"',
          hasHeader: f.hasHeader != null ? f.hasHeader : m.hasHeader !== false,
          schema: m.fields.map((fl) => ({ name: fl.name, type: fl.type || 'string', unit: fl.unit, role: fl.role })),
        });
      }
    } catch { /* fall through to builtin */ }
  }

  const d = sniffDelimiter(lines.filter((l) => l !== ''));
  // A .csv/.tsv/.tab extension is a strong "this is a table" signal — accept the
  // best delimiter even when column counts are inconsistent (ragged/quoted rows),
  // where a generic sniff would bail to text. Otherwise require ≥0.6 consistency.
  if (d && (d.consistent >= 0.6 || (csvHint && d.columns >= 2))) return finish(build(d.delimiter));
  return { kind: 'text', skip, comment, dataStart: skip };
}
