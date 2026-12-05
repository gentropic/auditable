// @gcu/strata — predicate: re-export of @gcu/expr's predicate facade.
//
// strata's filter box, its checks and the kind:"filter" selections it publishes
// are all expr predicates ({ form: 'expr', src }). This stub keeps view.js /
// table.js / the public API unchanged:
//   • dev/node: re-exports expr's src (the relative import resolves).
//   • build: strata/build.js INLINES ../expr/src/predicate.js (and the expr
//     modules it imports), so strata's bundle stays a self-contained leaf.
// plate gets the evaluator through strata's re-export, never a second copy.

export * from '../../expr/src/predicate.js';
