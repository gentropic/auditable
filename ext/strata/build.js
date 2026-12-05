#!/usr/bin/env node
// Bundle ext/strata/src/ into ext/strata/index.js via @gcu/build (the owned AST
// bundler). strata's filters are @gcu/expr predicates; strata's src/predicate.js is
// a dev/node re-export stub (`export * from ../../expr/src/predicate.js`). We INLINE
// expr's predicate.js (+ the expr modules it imports) so the bundle stays self-contained and
// re-exports the same symbols. Sidecars off: index.js stays a clean self-contained
// ESM (the standalone tool loads it, Works surfaces inline it).
import { bundle } from '../build/src/main.js';

const r = await bundle({
  at: import.meta.url,
  inline: ['../expr/src/predicate.js'],
  sourcemap: false,
  meta: false,
});
console.log(`Built ext/strata/index.js (${(r.code.length / 1024).toFixed(1)} KB, ${r.meta.exports.length} exports)`);
