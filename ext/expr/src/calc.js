// @gcu/expr — calculated columns: a list of `{ name, expr }` compiled against a
// table's columns, ordered so a calc that reads another calc runs after it, and
// applied to one positional row at a time.
//
//   const cc = calcColumns([{ name: 'metal', expr: 'ton * fe / 100' },
//                           { name: 'ton',   expr: 'vol * sg' }], ['vol', 'sg', 'fe']);
//   cc.columns      → ['vol', 'sg', 'fe', 'metal', 'ton']   (base + new calcs, in the order given)
//   cc.extend(row)  → a NEW array of cc.columns.length — the row plus its calc values
//
// The rules (the ones micro's calc columns already follow — the shared copy of them):
// - Names are CASE-INSENSITIVE, like expr's field binding.
// - A calc whose name is a base column REPLACES that column (its slot); its own
//   expression reads the old value, and calcs that read the name see the new one.
// - Order by dependency, not by listing: `deps` decides. A cycle doesn't throw —
//   the calc reached second reads the other's slot before it is written: blank for
//   a new column, the base value for a replaced one.
// - A calc that won't compile reads blank and is reported in `errors`; the rest run.
//
// `opts` passes through to compile (e.g. `{ decimal: ',' }`).

import { compile } from './compile.js';
import { deps } from './analyze.js';

export function calcColumns(calcs, columns, opts = {}) {
  const base = (columns || []).map((c) => (typeof c === 'string' ? c : c && c.name));
  const slotOf = new Map();
  base.forEach((n, i) => { const k = String(n).toLowerCase(); if (!slotOf.has(k)) slotOf.set(k, i); });
  const out = base.slice();
  const items = (calcs || []).map((c, idx) => {
    const name = String(c.name), k = name.toLowerCase();
    let slot = slotOf.get(k);
    if (slot === undefined) { slot = out.length; out.push(name); slotOf.set(k, slot); }
    return { name, key: k, expr: c.expr, slot, idx };
  });

  // dependency order (depth-first; an in-progress node is skipped → the cycle rule above)
  const byKey = new Map();
  for (const it of items) byKey.set(it.key, it);           // a repeated name: the last definition wins
  const state = new Map(), order = [];
  const visit = (it) => {
    if (state.has(it)) return;
    state.set(it, 0);
    let ds = [];
    try { ds = deps(it.expr, opts); } catch { /* reported at compile */ }
    for (const d of ds) {
      const dep = byKey.get(String(d).toLowerCase());
      if (dep && dep !== it) visit(dep);
    }
    state.set(it, 1);
    order.push(it);
  };
  for (const it of items) if (byKey.get(it.key) === it) visit(it);

  const errors = [];
  const BLANK = () => null;
  const steps = order.map((it) => {
    let fn;
    try { fn = compile(it.expr, out, opts); }
    catch (e) { errors.push({ name: it.name, message: String((e && e.message) || e) }); fn = BLANK; }
    return { name: it.name, slot: it.slot, expr: it.expr, fn };
  });

  const n = out.length, nb = base.length;
  function extend(fields) {
    const row = new Array(n);
    for (let i = 0; i < nb; i++) { const v = fields[i]; row[i] = v === undefined ? null : v; }
    for (let i = nb; i < n; i++) row[i] = null;
    for (const s of steps) row[s.slot] = s.fn(row);
    return row;
  }

  return {
    columns: out,
    order: steps.map(({ name, slot, expr }) => ({ name, slot, expr })),
    errors,
    extend,
  };
}
