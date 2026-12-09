// @gcu/expr calcColumns — calculated columns, dependency-ordered.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { calcColumns } from '../ext/expr/src/main.js';

test('new columns append in the order given, values computed per row', () => {
  const cc = calcColumns([{ name: 'ton', expr: 'vol * sg' }], ['vol', 'sg']);
  assert.deepEqual(cc.columns, ['vol', 'sg', 'ton']);
  assert.deepEqual(cc.extend([10, 2.5]), [10, 2.5, 25]);
  assert.deepEqual(cc.errors, []);
});

test('a calc reading a later-listed calc runs after it', () => {
  const cc = calcColumns([
    { name: 'metal', expr: 'ton * fe / 100' },
    { name: 'ton', expr: 'vol * sg' },
  ], ['vol', 'sg', 'fe']);
  assert.deepEqual(cc.columns, ['vol', 'sg', 'fe', 'metal', 'ton']);
  assert.deepEqual(cc.order.map((o) => o.name), ['ton', 'metal']);
  assert.deepEqual(cc.extend([10, 2, 50]), [10, 2, 50, 10, 20]);
});

test('names are case-insensitive', () => {
  const cc = calcColumns([{ name: 'B', expr: 'A + 1' }, { name: 'c', expr: 'b * 2' }], ['a']);
  assert.deepEqual(cc.extend([1]), [1, 2, 4]);
});

test('a calc named after a base column replaces it; its own expr reads the old value', () => {
  const cc = calcColumns([
    { name: 'twice', expr: 'fe * 2' },
    { name: 'fe', expr: 'fe / 100' },
  ], ['fe']);
  assert.deepEqual(cc.columns, ['fe', 'twice']);
  // twice reads fe, and fe is redefined → twice runs after the replacement
  assert.deepEqual(cc.extend([50]), [0.5, 1]);
});

test('a cycle does not throw; the second-reached calc reads blank', () => {
  const cc = calcColumns([{ name: 'a', expr: 'b + 1' }, { name: 'b', expr: 'a + 1' }], ['x']);
  const r = cc.extend([0]);
  assert.equal(r.length, 3);
  assert.deepEqual(cc.order.map((o) => o.name), ['b', 'a']);
  assert.equal(r[2], null);   // b read a before a was written
  assert.equal(r[1], null);   // a = b + 1 = blank + 1 = blank
});

test('a calc that does not compile reads blank and is reported; the rest run', () => {
  const cc = calcColumns([{ name: 'bad', expr: 'fe >' }, { name: 'ok', expr: 'fe + 1' }], ['fe']);
  assert.equal(cc.errors.length, 1);
  assert.equal(cc.errors[0].name, 'bad');
  assert.deepEqual(cc.extend([1]), [1, null, 2]);
});

test('extend returns a new array and leaves the input alone', () => {
  const cc = calcColumns([{ name: 'y', expr: 'x' }], ['x']);
  const row = [7];
  const out = cc.extend(row);
  assert.notEqual(out, row);
  assert.deepEqual(row, [7]);
});

test('decimal comma passes through to compile', () => {
  const cc = calcColumns([{ name: 'y', expr: 'x * 2' }], ['x'], { decimal: ',' });
  assert.deepEqual(cc.extend(['1,5']), ['1,5', 3]);
});
