// @gcu/expr — predicate: the travelling filter. A predicate is the expression's
// SOURCE text, `{ form: 'expr', src }` — plain JSON, structuredClone-safe — and
// what crosses a realm (a kind:"filter" selection, a saved recipe) is only that
// text. Every receiver re-parses it, so the parser's guards (totality, the
// catastrophic-pattern check) run on the receiving side and an AST built by
// someone else is never walked. The parsed AST is a per-object cache.
//
// This is what @gcu/sift used to be (a separate JS-flavoured predicate language);
// it folded into expr so the GCU has ONE filter language. The function names are
// sift's, so its consumers (strata, plate, gsjs recipes) moved over unchanged.
//
// Semantics are expr's: blank = blank is true, `x != y` is true when exactly one
// side is blank, a bare column filters only when its value is `true`, and
// numeric-looking strings compare as numbers.

import { parse } from './parse.js';
import { evaluate } from './eval.js';
import { deps } from './analyze.js';

const _cache = new WeakMap();   // predicate object → { ast, cols, values }

function _entry(pred) {
  let e = _cache.get(pred);
  if (!e) {
    const ast = parse(_src(pred));
    e = { ast, cols: deps(ast), values: Object.create(null) };   // no prototype: a column may be named __proto__
    _cache.set(pred, e);
  }
  return e;
}

function _src(pred) {
  if (!pred || pred.form !== 'expr' || typeof pred.src !== 'string') {
    throw new Error("predicate: expected { form: 'expr', src: string }");
  }
  return pred.src;
}

/** Parse a filter string → `{ form: 'expr', src }`. Throws ExprParseError on bad syntax. */
export function parsePredicate(str) {
  const pred = { form: 'expr', src: String(str) };
  _entry(pred);                 // parse now, so a bad string fails at the author
  return pred;
}

/**
 * Evaluate a predicate against one row.
 * @param {{form:'expr', src:string}} pred
 * @param {(col:string)=>*} get  resolves a column name → the row's value
 * @returns {boolean}
 */
export function evaluatePredicate(pred, get) {
  const e = _entry(pred), V = e.values;
  for (const c of e.cols) { const v = get(c); V[c] = v === undefined ? null : v; }
  return evaluate(e.ast, V) === true;
}

/** The column names a predicate references (can this receiver satisfy it?). */
export function predicateColumns(pred) {
  return _entry(pred).cols.slice();
}

/** Check a predicate's shape and syntax; throws when it isn't one. Returns true. */
export function validatePredicate(pred) {
  _entry(pred);
  return true;
}

/** The predicate as text (display, audit, round-trip): its source. */
export function predicateToString(pred) {
  return _src(pred);
}
