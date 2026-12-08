// posix-re.js — POSIX regular expressions (BRE and ERE, GNU flavour) as JS RegExp.
//
// grep, sed and awk speak POSIX regexes; JS speaks its own. This translates, so the
// pattern means what it means on a GNU system:
//
//   BRE (grep, sed):     \( \) groups, \{m,n\} intervals, \| \+ \? (GNU), * literal at
//                        the start, ^ and $ anchors only at the ends, + ? ( ) { } | literal
//   ERE (grep -E, sed -E, awk): ( ) | + ? {m,n} are operators, \ escapes them
//   both:                bracket expressions with [:classes:] ([[:alpha:]_]), ] first is
//                        literal, a backslash inside brackets is literal (GNU also takes
//                        \n \t \\ \]); \< \> word edges; \b \B \w \W \s \S (GNU);
//                        \1–\9 backreferences; \n \t; \` \' buffer edges
//
// The translation targets JS without the `u` flag (so `.` is a UTF-16 unit, which is what
// the rest of geas sees too).

const _PRE_CLASS = {
  alpha: 'a-zA-Z', digit: '0-9', alnum: '0-9a-zA-Z', upper: 'A-Z', lower: 'a-z',
  space: ' \\t\\n\\r\\f\\v', blank: ' \\t', punct: '!-\\/:-@\\[-`{-~',
  print: ' -~', graph: '!-~', cntrl: '\\x00-\\x1f\\x7f', xdigit: '0-9A-Fa-f', word: '\\w',
};

const _PRE_JS_SPECIAL = new Set(['\\', '^', '$', '.', '|', '?', '*', '+', '(', ')', '[', ']', '{', '}', '/']);
function _preLit(ch) { return _PRE_JS_SPECIAL.has(ch) ? '\\' + ch : ch; }
function _preClassLit(ch) { return (ch === '\\' || ch === ']' || ch === '[' || ch === '^' || ch === '-') ? '\\' + ch : ch; }

// Parse a bracket expression starting at src[i] === '['. → { js, end } (end = index after ']').
function _preBracket(src, i) {
  let j = i + 1;
  let neg = false;
  if (src[j] === '^') { neg = true; j++; }
  const items = [];   // each: { lo, hi } chars or { cls } js text
  let first = true;
  while (j < src.length) {
    const c = src[j];
    if (c === ']' && !first) break;
    first = false;
    if (c === '[' && (src[j + 1] === ':' || src[j + 1] === '=' || src[j + 1] === '.')) {
      const kind = src[j + 1];
      const close = src.indexOf(kind + ']', j + 2);
      if (close < 0) throw new Error('unterminated [' + kind);
      const name = src.slice(j + 2, close);
      j = close + 2;
      if (kind === ':') {
        if (!(name in _PRE_CLASS)) throw new Error(`invalid character class [:${name}:]`);
        items.push({ cls: _PRE_CLASS[name] });
      } else {
        items.push({ lo: name, hi: name });   // [=a=] / [.a.]: the character itself
      }
      continue;
    }
    let ch = c;
    if (c === '\\' && j + 1 < src.length && 'nt\\]'.includes(src[j + 1])) {
      ch = { n: '\n', t: '\t', '\\': '\\', ']': ']' }[src[j + 1]];
      j += 2;
    } else {
      j++;
    }
    if (src[j] === '-' && src[j + 1] !== undefined && src[j + 1] !== ']') {
      let hi = src[j + 1];
      j += 2;
      if (hi === '[' && src[j] === '.') {               // [a-[.z.]]
        const close = src.indexOf('.]', j + 1);
        hi = src.slice(j + 1, close); j = close + 2;
      }
      items.push({ lo: ch, hi });
    } else {
      items.push({ lo: ch, hi: ch });
    }
  }
  if (j >= src.length) throw new Error('unterminated [');
  let body = '';
  for (const it of items) {
    if (it.cls) body += it.cls;
    else if (it.lo === it.hi) body += _preClassLit(it.lo);
    else body += _preClassLit(it.lo) + '-' + _preClassLit(it.hi);
  }
  if (!body) body = neg ? '' : '(?!)';
  const js = neg ? (body ? `[^${body}]` : '[^]') : (body === '(?!)' ? body : `[${body}]`);
  return { js, end: j + 1 };
}

