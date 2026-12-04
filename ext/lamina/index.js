// ⚠ GENERATED FILE — DO NOT EDIT. Source: src/  Build: @gcu/build src/main.js
// @gcu/lamina — Open any file — even a multi-gigabyte one — and scroll, filter, and sort it. A windowed, read-only viewer: a coarse record-offset block index (~1 MB at 500M rows) + @gcu/loom. delimited → grid, text → lines, binary → hex; reads inside zip/tar/gz/zst/xz/bz2, and windows huge compressed entries without unpacking. The finest stratum: thin slices (windows) of a file.

// ── src/scan.js ──

// @gcu/lamina — scan: build a coarse BLOCK index of record byte-offsets in a
// single forward pass, and split a byte range back into records at read time.
//
// The index is ONE offset per K records (the block size), not per record — so it
// stays ~1 MB even at 500M rows (decagigabyte-safe). `window(from,count)` reads
// the block(s) covering the range and forward-splits within them (splitRecords).
//
// The scanner is CHUNK-FED so it streams to any size: `push(chunk)` repeatedly
// (a @gcu/proc worker over File.stream()), then `end()`. The whole-file path is
// just one push — used by the tests. Pure, zero-dep, node-testable.
//
// Record boundary: a record ends at a newline (\n). In delimited (quote-aware)
// mode a \n INSIDE a quoted field is not a boundary — quotes toggle an in-quote
// state (a doubled "" escape toggles twice → no net change, which is correct for
// boundary-finding). Column splitting is the provider's job (parseFields), not
// the scanner's — the index records only RECORD starts.

const NL$scan = 10;   // \n
const CR$scan = 13;   // \r
const DQUOTE = 34; // "

/**
 * A chunk-fed record-boundary scanner that emits a coarse block index.
 * @param {object} opts
 * @param {'delimited'|'text'} [opts.kind='delimited']  quote-aware vs plain newline
 * @param {number} [opts.quote=34]       quote byte (delimited only)
 * @param {number} [opts.blockSize=4096] records per block-index entry (K). K=1 = per-record (tests).
 */
function createRecordScanner({ kind = 'delimited', quote = DQUOTE, blockSize = 4096 } = {}) {
  const quoteAware = kind === 'delimited';
  const blockOffsets = [0];   // byte offset of record 0 (block 0)
  let pos = 0;                // global byte offset of the next unconsumed byte
  let recordStart = 0;        // byte offset where the current record began
  let recordCount = 0;        // records completed (boundaries seen)
  let inQuote = false;        // delimited: inside a quoted field (persists across chunks)

  return {
    push(chunk) {
      for (let i = 0; i < chunk.length; i++) {
        const b = chunk[i];
        if (quoteAware && b === quote) { inQuote = !inQuote; continue; }
        if (b === NL$scan && !inQuote) {
          recordCount++;
          recordStart = pos + i + 1;                 // next record starts after the \n
          if (recordCount % blockSize === 0) blockOffsets.push(recordStart);
        }
      }
      pos += chunk.length;
    },
    // Finish: a trailing record with no final newline still counts.
    end() {
      if (pos > recordStart) recordCount++;          // final unterminated record
      return {
        kind, quote, blockSize,
        blockOffsets: Float64Array.from(blockOffsets),
        rowCount: recordCount,
        totalBytes: pos,
      };
    },
  };
}

/**
 * Parse a numeric field honouring the decimal separator. `decimal: ','` (the
 * European/Brazilian convention, usually paired with ';' delimiters) strips
 * '.' thousands separators and treats ',' as the decimal point. Default '.' is
 * a plain Number(). Used by detect / sort / stats / filter so a comma-decimal
 * file reads as numeric everywhere.
 */
function parseNum(s, decimal) {
  return decimal === ',' ? Number(String(s).replace(/\./g, '').replace(',', '.')) : Number(s);
}

/** Convenience: scan a whole Uint8Array in one shot (tests / small files). */
function scanRecords(bytes, opts) {
  const s = createRecordScanner(opts);
  s.push(bytes);
  return s.end();
}

/**
 * Stream a File/Blob through the scanner and return the block index — NEVER
 * resident (chunks scanned then dropped). Worker-callable (a @gcu/proc
 * module-call imports this bundle and invokes it; File crosses by structured
 * clone, the ~1 MB index comes back) AND the main-thread fallback. Self-contained
 * — references only this module, so it's safe across the realm boundary.
 * `onProgress` is undefined in a worker (functions don't clone); only the inline
 * caller passes it.
 * @param {File|Blob} file
 * @param {object} opts  { kind, quote (BYTE), blockSize, onProgress?(read,total) }
 * @returns {Promise<{blockOffsets,rowCount,totalBytes,kind,quote,blockSize}>}
 */
async function scanFileToIndex(file, { kind = 'delimited', quote = DQUOTE, blockSize = 4096, onProgress } = {}) {
  const scanner = createRecordScanner({ kind, quote, blockSize });
  const reader = file.stream().getReader();
  let read = 0;
  for (;;) {
    const { done, value } = await reader.read();
    if (done) break;
    scanner.push(value);                 // a Uint8Array chunk — scanned, then dropped
    read += value.length;
    if (onProgress) onProgress(read, file.size);
  }
  return scanner.end();
}

/**
 * Split a byte range into record POSITIONS `{ start, end }` (relative to `bytes`,
 * \n excluded, trailing \r trimmed) — same boundary rule as the scanner. The
 * filter/sort scans use this to record each matching row's byte offset + length,
 * so the result view can read a single row directly (no coarse-block read).
 * @returns {{start:number,end:number}[]}
 */
function splitRecordsPos(bytes, { kind = 'delimited', quote = DQUOTE } = {}) {
  const quoteAware = kind === 'delimited';
  const out = [];
  let start = 0, inQuote = false;
  for (let i = 0; i < bytes.length; i++) {
    const b = bytes[i];
    if (quoteAware && b === quote) { inQuote = !inQuote; continue; }
    if (b === NL$scan && !inQuote) {
      let end = i;
      if (end > start && bytes[end - 1] === CR$scan) end--;   // trim CRLF's \r
      out.push({ start, end });
      start = i + 1;
    }
  }
  if (start < bytes.length) {                              // trailing record, no \n
    let end = bytes.length;
    if (end > start && bytes[end - 1] === CR$scan) end--;
    out.push({ start, end });
  }
  return out;
}

/**
 * Split a byte range into record byte-slices (the windowed read's path).
 * @returns {Uint8Array[]} record byte slices, in order
 */
function splitRecords(bytes, opts) {
  return splitRecordsPos(bytes, opts).map((p) => bytes.subarray(p.start, p.end));
}

/**
 * Split one record's bytes into decoded string fields (delimited mode). Honours
 * quoting + the doubled-"" escape. Plain (unquoted) fields are taken verbatim.
 * @returns {string[]}
 */
// Cached TextDecoders by label — structure (delimiter/quote/newline) is ASCII and so
// encoding-invariant; only field CONTENT decodes per the chosen encoding. Default utf-8.
const _decoders = {};
function decoderFor(encoding) { const k = encoding || 'utf-8'; return _decoders[k] || (_decoders[k] = new TextDecoder(k)); }

function parseFields(recordBytes, { delimiter = ',', quote = '"', encoding } = {}) {
  const s = decoderFor(encoding).decode(recordBytes);
  if (delimiter === ' ') {                          // whitespace mode: split on runs (GSLIB / scientific dumps)
    const t = s.trim();
    return t === '' ? [''] : t.split(/\s+/);
  }
  const fields = [];
  let i = 0, field = '', inQ = false;
  while (i < s.length) {
    const c = s[i];
    if (inQ) {
      if (c === quote) {
        if (s[i + 1] === quote) { field += quote; i += 2; continue; }
        inQ = false; i++; continue;
      }
      field += c; i++; continue;
    }
    if (c === quote) { inQ = true; i++; continue; }
    if (c === delimiter) { fields.push(field); field = ''; i++; continue; }
    field += c; i++;
  }
  fields.push(field);
  return fields;
}

// ── src/cursor.js ──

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


/**
 * Attach `eachRecord` + `readByLoc` to a CSV/text block source (source.js shape:
 * blockOffsets + readRange + kind/delimiter/quote/blockSize/rowCount/totalBytes).
 * Locator = (byte offset, byte length) — exactly what the byte-offset result view
 * reads a scattered row from. Returns the same source (mutated), for chaining.
 */
