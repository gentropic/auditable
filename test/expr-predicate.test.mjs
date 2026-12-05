// @gcu/expr predicate facade — the travelling filter ({ form:'expr', src }) that
// replaced @gcu/sift: parse, evaluate, columns, validate, round-trip, plus the
// C/JS spellings sift users typed (`!`, `===`, `!==`, `null`). Pure; zero DOM.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import {
  parsePredicate, evaluatePredicate, predicateColumns, validatePredicate, predicateToString,
} from '../ext/expr/src/predicate.js';
import * as bundle from '../ext/expr/index.js';

const rowGet = (row) => (col) => row[col];
const evalOn = (str, row) => evaluatePredicate(parsePredicate(str), rowGet(row));

test('parse: a predicate is its source text, plain JSON', () => {
  const p = parsePredicate('grade > 2');
  assert.deepEqual(p, { form: 'expr', src: 'grade > 2' });
  assert.deepEqual(structuredClone(p), p);
  assert.deepEqual(JSON.parse(JSON.stringify(p)), p);
});

test('parse: rejects what expr rejects, at the author', () => {
  assert.throws(() => parsePredicate('Math.log(x) > 0'));
  assert.throws(() => parsePredicate('grade >'));
  assert.throws(() => parsePredicate('grade > > 2'));
  assert.throws(() => parsePredicate('name matches "(a+)+$"'), /backtrack/);
});

test('evaluate: comparisons + logic + strings, both spellings', () => {
  assert.equal(evalOn('grade > 2', { grade: 2.5 }), true);
  assert.equal(evalOn('grade > 2', { grade: 1.5 }), false);
  assert.equal(evalOn('dom == "ox"', { dom: 'ox' }), true);
  assert.equal(evalOn("dom = 'ox'", { dom: 'sulf' }), false);
  assert.equal(evalOn('dom == "sulf" && grade < 2', { dom: 'sulf', grade: 1.1 }), true);
  assert.equal(evalOn('grade <= 2 or dom == "ox"', { grade: 5, dom: 'ox' }), true);
  assert.equal(evalOn('a > 1 || b && c', { a: 0, b: true, c: true }), true);   // && binds tighter
  assert.equal(evalOn('(a > 1 || b) && c', { a: 5, b: false, c: false }), false);
});

test('the C/JS spellings: !, ===, !==, null', () => {
  assert.equal(evalOn('!(grade > 2)', { grade: 1 }), true);
  assert.equal(evalOn('a > 0 && !(b > 0)', { a: 1, b: 0 }), true);
  assert.equal(evalOn('!(x > 1) || !(y > 1)', { x: 5, y: 0 }), true);   // strata's "show failures" shape
  assert.equal(evalOn('a === 1', { a: 1 }), true);
  assert.equal(evalOn('a !== 1', { a: 2 }), true);
  assert.equal(evalOn('grade == null', { grade: null }), true);
  assert.equal(evalOn('grade != null', { grade: 3 }), true);
  assert.deepEqual(predicateColumns(parsePredicate('grade == null')), ['grade']);   // null is not a column
  assert.equal(evalOn('a != 1', { a: 1 }), false);                                  // != still lexes as one op
});

test('evaluate: blank semantics are expr\'s', () => {
  assert.equal(evalOn('grade > 2', { grade: null }), false);   // ordering on blank → no match
  assert.equal(evalOn('grade != 2', { grade: null }), true);   // blank is not 2
  assert.equal(evalOn('grade == null', { grade: '' }), true);  // '' and NaN are blank too
  assert.equal(evalOn('grade == null', { grade: NaN }), true);
  assert.equal(evalOn('missing > 1', {}), false);
});

test('evaluate: arithmetic, numeric strings, bare boolean columns', () => {
  assert.equal(evalOn('grade * tonnes > 100', { grade: 4, tonnes: 30 }), true);
  assert.equal(evalOn('grade > 10', { grade: '9.5' }), false);   // a CSV string compares as a number
  assert.equal(evalOn('flag', { flag: true }), true);
  assert.equal(evalOn('flag', { flag: false }), false);
  assert.equal(evalOn('flag', { flag: 1 }), false);              // only true filters
  assert.equal(evalOn('dom in ("ox", "sulf")', { dom: 'ox' }), true);
  assert.equal(evalOn('g between 1 and 5', { g: 9 }), false);
});

test('a predicate that crossed a realm evaluates (re-parsed from its text)', () => {
  const sent = structuredClone(parsePredicate('grade >= 2 && dom != "waste"'));
  assert.equal(evaluatePredicate(sent, rowGet({ grade: 3, dom: 'ox' })), true);
  assert.equal(evaluatePredicate(sent, rowGet({ grade: 3, dom: 'waste' })), false);
});

test('a column named like an Object.prototype member is just a column', () => {
  assert.equal(evalOn('constructor > 1', { constructor: 2 }), true);
  assert.equal(evaluatePredicate(parsePredicate('constructor > 1'), () => undefined), false);   // absent → blank, not Object
});

test('predicateColumns: the referenced columns', () => {
  assert.deepEqual(predicateColumns(parsePredicate('grade * tonnes > 100 && dom == "ox"')).sort(),
    ['dom', 'grade', 'tonnes']);
});

test('validatePredicate: accepts predicates, rejects anything else', () => {
  assert.equal(validatePredicate(parsePredicate('grade > 2')), true);
  assert.equal(validatePredicate({ form: 'expr', src: 'a < b' }), true);
  assert.throws(() => validatePredicate({ form: 'spec', root: { op: '>', left: { col: 'a' }, right: { lit: 1 } } }), /form: 'expr'/);
  assert.throws(() => validatePredicate({ form: 'expr', src: 'a >' }));
  assert.throws(() => validatePredicate(null));
});

test('predicateToString round-trips', () => {
  for (const s of ['grade > 2', 'dom == "ox" && grade < 2', '(a || b) && c', 'grade != null']) {
    assert.deepEqual(parsePredicate(predicateToString(parsePredicate(s))), parsePredicate(s));
  }
});

test('the bundle exports the facade', () => {
  for (const k of ['parsePredicate', 'evaluatePredicate', 'predicateColumns', 'validatePredicate', 'predicateToString']) {
    assert.equal(typeof bundle[k], 'function', k);
  }
  assert.equal(bundle.evaluatePredicate(bundle.parsePredicate('!(a > 1)'), () => 0), true);
});