// Translate a POSIX pattern to JS RegExp source. opts.ere: extended syntax.
export function posixToJs(src, opts = {}) {
  const ere = !!opts.ere;
  let out = '';
  let i = 0;
  let groups = 0;
  // "at the start of an expression": where BRE's * and ERE's * + ? are literal and ^ anchors
  let atStart = true;
  const pushAtom = (s) => { out += s; atStart = false; };
  while (i < src.length) {
    const c = src[i];
    if (c === '\\') {
      const n = src[i + 1];
      i += 2;
      if (n === undefined) { pushAtom('\\\\'); continue; }
      if (!ere && n === '(') { out += '('; groups++; atStart = true; continue; }
      if (!ere && n === ')') { out += ')'; atStart = false; continue; }
      if (!ere && n === '|') { out += '|'; atStart = true; continue; }
      if (!ere && n === '{') {
        const close = src.indexOf('\\}', i);
        if (close < 0) throw new Error('unterminated \\{');
        const iv = src.slice(i, close);
        if (!/^\d*(,\d*)?$/.test(iv)) throw new Error('invalid interval \\{' + iv + '\\}');
        out += '{' + (iv.startsWith(',') ? '0' + iv : iv) + '}';
        i = close + 2;
        continue;
      }
      if (!ere && (n === '+' || n === '?')) { if (atStart) pushAtom('\\' + n); else out += n; continue; }
      if (n === '<') { pushAtom('\\b(?=\\w)'); continue; }
      if (n === '>') { pushAtom('\\b(?<=\\w)'); continue; }
      if (n === '`') { pushAtom('^'); continue; }
      if (n === "'") { pushAtom('$'); continue; }
      if ('bBwWsS'.includes(n)) { pushAtom('\\' + n); continue; }
      if (n >= '1' && n <= '9') { pushAtom('\\' + n); continue; }
      if (n === 'n') { pushAtom('\\n'); continue; }
      if (n === 't') { pushAtom('\\t'); continue; }
      pushAtom(_preLit(n));
      continue;
    }
    if (c === '[') {
      const { js, end } = _preBracket(src, i);
      pushAtom(js);
      i = end;
      continue;
    }
    if (c === '^') {
      if (ere || atStart) { out += '^'; } else { pushAtom('\\^'); }
      i++;
      continue;
    }
    if (c === '$') {
      // BRE: an anchor only at the end of the pattern or of a group / alternative
      const rest = src.slice(i + 1);
      if (ere || rest === '' || rest.startsWith('\\)') || rest.startsWith('\\|')) out += '$';
      else pushAtom('\\$');
      i++;
      continue;
    }
    if (c === '*') {
      if (atStart) pushAtom('\\*'); else out += '*';
      i++;
      continue;
    }
    if (c === '.') {
      // any character — newline and \r included, as in GNU sed's pattern space
      // (JS's `.` stops at both)
      pushAtom('[^]');
      i++;
      continue;
    }
    if (ere) {
      if (c === '(') { out += '('; groups++; atStart = true; i++; continue; }
      if (c === ')') { out += ')'; atStart = false; i++; continue; }
      if (c === '|') { out += '|'; atStart = true; i++; continue; }
      if (c === '+' || c === '?') { if (atStart) pushAtom('\\' + c); else out += c; i++; continue; }
      if (c === '{') {
        const m = /^\{(\d*)(,(\d*))?\}/.exec(src.slice(i));
        if (m && !atStart && (m[1] !== '' || m[3])) {
          out += '{' + (m[1] === '' ? '0' : m[1]) + (m[2] ? ',' + (m[3] ?? '') : '') + '}';
          i += m[0].length;
        } else {
          pushAtom('\\{'); i++;
        }
        continue;
      }
    }
    pushAtom(_preLit(c));
    i++;
  }
  return out;
}

// A JS RegExp for a POSIX pattern. flags: JS flags ('i', 'g', 'm', …).
export function posixRegExp(src, opts = {}, flags = '') {
  return new RegExp(posixToJs(src, opts), flags);
}

export function escapeRegExp(s) {
  return s.replace(/[.*+?^${}()|[\]\\\/]/g, '\\$&');
}