function installRecordCursor(source) {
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

// ── src/source.js ──

// @gcu/lamina — source: a "where the bytes are" object the ViewSource reads
// through. It carries the block index (from one scan) + a `readRange(off,len)`.
//
// buildMemorySource scans a whole Uint8Array and serves ranges by subarray — for
// tests + small files. The STREAMING source (a @gcu/proc worker scans the File
// chunk-by-chunk to build the index, then `vfs.readRange` serves windows) is a
// separate builder with the SAME shape — the ViewSource doesn't care which.


/**
 * @param {Uint8Array} bytes  the whole file (small/medium)
 * @param {object} opts  { kind?, delimiter?, quote?, blockSize? } — quote/delimiter are CHARS
 * @returns a source: { kind, delimiter, quote, blockSize, blockOffsets, rowCount, totalBytes, readRange }
 */
function buildMemorySource(bytes, { kind = 'delimited', delimiter = ',', quote = '"', blockSize = 4096, encoding } = {}) {
  const idx = scanRecords(bytes, { kind, quote: quote.charCodeAt(0), blockSize });
  return installRecordCursor({
    kind, delimiter, quote, blockSize, encoding,
    blockOffsets: idx.blockOffsets,
    rowCount: idx.rowCount,
    totalBytes: idx.totalBytes,
    async readRange(offset, length) { return bytes.subarray(offset, offset + length); },
  });
}

/**
 * Stream a File/Blob to build the block index — NEVER resident (chunks are
 * scanned then discarded; only the ~1 MB index is kept). Windows are served by
 * File.slice (lazy — reads only the slice). This is the "actually huge" source:
 * the File comes from a drop / FSAA picker / `vfs.toFile(path)`.
 *
 * The index scan is dependency-injected via `scan(file, scanOpts) → index` so the
 * heavy pass can run OFF the main thread (a @gcu/proc worker imports this bundle
 * and calls scanFileToIndex — see the harness wiring) while @gcu/lamina stays
 * zero-dependency on @gcu/proc. Default is the inline scan (with progress) — used
 * by tests, small files, and the file:// fallback where cross-blob workers are
 * blocked. `readRange` ALWAYS stays main-thread (File.slice — can't return a
 * subarray closure across a worker boundary).
 * @param {File|Blob} file
 * @param {object} opts  { kind, delimiter, quote, blockSize?, onProgress?(read,total), scan? }
 * @returns {Promise<source>}  same shape as buildMemorySource
 */
async function buildFileSource(file, { kind = 'delimited', delimiter = ',', quote = '"', blockSize = 4096, encoding, onProgress, scan } = {}) {
  const scanOpts = { kind, quote: quote.charCodeAt(0), blockSize };
  const idx = scan
    ? await scan(file, scanOpts)                          // off-thread (worker): no onProgress (functions don't clone)
    : await scanFileToIndex(file, { ...scanOpts, onProgress });
  return fileSourceFrom(file, idx, { kind, delimiter, quote, blockSize, encoding });
}

// Build the source object (block index + a lazy File.slice readRange) — shared by
// buildFileSource (fresh scan) and buildSourceFromIndex (cached). readRange always
// stays main-thread: it captures the live File, which can't cross a realm.
function fileSourceFrom(file, idx, { kind, delimiter, quote, blockSize, encoding }) {
  return installRecordCursor({
    kind, delimiter, quote, blockSize, encoding,
    blockOffsets: idx.blockOffsets,
    rowCount: idx.rowCount,
    totalBytes: idx.totalBytes,
    async readRange(offset, length) { return new Uint8Array(await file.slice(offset, offset + length).arrayBuffer()); },
  });
}

/**
 * The serializable part of a source — everything but the readRange closure. This
 * is what a host persists (an IDB/OPFS/VFS sidecar) to skip the scan on reopen.
 * blockOffsets is a Float64Array (structured-clone-friendly).
 */
function indexOf(source) {
  const { kind, delimiter, quote, blockSize, blockOffsets, rowCount, totalBytes } = source;
  return { kind, delimiter, quote, blockSize, blockOffsets, rowCount, totalBytes };
}

/**
 * Rebuild a source from a previously-computed (cached) index — NO scan. The File
 * supplies the bytes via the same lazy readRange; the index supplies the offsets.
 * @param {File|Blob} file
 * @param {object} index  an `indexOf(source)` value
 */
function buildSourceFromIndex(file, index) {
  return fileSourceFrom(file, index, index);
}

/**
 * A stable cache key for a File: name + size + mtime. Different content with the
 * same triple is essentially never a real collision for a viewer; if the file
 * changes, lastModified changes → the key misses → a fresh scan. So all hosts key
 * the index cache identically.
 */
function fileKey(file) {
  return [file.name, file.size, file.lastModified || 0].join(':');
}

// ── the "tape": a rewindable read head over a forward-only (compressed) stream ──
//
// A deflate/gzip stream can't random-seek (back-references + no skip), so this
// keeps ONE decompression reader + a cursor + a rolling tail buffer. readRange:
//  · within the buffer        → served free
//  · forward of the cursor    → pull (inflate) ahead until reached
//  · behind the buffer        → REWIND: reopen the stream from 0 and fast-forward
// Sequential / near scrolling is cheap; a far jump inflates proportional to the
// distance (the inherent cost — surfaced as PENDING). All reads are serialized on
// a single queue (one tape, one head). `openStream()` must return a FRESH
// decompressed ReadableStream from offset 0 each call (re-openable = rewindable).
function makeTape(openStream, { maxBuffer = 16 * 1024 * 1024 } = {}) {
  let reader = null;          // current decompression reader (null until first read / after rewind)
  let cursor = 0;             // decompressed bytes pulled so far (next byte the reader yields)
  let bufStart = 0;           // decompressed offset of the buffer's first byte
  let chunks = [];            // contiguous decoded chunks covering [bufStart, cursor)
  let bufLen = 0;             // = cursor - bufStart
  let eof = false;
  let q = Promise.resolve();  // serialization queue

  function rewind() {
    if (reader) { try { reader.cancel(); } catch { /* ignore */ } }
    reader = openStream().getReader();
    cursor = 0; bufStart = 0; chunks = []; bufLen = 0; eof = false;
  }

  async function ensure(end, keepFloor) {
    while (cursor < end && !eof) {
      const { done, value } = await reader.read();
      if (done) { eof = true; break; }
      chunks.push(value); cursor += value.length; bufLen += value.length;
      // Evict whole front chunks that are entirely before keepFloor, while over budget.
      while (bufLen > maxBuffer && chunks.length && bufStart + chunks[0].length <= keepFloor) {
        const c = chunks.shift(); bufStart += c.length; bufLen -= c.length;
      }
    }
  }

  function slice(off, end) {
    const out = new Uint8Array(Math.max(0, end - off));
    let p = bufStart;
    for (const c of chunks) {
      const cs = p, ce = p + c.length;
      const s = Math.max(off, cs), e = Math.min(end, ce);
      if (s < e) out.set(c.subarray(s - cs, e - cs), s - off);
      p = ce;
      if (ce >= end) break;
    }
    return out;
  }

  function read(off, length) {
    const run = async () => {
      if (reader === null || off < bufStart) rewind();    // first read, or a jump behind the buffer → rewind
      const end = off + length;
      await ensure(end, off);                             // keepFloor = off: never evict what we're about to serve
      return slice(off, Math.min(end, cursor));           // clamp to EOF
    };
    const p = q.then(run);
    q = p.catch(() => {});                                // keep the queue alive after an error
    return p;
  }

  return { read };
}

/**
 * Window a forward-only (typically COMPRESSED) byte stream WITHOUT unpacking it to
 * RAM or disk — the third backing between resident and materialized-OPFS. One
 * forward pass builds the block index (in DECOMPRESSED byte-space); reads go
 * through the rewindable tape (see makeTape). `openStream()` returns a fresh
 * decompressed ReadableStream from 0 each call (a .gz = File→DecompressionStream;
 * a zip entry = a re-runnable fflate streaming unzip — supplied by the host).
 * Pass a cached `index` (an `indexOf(source)` value) to SKIP the decompress-scan
 * on reopen — the tape still serves reads through a fresh `openStream`.
 * @param {object} opts  { openStream, index?, kind, delimiter, quote, blockSize?, maxBuffer?, onProgress? }
 * @returns {Promise<source>}  same shape as buildMemorySource (readRange is the tape)
 */
async function buildStreamSource({ openStream, index, kind = 'delimited', delimiter = ',', quote = '"', blockSize = 4096, maxBuffer, onProgress } = {}) {
  // The index scan reuses scanFileToIndex over a File-like whose .stream() decompresses.
  const idx = index || await scanFileToIndex({ stream: openStream, size: 0 }, { kind, quote: quote.charCodeAt(0), blockSize, onProgress });
  const tape = makeTape(openStream, maxBuffer ? { maxBuffer } : {});
  return installRecordCursor({
    kind, delimiter, quote, blockSize,
    blockOffsets: idx.blockOffsets,
    rowCount: idx.rowCount,
    totalBytes: idx.totalBytes,                          // DECOMPRESSED size (from the scan)
    readRange(offset, length) { return tape.read(offset, length); },
  });
}

// ── src/viewsource.js ──

// @gcu/lamina — viewsource: the read-only windowed data layer over a source.
//
// `rowAt(r)` is SYNC: the parsed fields if the row's block is cached, the LOADING
// sentinel if a `readRange` was kicked (the loom provider maps it → loom's
// PENDING and repaints on `onReady`), or null if out of range. Blocks are
// fetched + decoded + split on demand and held in a small LRU — only a few
// screenfuls are ever resident, never the file. This is the read-only
// indexed-original ViewSource (strata-windowing §3b); windowed strata reuses it.


const LOADING = Symbol('lamina.loading');   // a row whose block isn't loaded yet

/**
 * @param {object} source  see source.js (block index + readRange)
 * @param {object} opts  { schema?: [{name,type}], cacheBlocks?: number }
 */
function createRecordViewSource(source, { schema = null, cacheBlocks = 16, dataStart = 0 } = {}) {
  // dataStart = source records to skip (e.g. a header row). Display row r → source
  // record r + dataStart; the schema (from detect) supplies the header, not a row.
  const K = source.blockSize;
  const qByte = (source.quote || '"').charCodeAt(0);
  const cache = new Map();        // blockIndex → fields[][]  (Map = insertion-order LRU)
  const inflight = new Map();     // blockIndex → Promise
  const readyCbs = [];
  const cols = schema ? schema.length : 1;

  const notify = () => { for (const cb of readyCbs) { try { cb(); } catch (e) { console.error('[lamina] onReady threw', e); } } };

  function parseBlock(bytes) {
    const recs = splitRecords(bytes, { kind: source.kind, quote: qByte });
    return source.kind === 'delimited'
      ? recs.map((rb) => parseFields(rb, { delimiter: source.delimiter, quote: source.quote, encoding: source.encoding }))
      : recs.map((rb) => [decoderFor(source.encoding).decode(rb)]);
  }

  function loadBlock(b) {
    if (cache.has(b)) return Promise.resolve();
    if (inflight.has(b)) return inflight.get(b);
    const s = source.blockOffsets[b];
    const e = b + 1 < source.blockOffsets.length ? source.blockOffsets[b + 1] : source.totalBytes;
    const p = Promise.resolve(source.readRange(s, e - s)).then((bytes) => {
      cache.set(b, parseBlock(bytes));
      while (cache.size > cacheBlocks) cache.delete(cache.keys().next().value);  // evict oldest
      inflight.delete(b);
      notify();
    }, (err) => { inflight.delete(b); console.error('[lamina] loadBlock failed', err); });
    inflight.set(b, p);
    return p;
  }

  return {
    kind: source.kind,
    cols,
    schema,
    rowCount() { return Math.max(0, source.rowCount - dataStart); },

    // Sync: fields[] (cached) | LOADING (load kicked) | null (out of range).
    rowAt(r) {
      const u = r + dataStart;                               // display row → source record
      if (r < 0 || u >= source.rowCount) return null;
      const b = Math.floor(u / K);
      if (cache.has(b)) {
        const rows = cache.get(b);
        cache.delete(b); cache.set(b, rows);                 // LRU touch
        return rows[u - b * K] || null;
      }
      loadBlock(b);
      return LOADING;
    },

    // Await a row's block (prefetch / tests).
    async ensureRow(r) { const u = r + dataStart; if (r >= 0 && u < source.rowCount) await loadBlock(Math.floor(u / K)); return this.rowAt(r); },

    header(c) { return { label: schema && schema[c] ? schema[c].name : `col ${c + 1}`, type: this.colType(c) }; },
    colType(c) { return (schema && schema[c] && schema[c].type) || 'string'; },

    onReady(cb) { readyCbs.push(cb); return () => { const i = readyCbs.indexOf(cb); if (i >= 0) readyCbs.splice(i, 1); }; },
  };
}

// ── src/calc.js ──

// @gcu/lamina — calculated columns: read-time derived columns appended to a record
// source. NEVER materialized, never written — exactly the strata derived-column
// precedent, but over lamina's windowed/never-resident scan. Two decorators mirror
// the two consumers: the CURSOR (filter/sort/stats + result views) and the BROWSE
// VIEW (the unfiltered grid).
//
// `calcs`: [{ name, type, fn }] where `fn(fieldsSoFar) => value` is precompiled by
// the caller (e.g. @gcu/expr's compile against [...baseColumns, ...calcNames]) — so
// @gcu/lamina stays expression-engine-agnostic. The fn indexes into the FULL
// extended field array, so a calc may reference base columns AND earlier calc
// columns; they're computed left-to-right (a forward reference reads undefined →
// the engine's blank). `baseCount` = the number of base columns.


// Append RAW calc values (numbers stay numbers) — for the scan path, where
// filter/sort/stats want exact values.
function extendRaw(base, calcs) {
  const out = base.slice();
  for (const c of calcs) out.push(c.fn(out));
  return out;
}
// Append STRINGIFIED calc values — for the display path (the loom provider writes
// row[c] straight into the cell text, like every other lamina field).
function extendDisp(base, calcs) {
  const out = base.slice();
  for (const c of calcs) { const v = c.fn(out); out.push(v == null ? '' : String(v)); }
  return out;
}

// Decorate a record cursor (cursor.js / a backing adapter): eachRecord yields the
// extended raw fields; readByLoc yields the extended display fields. Everything
// else passes through. Empty calcs → the source unchanged.
function withCalcCursor(source, baseCount, calcs) {
  if (!calcs || !calcs.length) return source;
  return {
    ...source,
    get skipped() { return source.skipped; },   // live, not the spread's snapshot
    // (no `cols` projection beneath a calc: a formula may read any base column, so the base row comes whole)
    eachRecord: (opts, visit) => source.eachRecord({ ...(opts || {}), cols: null }, (disp, fields, l0, l1) => visit(disp, extendRaw(fields, calcs), l0, l1)),
    readByLoc: async (l0, l1) => extendDisp(await source.readByLoc(l0, l1), calcs),
    ...(source.readByLocs ? { readByLocs: async (l0s, l1s) => (await source.readByLocs(l0s, l1s)).map((f) => extendDisp(f, calcs)) } : {}),
  };
}

// Decorate a browse ViewSource (createRecordViewSource / createDmViewSource):
// rowAt appends the calc fields (display), cols/header/colType extend. LOADING /
// null pass through untouched so windowing still works.
function withCalcView(vs, baseCount, calcs) {
  if (!calcs || !calcs.length) return vs;
  const cols = baseCount + calcs.length;
  const dec = {
    kind: vs.kind, cols, schema: vs.schema,
    rowCount() { return vs.rowCount(); },
    rowAt(r) { const row = vs.rowAt(r); return (row === LOADING || row == null) ? row : extendDisp(row, calcs); },
    async ensureRow(r) { await vs.ensureRow(r); return dec.rowAt(r); },
    header(c) { return c < baseCount ? vs.header(c) : { label: calcs[c - baseCount].name, type: calcs[c - baseCount].type || 'string', calc: true }; },
    colType(c) { return c < baseCount ? vs.colType(c) : (calcs[c - baseCount].type || 'string'); },
    onReady(cb) { return vs.onReady(cb); },
  };
  if (vs.rowHeaderAt) dec.rowHeaderAt = (r) => vs.rowHeaderAt(r);   // a result view reports the original row #
  return dec;
}

// ── src/filter.js ──

// @gcu/lamina — filter: a forward scan that records the matching rows, and a
// RESULT VIEW that reads each matching row directly by byte offset.
//
// Why per-row, not a remap onto the base view: a selective filter scatters its
// matches across the file, so a screenful of results would touch ~one base block
// (4096 rows) PER VISIBLE ROW — blowing the base LRU and thrashing (load→evict→
// reload forever). Recording each match's (offset, length) lets the result view
// read exactly the visible rows — small reads, a generous row LRU, no thrash.
//
// Decagigabyte note: the result is 3 × Float64 per matching row (offset, length,
// original row #), so it tracks SELECTIVITY not file size; capped (then "refine
// the filter") rather than OOM.


const CMP = {
  '==': (a, b) => a === b, '!=': (a, b) => a !== b,
  '>': (a, b) => a > b, '>=': (a, b) => a >= b, '<': (a, b) => a < b, '<=': (a, b) => a <= b,
};

/**
 * Compile a filter string into a predicate over a parsed field array. Grammar:
 * one or more `col OP value` terms joined by `&&`. OP: == != > >= < <= ~ !~.
 * Numeric compare when the value parses as a number (else string). Throws on a
 * bad term / unknown column.
 * @returns {(fields:string[])=>boolean | null}  null for an empty filter
 */
function parseFilter(str, columns, decimal = '.') {
  const names = (columns || []).map((c) => (typeof c === 'string' ? c : c.name));
  const lower = names.map((n) => n.toLowerCase());
  const terms = String(str || '').split('&&').map((s) => s.trim()).filter(Boolean);
  if (!terms.length) return null;
  const fns = terms.map((t) => compileTerm(t, names, lower, decimal));
  return (fields) => { for (const f of fns) if (!f(fields)) return false; return true; };
}

function colIndex(name, names, lower) {
  let i = names.indexOf(name);
  if (i < 0) i = lower.indexOf(name.toLowerCase());
  if (i < 0) throw new Error(`unknown column: "${name}"`);
  return i;
}

function unquote(v) {
  v = v.trim();
  return (v.length >= 2 && ((v[0] === '"' && v.endsWith('"')) || (v[0] === "'" && v.endsWith("'")))) ? v.slice(1, -1) : v;
}

function compileTerm(term, names, lower, decimal) {
  // `col in a, b, c` — set membership (the natural OR for multiple categorical values)
  const im = term.match(/^(.+?)\s+in\s+(.+)$/i);
  if (im) {
    const i = colIndex(im[1].trim(), names, lower);
    const set = new Set(im[2].split(',').map(unquote).filter((s) => s !== ''));
    return (f) => set.has(String(f[i] ?? ''));
  }
  const m = term.match(/^(.+?)\s*(!~|~|>=|<=|==|!=|>|<)\s*(.*)$/);
  if (!m) throw new Error(`bad filter term: "${term}"`);
  const i = colIndex(m[1].trim(), names, lower);
  const op = m[2];
  const val = unquote(m[3]);
  if (op === '~') { const v = val.toLowerCase(); return (f) => String(f[i] ?? '').toLowerCase().includes(v); }
  if (op === '!~') { const v = val.toLowerCase(); return (f) => !String(f[i] ?? '').toLowerCase().includes(v); }
  // The expression's literal stays dot-decimal (Number); the cell value parses
  // by the file's decimal separator (so a comma-decimal file compares correctly).
  const num = Number(val);
  const cmp = CMP[op];
  if (val !== '' && !Number.isNaN(num)) return (f) => { const x = parseNum(f[i], decimal); return !Number.isNaN(x) && cmp(x, num); };
  return (f) => cmp(String(f[i] ?? ''), val);
}

// A growable Float64Array (the result columns: offset / length / row#).
function grower() {
  let buf = new Float64Array(1024), n = 0;
  return {
    push(v) { if (n === buf.length) { const a = new Float64Array(buf.length * 2); a.set(buf); buf = a; } buf[n++] = v; },
    get n() { return n; },
    done() { return buf.slice(0, n); },
  };
}

/**
 * Forward-scan a source applying a predicate; return the matching rows as
 * `{ offsets, lengths, nums }` (Float64Arrays — the record LOCATOR loc0/loc1 and
 * the original DISPLAY row #). Iteration is delegated to source.eachRecord, so this
 * works on any backing (CSV byte-blocks, a windowed .dm, …) unchanged.
 * @param {object} opts  { predicate, dataStart?, onProgress?, max? }
 */
async function scanFilter(source, { predicate, dataStart = 0, onProgress, max = 16 * 1024 * 1024, signal, cols = null, prune = null } = {}) {
  // `cols` = the predicate's referenced column indices — an optional projection
  // hint. A backing that can read one column cheaply (a .dm, by striding) decodes
  // only those; a text backing (CSV) ignores it and decodes the whole row anyway.
  // `prune(ranges)` = a chunk push-down hint: a backing with per-chunk column stats
  // (a Parquet row group's footer min/max) skips a chunk it returns false for.
  // It must be conservative — false only when NO row in the chunk can match.
  const offsets = grower(), lengths = grower(), nums = grower();
  // A backing that prunes resolves eachRecord to { skipped, chunks } for THIS scan;
  // that rides on the result (`pruned`), never read back off the shared cursor.
  const r = await source.eachRecord({ dataStart, onProgress, signal, cols, prune }, (disp, fields, loc0, loc1) => {
    if (predicate(fields)) {
      offsets.push(loc0); lengths.push(loc1); nums.push(disp);
      if (offsets.n > max) throw new Error('too many matches — refine the filter');
    }
  });
  const pruned = prune && r && Number.isFinite(r.skipped) ? { skipped: r.skipped, chunks: r.chunks } : null;
  return { offsets: offsets.done(), lengths: lengths.done(), nums: nums.done(), pruned };
}

/**
 * A view over a RESULT SET (filter or sort): `{ offsets, lengths, nums }` rows
 * read directly from the source by byte offset, with a generous row LRU — so a
 * scattered result scrolls without touching the base blocks (no thrash). Same
 * provider contract as the windowed view.
 * @param {object} source  block index + readRange (source.js)
 * @param {object} result  { offsets, lengths, nums } (Float64Arrays)
 * @param {Array} schema   column descriptors (for header / colType)
 * @param {object} opts     { cacheRows? }
 */
function createResultView(source, result, schema, { cacheRows = 1024 } = {}) {
  const { offsets, lengths, nums } = result;
  const cache = new Map();          // r → fields[]  (insertion-order LRU)
  const inflight = new Map();
  const readyCbs = [];
  const cols = schema ? schema.length : 1;
  const notify = () => { for (const cb of readyCbs) { try { cb(); } catch (e) { console.error('[lamina] onReady threw', e); } } };

  const keep = (r, fields) => { cache.set(r, fields); while (cache.size > cacheRows) cache.delete(cache.keys().next().value); };
  // → the row's fields (resolved WITH them: a big burst may evict a row before an
  // awaiting caller looks it up). A backing with `readByLocs` (Parquet, where any
  // read decodes a whole column chunk) gets every row asked for in the same tick
  // as ONE batch — a screenful or a host rows() call, not a decode per row.
  let queue = null;
  function loadRow(r) {
    if (cache.has(r)) return Promise.resolve(cache.get(r));
    if (inflight.has(r)) return inflight.get(r);
    let p;
    if (source.readByLocs) {
      p = new Promise((resolve) => {
        if (!queue) { queue = []; queueMicrotask(flush); }
        queue.push([r, resolve]);
      });
    } else {
      p = Promise.resolve(source.readByLoc(offsets[r], lengths[r])).then((fields) => {
        keep(r, fields); inflight.delete(r); notify(); return fields;
      }, (err) => { inflight.delete(r); console.error('[lamina] loadRow failed', err); return null; });
    }
    inflight.set(r, p);
    return p;
  }
  async function flush() {
    const q = queue; queue = null;
    let got = null;
    try { got = await source.readByLocs(q.map(([r]) => offsets[r]), q.map(([r]) => lengths[r])); } catch (err) { console.error('[lamina] batch read failed', err); }
    for (let k = 0; k < q.length; k++) {
      const [r, resolve] = q[k], fields = got ? got[k] : null;
      if (fields) keep(r, fields);
      inflight.delete(r); resolve(fields);
    }
    notify();
  }

  return {
    kind: source.kind,
    cols,
    schema,
    rowCount() { return offsets.length; },
    rowAt(r) {
      if (r < 0 || r >= offsets.length) return null;
      if (cache.has(r)) { const v = cache.get(r); cache.delete(r); cache.set(r, v); return v; }   // LRU touch
      loadRow(r);
      return LOADING;
    },
    async ensureRow(r) { if (r < 0 || r >= offsets.length) return null; const f = await loadRow(r); return f || this.rowAt(r); },
    rowHeaderAt(r) { return (r < 0 || r >= nums.length) ? r + 1 : nums[r] + 1; },   // original (1-based) row
    header(c) { return { label: schema && schema[c] ? schema[c].name : `col ${c + 1}`, type: this.colType(c), calc: !!(schema && schema[c] && schema[c].calc) }; },
    colType(c) { return (schema && schema[c] && schema[c].type) || 'string'; },
    onReady(cb) { readyCbs.push(cb); return () => { const i = readyCbs.indexOf(cb); if (i >= 0) readyCbs.splice(i, 1); }; },
  };
}

// ── src/sort.js ──

// @gcu/lamina — sort: a forward scan that extracts the key column(s) + each row's
// locator, then orders the rows. Returns the same `{ offsets, lengths, nums }`
// result shape as filter, consumed by createResultView (per-row reads, no
// base-block thrash — a sorted view is scattered in base order too).
//
// MULTI-KEY: pass `keys: [{col, dir, numeric}]` to sort by several columns (ties
// broken left-to-right). The single-key form ({col, dir, numeric}) still works.
//
// In-memory + capped. A true decagigabyte sort is external-merge-to-OPFS
// (deferred); until then filter→sort handles huge files (the `rows` subset sorts
// only the current filter's matches).


// Compare one key (nulls/NaN/empty last, in BOTH directions). dir: 1 asc, -1 desc.
function keyCmp(ka, kb, dir, numeric) {
  if (numeric) {
    const na = Number.isNaN(ka), nb = Number.isNaN(kb);
    if (na && nb) return 0; if (na) return 1; if (nb) return -1;
    return dir * (ka < kb ? -1 : ka > kb ? 1 : 0);
  }
  const ea = ka === '', eb = kb === '';
  if (ea && eb) return 0; if (ea) return 1; if (eb) return -1;
  return dir * (ka < kb ? -1 : ka > kb ? 1 : 0);
}

/**
 * @param {object} source  a record cursor (cursor.js / a backing adapter)
 * @param {object} opts  { keys?: [{col,dir,numeric}], col?, dir?, numeric?, dataStart?, decimal?, rows?, onProgress?, max? }
 *   rows = ascending DISPLAY rows to restrict to (a filter's matches), or null = all
 * @returns {Promise<{offsets,lengths,nums}>}  ordered by the keys (nulls/empty last, stable)
 */
async function scanSortKeys(source, { keys, col, dir = 'asc', numeric = true, dataStart = 0, decimal = '.', rows = null, onProgress, max = 5 * 1024 * 1024, signal } = {}) {
  const K = (keys && keys.length ? keys : [{ col, dir, numeric }]).map((k) => ({ col: k.col, dir: k.dir === 'desc' ? -1 : 1, numeric: k.numeric !== false }));
  const recs = [];   // { off, len, num, keys: [...] }
  await source.eachRecord({ dataStart, rows, onProgress, signal }, (disp, fields, loc0, loc1) => {
    const ks = K.map((k) => { const raw = fields[k.col]; return k.numeric ? (raw == null || raw === '' ? NaN : parseNum(raw, decimal)) : (raw == null ? '' : String(raw)); });
    recs.push({ off: loc0, len: loc1, num: disp, keys: ks });
    if (recs.length > max) throw new Error('too many rows to sort — filter first');
  });

  const n = recs.length;
  const idx = new Array(n);
  for (let i = 0; i < n; i++) idx[i] = i;
  idx.sort((a, b) => {
    for (let i = 0; i < K.length; i++) { const r = keyCmp(recs[a].keys[i], recs[b].keys[i], K[i].dir, K[i].numeric); if (r) return r; }
    return a - b;                                          // stable on original order
  });
  const offsets = new Float64Array(n), lengths = new Float64Array(n), nums = new Float64Array(n);
  for (let k = 0; k < n; k++) { const r = recs[idx[k]]; offsets[k] = r.off; lengths[k] = r.len; nums[k] = r.num; }
  return { offsets, lengths, nums };
}

// ── src/stats.js ──

// @gcu/lamina — column statistics: one forward scan over a column (optionally
// restricted to the current filter's `rows`), accumulating a summary. Numeric →
// count / nulls / min / max / mean / std (Welford, streaming) / sum + quantiles
// (collected + sorted, capped); categorical → count / nulls / distinct + top-N.
// Same scan shape as filter/sort — no new dependency.


const HIST_BINS = 40;
// Bin nv values from `vals` into a {bins, min, max, log} histogram (linear, or log
// over [min,max] with min>0). Counts only; the renderer scales them.
function histify(vals, nv, lo, hi, nbins, log) {
  const bins = new Array(nbins).fill(0);
  const l0 = log ? Math.log(lo) : lo, span = (log ? Math.log(hi) : hi) - l0 || 1;
  for (let i = 0; i < nv; i++) {
    const v = vals[i];
    if (log && v <= 0) continue;
    let k = Math.floor(((log ? Math.log(v) : v) - l0) / span * nbins);
    if (k >= nbins) k = nbins - 1; if (k < 0) k = 0;
    bins[k]++;
  }
  return { bins, min: lo, max: hi, log: !!log };
}

/**
 * One forward scan over a column (optionally restricted to a filter's `rows`),
 * accumulating a summary. Iteration is delegated to source.eachRecord, so it works
 * on any backing. Numeric → count / nulls / min / max / mean / std (Welford) / sum
 * + quantiles (capped); categorical → count / nulls / distinct + top-N.
 * @param {object} source  a record cursor (cursor.js / a backing adapter)
 * @param {object} opts  { col, dataStart?, numeric?, rows?, max?, topN?, maxDistinct?, onProgress? }
 *   rows = ascending DISPLAY rows to restrict to (a filter's matches), or null = all
 * @returns {Promise<object>}  numeric or categorical summary (see fields below)
 */
async function scanColumnStats(source, { col, dataStart = 0, numeric = true, decimal = '.', rows = null, max = 5 * 1024 * 1024, topN = 12, maxDistinct = 100000, excludeZero = false, excludeNeg = false, onProgress, signal } = {}) {
  let count = 0, nulls = 0, bad = 0, excluded = 0;   // nulls = empty/missing; bad = present but not a number; excluded = a valid number dropped by excludeZero/excludeNeg
  const badSamples = numeric ? new Set() : null;   // first few DISTINCT non-numeric raw values (diagnostic: "what's not a number?")
  // numeric (online mean + M2 + M3 → std/CV/skew) + a capped value buffer for quantiles
  let min = Infinity, max_ = -Infinity, sum = 0, mean = 0, m2 = 0, m3 = 0, nNum = 0, zeros = 0;
  let vals = numeric ? new Float64Array(1024) : null, nv = 0, collecting = numeric;
  // categorical
  const freq = numeric ? null : new Map();
  let cappedDistinct = false;

  await source.eachRecord({ dataStart, rows, onProgress, signal }, (disp, fields) => {
    const raw = fields[col];
    count++;
    if (numeric) {
      if (raw == null || raw === '') { nulls++; return; }
      const x = parseNum(raw, decimal);
      if (Number.isNaN(x)) { bad++; if (badSamples.size < 12) badSamples.add(raw); return; }   // present but not a number → "non-numeric" (keep a few examples)
      if ((excludeZero && x === 0) || (excludeNeg && x < 0)) { excluded++; return; }   // a valid number, deliberately dropped (waste/sentinel) — counted, not silent
      nNum++;
      if (x === 0) zeros++;
      if (x < min) min = x;
      if (x > max_) max_ = x;
      sum += x;
      const n1 = nNum, delta = x - mean, dn = delta / n1, t1 = delta * dn * (n1 - 1);   // online M2 + M3 (Welford)
      mean += dn; m3 += t1 * dn * (n1 - 2) - 3 * dn * m2; m2 += t1;
      if (collecting) {
        // the cap is `max` values exactly: the test ran only when the doubling buffer was full, so the cap was
        // the first power-of-two size ≥ max (5 Mi → 8 Mi). Grow no further than max; stop at max.
        if (nv >= max) collecting = false;
        else if (nv === vals.length) { const a = new Float64Array(Math.min(vals.length * 2, max)); a.set(vals); vals = a; }
        if (collecting) vals[nv++] = x;
      }
    } else {
      if (raw == null || raw === '') { nulls++; return; }
      const cur = freq.get(raw);
      if (cur !== undefined) freq.set(raw, cur + 1);
      else if (freq.size < maxDistinct) freq.set(raw, 1);
      else cappedDistinct = true;
    }
  });

  if (numeric) {
    const std = nNum > 1 ? Math.sqrt(m2 / (nNum - 1)) : 0;
    const cv = (nNum > 1 && mean !== 0) ? std / Math.abs(mean) : null;          // coefficient of variation
    const skew = (nNum > 2 && m2 > 0) ? (Math.sqrt(nNum) * m3) / Math.pow(m2, 1.5) : null;   // population skewness
    let quantiles = null, histogram = null, logHistogram = null;
    if (collecting && nv > 0) {
      const sl = vals.slice(0, nv).sort((a, b) => a - b);
      const q = (p) => sl[Math.min(nv - 1, Math.round(p * (nv - 1)))];
      quantiles = { p5: q(0.05), p25: q(0.25), p50: q(0.5), p75: q(0.75), p95: q(0.95) };
      // full-resolution histograms for the column-profile popup (from the collected
      // value buffer, same basis as the quantiles → consistent; capped flag carries).
      histogram = histify(vals, nv, min, max_, HIST_BINS, false);
      const posMin = sl.find((v) => v > 0);
      if (posMin != null && max_ > posMin) logHistogram = histify(vals, nv, posMin, max_, HIST_BINS, true);
    }
    return { kind: 'number', count, nulls, bad, badSamples: [...badSamples], excluded, excludeZero, excludeNeg, zeros, cv, skew, n: nNum, min: nNum ? min : null, max: nNum ? max_ : null, mean: nNum ? mean : null, std, sum, quantiles, histogram, logHistogram, quantilesCapped: !collecting };
  }
  const top = [...freq.entries()].sort((a, b) => b[1] - a[1]).slice(0, topN).map(([value, n]) => ({ value, n }));
  return { kind: 'string', count, nulls, distinct: freq.size, cappedDistinct, top };
}

/**
 * Group-by: ONE windowed pass → per-group aggregates over one or more value columns
 * (optionally weighted by a weight column → wmean). Bounded memory (distinct groups
 * capped at maxGroups; sets truncated). Group key = the group column's value as a
 * string ('' → '(blank)'). Each value column gets count/sum/min/max/mean/std + wmean.
 * @returns {Promise<{groups:Array<{key,count,vars:Array}>, total:{count,vars:Array}, truncated:boolean, weighted:boolean}>}
 */
async function scanGroupBy(source, { groupCol, valueCols, weightCol = null, dataStart = 0, decimal = '.', rows = null, maxGroups = 1000, onProgress, signal } = {}) {
  const nv = valueCols.length;
  const mkVar = () => ({ n: 0, sum: 0, min: Infinity, max: -Infinity, mean: 0, m2: 0, wsum: 0, wtot: 0 });
  const mkAcc = () => ({ count: 0, vars: Array.from({ length: nv }, mkVar) });
  const upd = (v, x, w) => {
    v.n++; v.sum += x; if (x < v.min) v.min = x; if (x > v.max) v.max = x;
    const d = x - v.mean; v.mean += d / v.n; v.m2 += d * (x - v.mean);   // Welford
    if (w != null && Number.isFinite(w)) { v.wsum += w * x; v.wtot += w; }
  };
  const groups = new Map(), total = mkAcc();
  let truncated = false;
  await source.eachRecord({ dataStart, rows, signal, onProgress }, (disp, fields) => {
    const graw = fields[groupCol];
    const key = (graw == null || graw === '') ? '(blank)' : String(graw);
    let acc = groups.get(key);
    if (!acc) { if (groups.size >= maxGroups) truncated = true; else { acc = mkAcc(); groups.set(key, acc); } }
    const wv = weightCol != null ? (() => { const w = parseNum(fields[weightCol], decimal); return Number.isNaN(w) ? null : w; })() : 1;
    total.count++; if (acc) acc.count++;
    for (let i = 0; i < nv; i++) {
      const raw = fields[valueCols[i]]; if (raw == null || raw === '') continue;
      const x = parseNum(raw, decimal); if (Number.isNaN(x)) continue;
      upd(total.vars[i], x, wv); if (acc) upd(acc.vars[i], x, wv);
    }
  });
  const finVar = (v) => ({ n: v.n, sum: v.sum, mean: v.n ? v.mean : null, std: v.n > 1 ? Math.sqrt(v.m2 / (v.n - 1)) : 0, wmean: v.wtot ? v.wsum / v.wtot : null, min: v.n ? v.min : null, max: v.n ? v.max : null });
  const fin = (acc) => ({ count: acc.count, vars: acc.vars.map(finVar) });
  return { groups: [...groups.entries()].map(([key, acc]) => ({ key, ...fin(acc) })), total: fin(total), truncated, weighted: weightCol != null };
}

/**
 * Grade-tonnage: ONE windowed pass → per-group tonnes + tonnage-weighted grades.
 * The weight (tonnes) of each block = volume × density × proportion, where each factor
 * is a column ({col:idx}) or a constant ({const:number}). Per group:
 *   tonnes = Σ(w);  grade_i = Σ(w·g_i)/Σ(w over blocks with a valid g_i);  metal_i = Σ(w·g_i).
 * groupCol = null → a single whole-deposit total (no per-group rows). Blocks with a
 * non-finite/≤0 weight are skipped (no mass). Bounded memory (maxGroups → truncated).
 * Each grade also carries its observed gmin/gmax (over blocks with mass) — the
 * extents that seed a cutoff-curve second pass without an extra extent scan.
 * @returns {Promise<{groups:Array<{key,count,tonnes,grades:Array<{grade,metal,gmin,gmax}>}>, total, truncated:boolean, grouped:boolean}>}
 */
async function scanGradeTonnage(source, { groupCol = null, gradeCols = [], volume = { const: 1 }, density = { const: 1 }, proportion = { const: 1 }, dataStart = 0, decimal = '.', rows = null, maxGroups = 1000, onProgress, signal } = {}) {
  const ng = gradeCols.length;
  // each factor: {fn:(fields)=>num} (a compiled expr) | {col:idx} | {const:num}
  const factor = (spec, fields) => (spec && spec.fn ? spec.fn(fields) : (spec && spec.col != null ? parseNum(fields[spec.col], decimal) : (spec ? spec.const : 1)));
  const mkAcc = () => ({ count: 0, tonnes: 0, grades: Array.from({ length: ng }, () => ({ msum: 0, wt: 0, gmin: Infinity, gmax: -Infinity })) });
  const groups = new Map(), total = mkAcc();
  let truncated = false;
  await source.eachRecord({ dataStart, rows, signal, onProgress }, (disp, fields) => {
    const w = factor(volume, fields) * factor(density, fields) * factor(proportion, fields);
    if (!Number.isFinite(w) || w <= 0) return;                       // no mass → skip
    let acc = null;
    if (groupCol != null) {
      const graw = fields[groupCol];
      const key = (graw == null || graw === '') ? '(blank)' : String(graw);
      acc = groups.get(key);
      if (!acc) { if (groups.size >= maxGroups) truncated = true; else { acc = mkAcc(); groups.set(key, acc); } }
    }
    const bump = (a) => {
      a.count++; a.tonnes += w;
      for (let i = 0; i < ng; i++) {
        const g = parseNum(fields[gradeCols[i]], decimal);
        if (Number.isNaN(g)) continue;
        const gr = a.grades[i];
        gr.msum += w * g; gr.wt += w;
        if (g < gr.gmin) gr.gmin = g; if (g > gr.gmax) gr.gmax = g;   // extents (seed a cutoff-curve pass)
      }
    };
    if (acc) bump(acc);
    bump(total);
  });
  const fin = (a) => ({ count: a.count, tonnes: a.tonnes, grades: a.grades.map((g) => ({ grade: g.wt ? g.msum / g.wt : null, metal: g.msum, gmin: g.wt ? g.gmin : null, gmax: g.wt ? g.gmax : null })) });
  const groupList = groupCol == null ? [] : [...groups.entries()].map(([key, a]) => ({ key, ...fin(a) }));
  return { groups: groupList, total: fin(total), truncated, grouped: groupCol != null };
}

// Data-quality scan: one pass (sampled or filtered subset) inspecting RAW field
// strings per column for quiet bugs — leading-zeros-lost, non-numeric in a numeric
// column, missing-value sentinels (-9/-99/-999/-9999), thousands separators,
// whitespace padding, all-blank, constant, high-blank, dates-as-text. Returns a flat,
// severity-sorted findings list. Needs raw strings (numeric parsing discards them),
// so it can't piggyback the moment scans.
const DQ_SENTINELS = new Set([-9, -99, -999, -9999, -99999]);
const DQ_DATE_RE = /^\d{4}[-/]\d{1,2}[-/]\d{1,2}/;
async function scanDataQuality(source, { schema, dataStart = 0, decimal = '.', rows = null, limit = Infinity, onProgress, signal } = {}) {
  const cols = schema.length;
  // each issue also keeps the FIRST display row it was seen on (`at`) — the place to go and look
  const acc = schema.map((s) => ({ num: s.type === 'number', n: 0, nulls: 0, nonNum: 0, ex: new Set(), distinct: new Set(), lead: 0, pad: 0, thou: 0, dateLike: 0, min: Infinity, minCount: 0, at: {} }));
  const first = (a, k, disp) => { if (a.at[k] == null) a.at[k] = disp; };
  const ragged = { n: 0, at: null, got: null };            // a record with the wrong number of fields (a stray delimiter, a short line)
  await source.eachRecord({ dataStart, rows, limit, signal, onProgress }, (disp, fields) => {
    if (fields.length !== cols && source.kind === 'delimited') { ragged.n++; if (ragged.at == null) { ragged.at = disp; ragged.got = fields.length; } }
    for (let i = 0; i < cols; i++) {
      const a = acc[i]; a.n++;
      const raw = fields[i];
      if (raw == null || raw === '') { a.nulls++; continue; }
      const s = String(raw), t = s.trim();
      if (s !== t) { a.pad++; first(a, 'pad', disp); }
      if (a.distinct.size < 50) a.distinct.add(t);
      const x = parseNum(t, decimal);
      // "1,234" with a decimal POINT doesn't parse — so it's here, among the non-numbers, that it's a thousands separator
      if (Number.isNaN(x) && a.num && decimal === '.' && /^-?\d{1,3}(,\d{3})+(\.\d+)?$/.test(t)) { a.thou++; first(a, 'thou', disp); }
      else if (Number.isNaN(x)) { a.nonNum++; first(a, 'nonNum', disp); if (a.ex.size < 6) a.ex.add(t); if (DQ_DATE_RE.test(t)) a.dateLike++; }
      else {
        if (x < a.min) { a.min = x; a.minCount = 1; a.at.min = disp; } else if (x === a.min) a.minCount++;
        if (a.num && /^0[0-9]/.test(t)) { a.lead++; first(a, 'lead', disp); }
      }
    }
  });
  const out = [];
  if (ragged.n) out.push({ col: -1, name: '(every column)', severity: 'high', issue: 'wrong number of fields', at: ragged.at,
    detail: `${ragged.n} row(s) don't have ${cols} fields — the first, row ${(ragged.at + 1).toLocaleString()}, has ${ragged.got} (a stray delimiter, a broken quote, a short line)` });
  for (let i = 0; i < cols; i++) {
    const a = acc[i], name = schema[i].name, present = a.n - a.nulls;
    const add = (severity, issue, detail, at) => out.push(at == null ? { col: i, name, severity, issue, detail } : { col: i, name, severity, issue, detail, at });
    if (a.n === 0) continue;
    if (a.nulls === a.n) { add('high', 'all blank', 'no values in the sample'); continue; }
    if (a.distinct.size === 1) add('info', 'constant', `every value is "${[...a.distinct][0]}"`);
    if (a.num && a.lead > 0) add('high', 'leading zeros lost', `${a.lead} value(s) like "007" read as numbers — leading zeros dropped (looks like a code, not a number)`, a.at.lead);
    if (a.num && a.nonNum > 0) add('warn', 'non-numeric values', `${a.nonNum} present-but-not-a-number${a.ex.size ? ` (e.g. ${[...a.ex].slice(0, 4).join(', ')})` : ''}`, a.at.nonNum);
    if (a.thou > 0) add('warn', 'thousands separators', `${a.thou} value(s) like "1,234" — check the decimal setting`, a.at.thou);
    if (a.pad > 0) add('warn', 'whitespace padding', `${a.pad} value(s) have leading/trailing spaces (can break filters/joins)`, a.at.pad);
    if (a.num && DQ_SENTINELS.has(a.min) && a.minCount >= 2) add('warn', 'possible sentinel', `min ${a.min} appears ${a.minCount}× — likely a missing-value code, not a real number`, a.at.min);
    if (!a.num && present && a.dateLike / present >= 0.8) add('info', 'dates stored as text', 'values look like dates (lamina has no date type yet — sorts/filters as text)');
    if (a.nulls > 0 && a.nulls / a.n >= 0.5) add('info', 'high blank rate', `${Math.round(100 * a.nulls / a.n)}% blank`);
  }
  const rank = { high: 0, warn: 1, info: 2 };
  out.sort((x, y) => rank[x.severity] - rank[y.severity] || x.col - y.col);
  return out;
}

// Quantiles interpolated from a histogram's bin counts over [min,max] — used by the
// bulk precompute (exact percentiles would need a per-column value buffer). Approximate.
const QUANT_BINS = 4096;   // ≈ quantiles to within (max − min)/4096 — 32 KB a column for the pass
function quantilesFromHist(bins, min, max) {
  const n = bins.length, total = bins.reduce((s, v) => s + v, 0); if (!total) return null;
  const w = (max - min) / n;
  const q = (p) => { const target = p * total; let cum = 0; for (let k = 0; k < n; k++) { if (cum + bins[k] >= target) return min + (k + (bins[k] ? (target - cum) / bins[k] : 0)) * w; cum += bins[k]; } return max; };
  return { p5: q(0.05), p25: q(0.25), p50: q(0.5), p75: q(0.75), p95: q(0.95) };
}

/**
 * BMA-style bulk stats: TWO passes over the file (not 2×columns) computing exact
 * moments + an exact histogram for EVERY column at once, plus histogram-interpolated
 * (≈) quantiles. No per-column value buffers → bounded memory. Pass 1 = moments +
 * categorical freqs + bounds; pass 2 = histogram bins using pass-1 bounds. Each
 * returned st is "lite" (precomputed:true, quantilesApprox:true) and shape-compatible
 * with scanColumnStats so renderStats / the cache treat them the same.
 * @returns {Promise<Array<object|null>>}  per-column st (null for an all-empty column)
 */
async function scanAllColumnStats(source, { schema, dataStart = 0, decimal = '.', rows = null, onProgress, signal } = {}) {
  const cols = schema.length;
  const acc = schema.map((s) => s.type === 'number'
    ? { num: true, count: 0, nulls: 0, bad: 0, zeros: 0, nNum: 0, min: Infinity, max: -Infinity, posMin: Infinity, sum: 0, mean: 0, m2: 0, m3: 0, badSamples: new Set(), lin: null, log: null }
    : { num: false, count: 0, nulls: 0, freq: new Map(), capped: false });
  // pass 1 — moments + bounds (+ categorical freqs)
  await source.eachRecord({ dataStart, rows, signal, onProgress: (b, n) => onProgress && onProgress(b, n * 2) }, (disp, fields) => {
    for (let i = 0; i < cols; i++) {
      const a = acc[i]; a.count++;
      const raw = fields[i];
      if (a.num) {
        if (raw == null || raw === '') { a.nulls++; continue; }
        const x = parseNum(raw, decimal);
        if (Number.isNaN(x)) { a.bad++; if (a.badSamples.size < 12) a.badSamples.add(raw); continue; }
        a.nNum++; if (x === 0) a.zeros++;
        if (x < a.min) a.min = x; if (x > a.max) a.max = x; if (x > 0 && x < a.posMin) a.posMin = x;
        a.sum += x;
        const n1 = a.nNum, delta = x - a.mean, dn = delta / n1, t1 = delta * dn * (n1 - 1);
        a.mean += dn; a.m3 += t1 * dn * (n1 - 2) - 3 * dn * a.m2; a.m2 += t1;
      } else {
        if (raw == null || raw === '') { a.nulls++; continue; }
        const cur = a.freq.get(raw);
        if (cur !== undefined) a.freq.set(raw, cur + 1);
        else if (a.freq.size < 200) a.freq.set(raw, 1);
        else a.capped = true;
      }
    }
  });
  // pass 2 — histogram bins for numeric columns that have a range
  const hcols = [];
  // the ≈ quantiles come from a FINE histogram (QUANT_BINS over [min, max]), not the 40 display bins: on a
  // skewed grade most values share the first display bin and its interpolation is no median at all
  for (let i = 0; i < cols; i++) { const a = acc[i]; if (a.num && a.nNum && a.max > a.min) { a.lin = new Float64Array(HIST_BINS); a.fine = new Float64Array(QUANT_BINS); a.log = (a.posMin > 0 && a.posMin < a.max) ? new Float64Array(HIST_BINS) : null; hcols.push(i); } }
  if (hcols.length) {
    await source.eachRecord({ dataStart, rows, signal, onProgress: (b, n) => onProgress && onProgress(n + b, n * 2) }, (disp, fields) => {
      for (let h = 0; h < hcols.length; h++) {
        const i = hcols[h], a = acc[i], raw = fields[i];
        if (raw == null || raw === '') continue;
        const x = parseNum(raw, decimal); if (Number.isNaN(x)) continue;
        const sp = (a.max - a.min) || 1; let k = Math.floor((x - a.min) / sp * HIST_BINS); if (k >= HIST_BINS) k = HIST_BINS - 1; if (k < 0) k = 0; a.lin[k]++;
        let kf = Math.floor((x - a.min) / sp * QUANT_BINS); if (kf >= QUANT_BINS) kf = QUANT_BINS - 1; if (kf < 0) kf = 0; a.fine[kf]++;
        if (a.log && x > 0) { const l0 = Math.log(a.posMin), ls = (Math.log(a.max) - l0) || 1; let kk = Math.floor((Math.log(x) - l0) / ls * HIST_BINS); if (kk >= HIST_BINS) kk = HIST_BINS - 1; if (kk < 0) kk = 0; a.log[kk]++; }
      }
    });
  }
  return acc.map((a) => {
    if (!a.count) return null;
    if (a.num) {
      const std = a.nNum > 1 ? Math.sqrt(a.m2 / (a.nNum - 1)) : 0;
      const cv = (a.nNum > 1 && a.mean !== 0) ? std / Math.abs(a.mean) : null;
      const skew = (a.nNum > 2 && a.m2 > 0) ? (Math.sqrt(a.nNum) * a.m3) / Math.pow(a.m2, 1.5) : null;
      const histogram = a.lin ? { bins: Array.from(a.lin), min: a.min, max: a.max, log: false } : null;
      const logHistogram = a.log ? { bins: Array.from(a.log), min: a.posMin, max: a.max, log: true } : null;
      const quantiles = a.fine ? quantilesFromHist(a.fine, a.min, a.max) : null;
      return { kind: 'number', count: a.count, nulls: a.nulls, bad: a.bad, badSamples: [...a.badSamples], excluded: 0, excludeZero: false, excludeNeg: false, zeros: a.zeros, cv, skew, n: a.nNum, min: a.nNum ? a.min : null, max: a.nNum ? a.max : null, mean: a.nNum ? a.mean : null, std, sum: a.sum, quantiles, histogram, logHistogram, quantilesApprox: true, precomputed: true };
    }
    const tot = [...a.freq.values()].reduce((s, v) => s + v, 0) || 1;
    const top = [...a.freq.entries()].sort((x, y) => y[1] - x[1]).slice(0, 12).map(([value, n]) => ({ value, n }));
    return { kind: 'string', count: a.count, nulls: a.nulls, distinct: a.freq.size, cappedDistinct: a.capped, top, precomputed: true };
  });
}

// ── src/detect.js ──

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
function detectKind(sample, { sniff, force, name } = {}) {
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

// ── src/provider.js ──

// @gcu/lamina — provider: adapt a RecordViewSource to the @gcu/loom cell-provider
// contract (read-only). loom's PENDING sentinel is INJECTED (the consumer imports
// it from @gcu/loom and passes it in) so this stays decoupled from loom's bundle —
// the strata-provider trick, extended to the windowed/PENDING case.


/**
 * @param {object} vs  a RecordViewSource (viewsource.js)
 * @param {object} opts  { PENDING }  — loom's PENDING sentinel (required for windowing)
 * @returns a loom provider: dims / cellAt / header / rowHeader / onReady
 */
function createLaminaProvider(vs, { PENDING } = {}) {
  return {
    dims() { return { rows: vs.rowCount(), cols: vs.cols }; },
    cellAt(r, c) {
      const row = vs.rowAt(r);
      if (row === LOADING) return PENDING;          // block not loaded → loom draws a placeholder
      if (row == null) return null;                  // out of range → blank
      const v = row[c];
      if (v == null || v === '') return null;        // empty cell → blank
      return { value: v, state: 'raw', type: vs.colType(c), style: { text: v } };
    },
    header(c) { return vs.header(c); },
    rowHeader(r) { return vs.rowHeaderAt ? vs.rowHeaderAt(r) : r + 1; },   // filtered view reports the original row #
    onReady(cb) { return vs.onReady(cb); },
  };
}

// ── src/raw.js ──

// @gcu/lamina — raw: the bytes of a file as they are, as LINES or as HEX — the answer to "why
// is this being read wrong?". Both are windowed exactly like the table view (a block LRU over
// `readRange`), so a raw view of a 50 GB file costs what a table view of it costs.
//
// LINES ride a text-kind source (one block-index entry per K lines — source.js with kind 'text').
// Each row is [offset, line]: the line's byte offset in the file, and its text with the invisible
// made visible — tab ⇥, other control characters as their ␀-block glyphs, a byte-order mark, a
// no-break space ⍽, trailing spaces ·, and the line ending itself (␍␊ / ␊; nothing on a last line
// that has none). A cursor gives filter / find / export the same [offset, line] fields, so "line
// matches …" is a streaming grep. A line longer than the read window is cut and says so.
//
// HEX needs no index at all: row r is the 16 bytes at offset 16·r. Each row is [offset (hex),
// the bytes in hex, the bytes as text ('.' for the unprintable)].


const NL$raw = 10, CR$raw = 13, SP = 32;

/** The text of one line with the invisible made visible. */
function visibleText(text) {
  let out = '';
  for (let i = 0; i < text.length; i++) {
    const ch = text.charCodeAt(i);
    if (ch === 9) out += '⇥';
    else if (ch < 32) out += String.fromCharCode(0x2400 + ch);       // ␀ ␁ … ␟
    else if (ch === 0x7f) out += '␡';
    else if (ch === 0xfeff) out += '⟨BOM⟩';
    else if (ch === 0xa0) out += '⍽';                                // a no-break space — the classic invisible CSV bug
    else out += text[i];
  }
  // trailing spaces are invisible and matter (a "OXIDE " that never equals "OXIDE")
  let k = out.length; while (k > 0 && out.charCodeAt(k - 1) === SP) k--;
  return k < out.length ? out.slice(0, k) + '·'.repeat(out.length - k) : out;
}

const decoders = {};
const dec = (enc) => decoders[enc || 'utf-8'] || (decoders[enc || 'utf-8'] = new TextDecoder(enc || 'utf-8', { fatal: false }));

// Split a block's bytes into lines: [{ start, end, eol }] — end excludes the terminator, eol is
// '␍␊' | '␊' | '' (a final line without one).
function linesOf(bytes, complete) {
  const out = [];
  let s = 0;
  for (let i = 0; i < bytes.length; i++) {
    if (bytes[i] !== NL$raw) continue;
    const crlf = i > s && bytes[i - 1] === CR$raw;
    out.push({ start: s, end: crlf ? i - 1 : i, eol: crlf ? '␍␊' : '␊' });
    s = i + 1;
  }
  if (s < bytes.length) out.push({ start: s, end: bytes.length, eol: '', cut: !complete });
  return out;
}

const lineText = (bytes, l, enc) => visibleText(dec(enc).decode(bytes.subarray(l.start, l.end))) + l.eol + (l.cut ? ' … (the line goes on — see hex)' : '');

/**
 * A raw-LINES view source over a text-kind source (source.js, kind 'text').
 * @param {object} src   { blockSize, blockOffsets, rowCount, totalBytes, readRange, encoding }
 * @param {object} opts  { cacheBlocks, maxBlockBytes } — a block wider than maxBlockBytes is read only
 *                       that far (its lines past the window show as cut / unread)
 */
function createRawLinesView(src, { cacheBlocks = 8, maxBlockBytes = 8 << 20 } = {}) {
  const K = src.blockSize, enc = src.encoding;
  const cache = new Map(), inflight = new Map(), readyCbs = [];
  const notify = () => { for (const cb of readyCbs) { try { cb(); } catch (e) { console.error('[lamina] onReady threw', e); } } };
  const span = (b) => { const s = src.blockOffsets[b]; const e = b + 1 < src.blockOffsets.length ? src.blockOffsets[b + 1] : src.totalBytes; return [s, e]; };
  function loadBlock(b) {
    if (cache.has(b)) return Promise.resolve();
    if (inflight.has(b)) return inflight.get(b);
    const [s, e] = span(b), len = Math.min(e - s, maxBlockBytes);
    const p = Promise.resolve(src.readRange(s, len)).then((bytes) => {
      const ls = linesOf(bytes, len === e - s);
      const rows = ls.map((l) => [String(s + l.start), lineText(bytes, l, enc)]);
      cache.set(b, rows);
      while (cache.size > cacheBlocks) cache.delete(cache.keys().next().value);
      inflight.delete(b); notify();
    }, (err) => { inflight.delete(b); console.error('[lamina] raw block failed', err); });
    inflight.set(b, p);
    return p;
  }
  const schema = [{ name: 'offset', type: 'number' }, { name: 'line', type: 'string' }];
  return {
    kind: 'raw', cols: 2, schema,
    rowCount() { return src.rowCount; },
    rowAt(r) {
      if (r < 0 || r >= src.rowCount) return null;
      const b = Math.floor(r / K);
      if (cache.has(b)) { const rows = cache.get(b); cache.delete(b); cache.set(b, rows); return rows[r - b * K] || ['', '(in a very long stretch — not read; see hex)']; }
      loadBlock(b);
      return LOADING;
    },
    async ensureRow(r) { if (r >= 0 && r < src.rowCount) await loadBlock(Math.floor(r / K)); return this.rowAt(r); },
    header(c) { return { label: schema[c].name, type: schema[c].type }; },
    colType(c) { return schema[c].type; },
    onReady(cb) { readyCbs.push(cb); return () => { const i = readyCbs.indexOf(cb); if (i >= 0) readyCbs.splice(i, 1); }; },
  };
}

/**
 * The record cursor for raw lines (the cursor.js contract): fields = [offset, line], locator =
 * (offset, length). Filter / find / export run on it unchanged. eachRecord gives the line's own text (what a
 * filter and an export want); readByLoc gives it made visible (what a filtered view shows).
 */
function installRawCursor(src, { maxBlockBytes = 8 << 20 } = {}) {
  const K = src.blockSize, enc = src.encoding, nBlocks = src.blockOffsets.length;
  const cur = {
    kind: 'raw', rowCount: src.rowCount, blockSize: K, blockOffsets: src.blockOffsets, totalBytes: src.totalBytes, readRange: src.readRange,
    async eachRecord({ dataStart = 0, rows = null, onProgress, limit = Infinity, signal } = {}, visit) {
      let sp = 0, seen = 0;
      for (let b = 0; b < nBlocks; b++) {
        if (signal && signal.aborted) throw new DOMException('Scan aborted', 'AbortError');
        if (rows) { if (sp >= rows.length) break; if (Math.floor((rows[sp] + dataStart) / K) > b) continue; }
        const s = src.blockOffsets[b], e = b + 1 < nBlocks ? src.blockOffsets[b + 1] : src.totalBytes, len = Math.min(e - s, maxBlockBytes);
        const bytes = await src.readRange(s, len);
        const ls = linesOf(bytes, len === e - s);
        for (let i = 0; i < ls.length; i++) {
          const srcRow = b * K + i; if (srcRow >= src.rowCount) break;
          const disp = srcRow - dataStart; if (disp < 0) continue;
          if (rows) { while (sp < rows.length && rows[sp] < disp) sp++; if (sp >= rows.length || rows[sp] !== disp) continue; sp++; }
          const l = ls[i];
          // the FILE's text, not the display's: a filter (`line matches "OXIDE$"`) and an export see the line as
          // written — no ⇥ · ␊ glyphs, no line end. The glyphs are for looking (rowAt, readByLoc).
          const rv = visit(disp, [String(s + l.start), dec(enc).decode(bytes.subarray(l.start, l.end))], s + l.start, l.end - l.start + (l.eol === '␍␊' ? 2 : l.eol ? 1 : 0));
          if (rv && rv.then) await rv;
          if (++seen >= limit) return;
        }
        if (onProgress) onProgress(b + 1, nBlocks);
        if (rows && sp >= rows.length) break;
      }
    },
    async readByLoc(off, len) {
      const bytes = await src.readRange(off, len);
      const ls = linesOf(bytes, true);
      return ls.length ? [String(off), lineText(bytes, ls[0], enc)] : [String(off), ''];
    },
  };
  return cur;
}

/** The 0-based line holding byte `off` (binary search on the block index, then a count within the block). */
async function lineOfOffset(src, off) {
  const bo = src.blockOffsets;
  let lo = 0, hi = bo.length - 1;
  while (lo < hi) { const mid = (lo + hi + 1) >> 1; if (bo[mid] <= off) lo = mid; else hi = mid - 1; }
  const s = bo[lo];
  if (off <= s) return lo * src.blockSize;
  const bytes = await src.readRange(s, off - s);
  let n = 0; for (let i = 0; i < bytes.length; i++) if (bytes[i] === NL$raw) n++;
  return Math.min(src.rowCount - 1, lo * src.blockSize + n);
}

/** The byte offset where record `rec` starts in a block source (any kind — uses its own splitting rule). */
async function recordOffset(src, rec, splitPos) {
  const K = src.blockSize, b = Math.floor(rec / K);
  const s = src.blockOffsets[b];
  if (rec === b * K) return s;
  const e = b + 1 < src.blockOffsets.length ? src.blockOffsets[b + 1] : src.totalBytes;
  const pos = splitPos(await src.readRange(s, e - s));
  return s + (pos[rec - b * K] ? pos[rec - b * K].start : 0);
}

/** The record holding byte `off` in a block source — the inverse of recordOffset. */
async function recordAtOffset(src, off, splitPos) {
  const bo = src.blockOffsets;
  let lo = 0, hi = bo.length - 1;
  while (lo < hi) { const mid = (lo + hi + 1) >> 1; if (bo[mid] <= off) lo = mid; else hi = mid - 1; }
  const s = bo[lo], e = lo + 1 < bo.length ? bo[lo + 1] : src.totalBytes;
  const pos = splitPos(await src.readRange(s, e - s));
  let i = 0; while (i + 1 < pos.length && s + pos[i + 1].start <= off) i++;
  return Math.min(src.rowCount - 1, lo * src.blockSize + i);
}

const HEX = '0123456789abcdef';
const hex2 = (b) => HEX[b >> 4] + HEX[b & 15];
const hexRow = (bytes, i, off) => {
  let h = '', t = '';
  for (let k = 0; k < 16; k++) {
    if (i + k < bytes.length) { const b = bytes[i + k]; h += hex2(b); t += b >= 32 && b < 127 ? String.fromCharCode(b) : '.'; }
    else h += '  ';
    h += k === 7 ? '  ' : k < 15 ? ' ' : '';
  }
  return [off.toString(16).padStart(8, '0'), h, t];
};

/**
 * A HEX view (+ cursor) over any byte reader: rows of 16 bytes, row r at offset 16·r. No index.
 * @param {object} src  { totalBytes, readRange(off, len) }
 */
function createHexView(src, { cacheBlocks = 16, rowsPerBlock = 4096 } = {}) {
  const N = Math.ceil(src.totalBytes / 16), R = rowsPerBlock, BB = R * 16;
  const cache = new Map(), inflight = new Map(), readyCbs = [];
  const notify = () => { for (const cb of readyCbs) { try { cb(); } catch (e) { console.error('[lamina] onReady threw', e); } } };
  const nb = Math.ceil(N / R);
  async function readBlock(b) { const s = b * BB; return src.readRange(s, Math.min(BB, src.totalBytes - s)); }
  function loadBlock(b) {
    if (cache.has(b)) return Promise.resolve();
    if (inflight.has(b)) return inflight.get(b);
    const p = Promise.resolve(readBlock(b)).then((bytes) => {
      const rows = []; for (let i = 0; i < bytes.length; i += 16) rows.push(hexRow(bytes, i, b * BB + i));
      cache.set(b, rows); while (cache.size > cacheBlocks) cache.delete(cache.keys().next().value);
      inflight.delete(b); notify();
    }, (err) => { inflight.delete(b); console.error('[lamina] hex block failed', err); });
    inflight.set(b, p);
    return p;
  }
  const schema = [{ name: 'offset', type: 'string' }, { name: 'hex', type: 'string' }, { name: 'text', type: 'string' }];
  const view = {
    kind: 'raw', cols: 3, schema,
    rowCount() { return N; },
    rowAt(r) {
      if (r < 0 || r >= N) return null;
      const b = Math.floor(r / R);
      if (cache.has(b)) { const rows = cache.get(b); cache.delete(b); cache.set(b, rows); return rows[r - b * R] || null; }
      loadBlock(b);
      return LOADING;
    },
    async ensureRow(r) { if (r >= 0 && r < N) await loadBlock(Math.floor(r / R)); return this.rowAt(r); },
    header(c) { return { label: schema[c].name, type: schema[c].type }; },
    colType(c) { return schema[c].type; },
    onReady(cb) { readyCbs.push(cb); return () => { const i = readyCbs.indexOf(cb); if (i >= 0) readyCbs.splice(i, 1); }; },
  };
  const cursor = {
    kind: 'raw', rowCount: N, totalBytes: src.totalBytes, readRange: src.readRange,
    async eachRecord({ dataStart = 0, rows = null, onProgress, limit = Infinity, signal } = {}, visit) {
      let sp = 0, seen = 0;
      for (let b = 0; b < nb; b++) {
        if (signal && signal.aborted) throw new DOMException('Scan aborted', 'AbortError');
        if (rows) { if (sp >= rows.length) break; if (Math.floor(rows[sp] / R) > b) continue; }
        const bytes = await readBlock(b);
        for (let i = 0; i < bytes.length; i += 16) {
          const disp = b * R + i / 16 - dataStart; if (disp < 0) continue;
          if (rows) { while (sp < rows.length && rows[sp] < disp) sp++; if (sp >= rows.length || rows[sp] !== disp) continue; sp++; }
          const rv = visit(disp, hexRow(bytes, i, b * BB + i), b * BB + i, Math.min(16, bytes.length - i));
          if (rv && rv.then) await rv;
          if (++seen >= limit) return;
        }
        if (onProgress) onProgress(b + 1, nb);
        if (rows && sp >= rows.length) break;
      }
    },
    async readByLoc(off, len) { return hexRow(await src.readRange(off, len), 0, off); },
  };
  return { view, cursor };
}

// ── src/sample.js ──

// lamina's sample block model — ONE generator for every place that shows it: lamina's File → Open sample,
// the DD-60 edition's MENU → OPEN SAMPLE, and the manual's cover (cover/lcd.mjs). Deterministic (a fixed-seed
// LCG), so every number the manual quotes from it holds on every machine.
//
// 60 × 50 × 40 blocks of 10 × 10 × 5 m from (620000, 7780000, 400): 120,000 rows, written bench by bench from
// the LOWEST (k = 0 → Z = 400). One orebody, centred a little below mid-height. Weathering comes from the TOP:
// OXIDE in the upper quarter of the model, TRANSITION below it, SULPHIDE beneath; a block with no copper or
// gold to speak of is WASTE whatever its depth. ZONE is Z1 at the top to Z5 at the bottom, in 40 m bands.

/** @returns {string} the CSV text (header + 120,000 rows, '\n' line ends, no trailing newline) */
function sampleBlockModel() {
  let s = 987654321;
  const rnd = () => (s = (s * 1103515245 + 12345) & 0x7fffffff, s / 0x7fffffff);
  const randn = () => { let u = 0, v = 0; while (!u) u = rnd(); while (!v) v = rnd(); return Math.sqrt(-2 * Math.log(u)) * Math.cos(2 * Math.PI * v); };
  const nx = 60, ny = 50, nz = 40, x0 = 620000, y0 = 7780000, z0 = 400, cx = nx / 2, cy = ny / 2, cz = nz * 0.45;
  const rows = ['ID,X,Y,Z,dx,dy,dz,Au_gpt,Cu_pct,Ag_gpt,Fe_pct,density,ore_pct,recovery,LITO,ZONE'];
  let id = 1;
  for (let k = 0; k < nz; k++) for (let j = 0; j < ny; j++) for (let i = 0; i < nx; i++) {
    const dxi = (i - cx) / nx, dyj = (j - cy) / ny, dzk = (k - cz) / nz;
    const ore = Math.exp(-(dxi * dxi * 4 + dyj * dyj * 4 + dzk * dzk * 6) * 3);
    const cu = Math.max(0, ore * 1.8 * Math.exp(0.5 * randn()) - 0.02), au = Math.max(0, ore * 1.2 * Math.exp(0.6 * randn()) - 0.01);
    const ag = Math.max(0, cu * 8 * Math.exp(0.4 * randn())), fe = Math.max(1, 8 + ore * 12 + 2 * randn());
    const dens = 2.55 + ore * 0.35 + 0.03 * randn(), rec = Math.min(98, Math.max(60, 78 + ore * 14 + 2 * randn()));
    const orep = Math.min(1, Math.max(0, ore * 1.2));
    const depth = (nz - 1 - k) / nz;   // 0 at the top bench — weathering works down from the surface
    const lito = (cu < 0.05 && au < 0.05) ? 'WASTE' : depth < 0.25 ? 'OXIDE' : depth < 0.45 ? 'TRANSITION' : 'SULPHIDE';
    rows.push([id++, x0 + i * 10, y0 + j * 10, z0 + k * 5, 10, 10, 5, au.toFixed(3), cu.toFixed(3), ag.toFixed(2), fe.toFixed(2), dens.toFixed(3), orep.toFixed(3), rec.toFixed(1), lito, 'Z' + (1 + Math.min(4, Math.floor(depth * 5)))].join(','));
  }
  return rows.join('\n');
}

// ── src/main.js ──

// @gcu/lamina — windowed, read-only viewer for arbitrarily huge files.
// Public surface (manifest-is-truth; @gcu/build bundles from here).

export {
  createRecordScanner,
  scanRecords,
  scanFileToIndex,
  splitRecords,
  splitRecordsPos,
  parseFields,
  parseNum,
  buildMemorySource,
  buildFileSource,
  buildStreamSource,
  buildSourceFromIndex,
  indexOf,
  fileKey,
  installRecordCursor,
  createRecordViewSource,
  LOADING,
  withCalcCursor,
  withCalcView,
  parseFilter,
  scanFilter,
  createResultView,
  scanSortKeys,
  scanColumnStats,
  scanAllColumnStats,
  scanGroupBy,
  scanGradeTonnage,
  scanDataQuality,
  detectKind,
  createLaminaProvider,
  visibleText,
  createRawLinesView,
  installRawCursor,
  lineOfOffset,
  recordOffset,
  recordAtOffset,
  createHexView,
  sampleBlockModel,
};
