// @gcu/lamina — record cursor: the backing-AGNOSTIC iteration that the scans
// (filter / sort / stats) and result views run on. A CSV/text block source gets a
// cursor via installRecordCursor (byte locator); any other backing — e.g. a binary
// table like Datamine .dm — implements the SAME two methods directly, and then the
// whole pipeline (filter / sort / stats / result-view) works on it unchanged.
//
//   eachRecord({ dataStart, rows, onProgress }, visit) -> Promise
//       Forward-iterate, calling visit(disp, fields, loc0, loc1) for every record
//       with display row `disp` >= 0, in order. `rows` (ascending display rows)
//       restricts to a subset (the filter→sort / filter→stats composition); pass
//       null for all. `fields` is the parsed/decoded value array. (loc0, loc1) is
//       the record's LOCATOR — opaque to the scans; they only store and replay it.
//
//   readByLoc(loc0, loc1) -> Promise<fields[]>
//       Re-read one record by its locator, for a result view's scattered per-row
//       reads (no base-block thrash).
//
// The locator lets a result set stay compact (two Float64Arrays) and read each
// matching row directly. For CSV it's (byte offset, byte length); for .dm it's the
// record index. The scans never interpret it — that's the whole point.

import { splitRecordsPos, parseFields, decoderFor } from './scan.js';

/**
 * Attach `eachRecord` + `readByLoc` to a CSV/text block source (source.js shape:
 * blockOffsets + readRange + kind/delimiter/quote/blockSize/rowCount/totalBytes).
 * Locator = (byte offset, byte length) — exactly what the byte-offset result view
 * reads a scattered row from. Returns the same source (mutated), for chaining.
 */
export function installRecordCursor(source) {
  const K = source.blockSize;
  const qByte = (source.quote || '"').charCodeAt(0);
  const delimited = source.kind === 'delimited';
  const fieldsOf = (bytes) => (delimited ? parseFields(bytes, { delimiter: source.delimiter, quote: source.quote, encoding: source.encoding }) : [decoderFor(source.encoding).decode(bytes)]);

  source.eachRecord = async ({ dataStart = 0, rows = null, onProgress, limit = Infinity, signal, cols = null } = {}, visit) => {
    const nBlocks = source.blockOffsets.length;
    let sp = 0, seen = 0;                                  // sp = cursor into `rows`; seen = visited count (for `limit`)
    // `cols` (a scan's referenced column indices): only those fields are made into strings, where the block's
    // fast path holds -- the others are left out of the array (holes). Elsewhere the row is parsed whole (a
    // superset: the wanted fields are the same). Only a caller that reads nothing but `cols` may pass it.
    const proj = projection(cols);
    for (let b = 0; b < nBlocks; b++) {
      if (signal && signal.aborted) throw new DOMException('Scan aborted', 'AbortError');   // user-cancelled a long scan
      if (rows) {                                          // subset: skip blocks that hold none of the requested rows
        if (sp >= rows.length) break;                      // (block b = source records [b*K, (b+1)*K)) → no readRange, no decode
        if (Math.floor((rows[sp] + dataStart) / K) > b) continue;
      }
      const s = source.blockOffsets[b];
      const e = b + 1 < nBlocks ? source.blockOffsets[b + 1] : source.totalBytes;
      const bytes = await source.readRange(s, e - s);
      const text = fastText(bytes, source);                // (the fast path's block text, or null: today's way)
      const pos = text != null ? positionsOf(text) : splitRecordsPos(bytes, { kind: source.kind, quote: qByte });
      for (let i = 0; i < pos.length; i++) {
        const srcRow = b * K + i;
        if (srcRow >= source.rowCount) break;
        const disp = srcRow - dataStart;
        if (disp < 0) continue;                            // header / preamble
        if (rows) {                                        // restrict to the subset (ascending)
          while (sp < rows.length && rows[sp] < disp) sp++;
          if (sp >= rows.length || rows[sp] !== disp) continue;
          sp++;
        }
        const fields = text == null ? fieldsOf(bytes.subarray(pos[i].start, pos[i].end))
          : proj ? projectedFields(text, pos[i].start, pos[i].end, source.delimiter, proj)
          : text.slice(pos[i].start, pos[i].end).split(source.delimiter);
        const rv = visit(disp, fields, s + pos[i].start, pos[i].end - pos[i].start);
        if (rv && rv.then) await rv;                       // async visit (e.g. export's stream-flush); sync visits pay nothing
        if (++seen >= limit) return;                       // sample cap (gutter stats)
      }
      if (onProgress) onProgress(b + 1, nBlocks);
      if (rows && sp >= rows.length) break;                // subset exhausted → stop early
    }
  };

  source.readByLoc = async (off, len) => fieldsOf(await source.readRange(off, len));
  return source;
}

// ---- the fast path: a block decoded ONCE, records and fields found in the text by indexOf ----
// Taken only where it gives exactly today's answer (record for record: positions, fields), else null:
//   - a delimited source, with a one-character delimiter that isn't whitespace mode (' ': runs, its own rule);
//   - the decoded text as long as the bytes: every byte one character (plain ASCII; any single-byte encoding), so a
//     character's index IS its byte offset -- the record locator stays exact. Multi-byte UTF-8, a BOM, an incomplete
//     sequence, UTF-16 all come out shorter, and go today's way;
//   - no quote character anywhere in the block: unquoted, a record is its text split at the delimiter, exactly as
//     parseFields splits it (the "" escape, a delimiter or newline inside quotes: today's way).
// Measured on lamina's sample block model: about 3x on the parse, with 2 of 16 columns wanted.
function fastText(bytes, source) {
  if (source.kind !== 'delimited') return null;
  const d = source.delimiter;
  if (typeof d !== 'string' || d.length !== 1 || d === ' ') return null;
  const text = decoderFor(source.encoding).decode(bytes);
  if (text.length !== bytes.length) return null;
  if (text.indexOf(source.quote || '"') >= 0) return null;
  return text;
}
// splitRecordsPos's rule for a quote-free text: records end at \n (excluded), a CRLF's \r trimmed, a last record
// without a \n kept; an empty line is an empty record.
function positionsOf(text) {
  const out = [], n = text.length;
  let start = 0;
  for (;;) {
    const i = text.indexOf('\n', start);
    if (i < 0) break;
    let end = i;
    if (end > start && text.charCodeAt(end - 1) === 13) end--;
    out.push({ start, end });
    start = i + 1;
  }
  if (start < n) {
    let end = n;
    if (end > start && text.charCodeAt(end - 1) === 13) end--;
    out.push({ start, end });
  }
  return out;
}
// `cols` -> { want: bool per index, max } (null: no projection; an empty or bad list: none either)
function projection(cols) {
  if (!cols || !cols.length) return null;
  const want = [];
  let max = -1;
  for (const c of cols) { if (!Number.isInteger(c) || c < 0) return null; want[c] = true; if (c > max) max = c; }
  return { want, max };
}
// the wanted fields of the record text[a, end): the others left out (holes); past the record's last field,
// undefined -- as a whole parse's array has nothing there
function projectedFields(text, a, end, d, { want, max }) {
  const out = new Array(max + 1);
  let f = a;
  for (let k = 0; k <= max; k++) {
    let g = text.indexOf(d, f);
    if (g < 0 || g > end) g = end;
    if (want[k]) out[k] = text.slice(f, g);
    if (g >= end) break;
    f = g + 1;
  }
  return out;
}
