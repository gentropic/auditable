#!/usr/bin/env node
// The workspace layout (core/rails.c) against @gcu/rails itself: random sequences of operations -- tabs added (to the
// default place, into a stack, as a new stack inserted in a split or beside a node, into a float, as a new float),
// moved, closed, activated, floated; floats moved, raised, minimized, maximized; nodes folded; splitters dragged --
// applied to rails's own state.js (with api.js's operations, as written there) and to the C port; after every one, the
// two layouts compared (structure, tabs, the shown one, weights to 2e-3, fixed sizes, floats). Then each C layout
// written as text and read back must be the same layout.
//   node tools/starstereo/test/railstest.mjs [SEQUENCES]
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'railstest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'railstest.exe' : 'railstest');
const core = path.join(root, 'core');
execFileSync('clang', ['-std=c89', '-O2', '-Wall', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'railstest.c'), path.join(core, 'rails.c'), path.join(core, 'fixmath.c')], { stdio: 'inherit' });
const R = await import(pathToFileURL(path.join(root, '..', '..', 'ext', 'rails', 'src', 'state.js')).href);

let fails = 0;
const check = (what, ok, detail) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}${detail ? ': ' + detail : ''}`); if (!ok) fails++; };

// ---- rails, as api.js does it (insertAtTarget, addTab, closeTab, moveTab, floatTab, the float toggles, toggleCollapsed) ----
function insertAtTarget(state, tab, target) {
  switch (target.to) {
    case 'default': {
      const first = R.dockStacks(state)[0];
      if (first) return insertAtTarget(state, tab, { to: 'stack', stackId: first.id });
      const stack = { id: R.freshId(state, 's'), tabs: [tab], active: tab.id };
      if (state.root) R.placeStack(state, { to: 'split', nodeId: state.root.id, side: 'right' }, stack);
      else state.root = stack;
      return;
    }
    case 'stack': {
      const stack = R.findStack(state, target.stackId).stack;
      const at = target.at == null ? stack.tabs.length : target.at;
      stack.tabs.splice(at, 0, tab); stack.active = tab.id; return;
    }
    case 'insert': case 'split': {
      const stack = { id: R.freshId(state, 's'), tabs: [tab], active: tab.id };
      R.placeStack(state, target, stack); return;
    }
    case 'float': {
      const float = R.findFloat(state, target.floatId);
      const at = target.at == null ? float.stack.tabs.length : target.at;
      float.stack.tabs.splice(at, 0, tab); float.stack.active = tab.id; return;
    }
    case 'new-float': {
      const maxZ = Math.max(0, ...(state.floats || []).map((f) => f.z));
      const stack = { id: R.freshId(state, 's'), flex: 1, tabs: [tab], active: tab.id };
      state.floats.push({ id: R.freshId(state, 'f'), stack, x: target.x ?? 80, y: target.y ?? 80, w: target.w ?? 400, h: target.h ?? 300, z: maxZ + 1 });
    }
  }
}
const take = (state, tabId) => {                        // (moveTab / floatTab's removal, as written in api.js)
  const hit = R.findTab(state, tabId);
  hit.stack.tabs.splice(hit.idx, 1);
  if (hit.stack.active === tabId && hit.stack.tabs.length) hit.stack.active = hit.stack.tabs[Math.max(0, hit.idx - 1)].id;
  return hit.tab;
};
const J = {
  add(state, id, t) { insertAtTarget(state, { id, title: 't' + id }, t); },
  move(state, id, t) { const tab = take(state, id); insertAtTarget(state, tab, t); R.cleanup(state); },
  close(state, id) { R.removeTabFromStack(state, id); R.cleanup(state); },
  activate(state, id) { R.findTab(state, id).stack.active = id; },
  float(state, id, x, y, w, h) {
    const tab = take(state, id);
    const maxZ = Math.max(0, ...state.floats.map((f) => f.z));
    const stack = { id: R.freshId(state, 's'), flex: 1, tabs: [tab], active: tab.id };
    state.floats.push({ id: R.freshId(state, 'f'), stack, x, y, w, h, z: maxZ + 1 });
    R.cleanup(state);
  },
  bounds(f, x, y, w, h) { Object.assign(f, { x, y, w, h }); },
  raise(state, f) { const maxZ = Math.max(0, ...state.floats.map((g) => g.z)); if (f.z >= maxZ) return; f.z = maxZ + 1; },
  min(f) { f.minimized = !f.minimized; },
  max(f) {
    if (!f.maximized) { f._preMax = { x: f.x, y: f.y, w: f.w, h: f.h }; f.maximized = true; Object.assign(f, { x: 0, y: 0, w: 1000, h: 700 }); }
    else { const snap = f._preMax || { x: 80, y: 80, w: 400, h: 300 }; f.maximized = false; Object.assign(f, snap); delete f._preMax; }
  },
  collapse(node) { node.collapsed = !node.collapsed; },
  splitat(split, idx, f) { const a = split.children[idx], b = split.children[idx + 1]; const total = (a.flex ?? 1) + (b.flex ?? 1); a.flex = (f / 1000) * total; b.flex = total - a.flex; },
};
// a node named by a tab: the k-th ancestor of the stack holding it
function ancestorJ(state, tab, k) {
  let node = R.findTab(state, tab).stack;
  while (k-- > 0) { const hit = R.findNode(state, node.id); if (!hit || !hit.parent) return null; node = hit.parent; }
  return node;
}
function depthJ(state, tab) { let d = 0; while (ancestorJ(state, tab, d + 1)) d++; return d; }

// the canonical form both print
const cnode = (n) => R.isSplit(n)
  ? { d: n.dir, f: n.flex ?? null, s: n.size ?? null, x: n.collapsed ? 1 : 0, c: n.children.map(cnode) }
  : { t: n.tabs.map((t) => t.id), a: n.active, f: n.flex ?? null, s: n.size ?? null, x: n.collapsed ? 1 : 0 };
const canon = (state) => ({ root: state.root ? cnode(state.root) : null, floats: state.floats.map((f) => ({ x: f.x, y: f.y, w: f.w, h: f.h, z: f.z, min: f.minimized ? 1 : 0, max: f.maximized ? 1 : 0, st: cnode(f.stack) })) });
function same(a, b, where = '') {
  if (typeof a === 'number' && typeof b === 'number') return Math.abs(a - b) < 2e-3 ? null : `${where}: ${a} vs ${b}`;
  if (a === null || b === null || typeof a !== 'object') return a === b ? null : `${where}: ${JSON.stringify(a)} vs ${JSON.stringify(b)}`;
  if (Array.isArray(a) !== Array.isArray(b)) return `${where}: shape`;
  const keys = new Set([...Object.keys(a), ...Object.keys(b)]);
  for (const k of keys) { const d = same(a[k], b[k], `${where}.${k}`); if (d) return d; }
  return null;
}

// ---- the random sequences ----
let seed = 1993;
const rnd = () => { seed |= 0; seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
const pick = (a) => a[Math.floor(rnd() * a.length)];
const SIDES = ['left', 'right', 'top', 'bottom'];
const seqs = +(process.argv[2] || 60), steps = 40;
let compared = 0, mismatch = null;
for (let q = 0; q < seqs && !mismatch; q++) {
  const state = R.emptyState(); state.floats = [];
  let nextTab = 1;
  const ops = [];
  for (let st = 0; st < steps; st++) {
    const tabs = []; R.dockStacks(state).forEach((s) => s.tabs.forEach((t) => tabs.push(t.id))); state.floats.forEach((f) => f.stack.tabs.forEach((t) => tabs.push(t.id)));
    const floatTabs = []; state.floats.forEach((f) => f.stack.tabs.forEach((t) => floatTabs.push(t.id)));
    const dockTabs = tabs.filter((t) => !floatTabs.includes(t));
    // a target, both ways: [rails's, the C harness's words]
    const target = () => {
      const kinds = ['default'];
      if (tabs.length) kinds.push('stack', 'stack', 'split', 'split');
      if (dockTabs.some((t) => depthJ(state, t) >= 1)) kinds.push('insert');
      if (floatTabs.length) kinds.push('float');
      if (state.floats.length < 4) kinds.push('newfloat');
      const k = pick(kinds);
      if (k === 'default') return [{ to: 'default' }, 'default'];
      if (k === 'stack') { const t = pick(tabs), s = R.findTab(state, t).stack, at = Math.floor(rnd() * (s.tabs.length + 1)); return [{ to: 'stack', stackId: s.id, at }, `stack ${t} ${at}`]; }
      if (k === 'float') { const t = pick(floatTabs), f = R.findTab(state, t).float, at = Math.floor(rnd() * (f.stack.tabs.length + 1)); return [{ to: 'float', floatId: f.id, at }, `float ${t} ${at}`]; }
      if (k === 'insert') { const t = pick(dockTabs.filter((u) => depthJ(state, u) >= 1)), kk = 1 + Math.floor(rnd() * depthJ(state, t)), n = ancestorJ(state, t, kk), at = Math.floor(rnd() * (n.children.length + 1)); return [{ to: 'insert', splitId: n.id, at }, `insert ${t}:${kk} ${at}`]; }
      if (k === 'split') {
        const side = Math.floor(rnd() * 4);
        if (!dockTabs.length || rnd() < 0.2) return [{ to: 'split', nodeId: state.root ? state.root.id : null, side: SIDES[side] }, `split root ${side}`];
        const t = pick(dockTabs), kk = Math.floor(rnd() * (depthJ(state, t) + 1));
        return [{ to: 'split', nodeId: ancestorJ(state, t, kk).id, side: SIDES[side] }, `split ${t}:${kk} ${side}`];
      }
      const x = 10 + Math.floor(rnd() * 300), y = 10 + Math.floor(rnd() * 200), w = 200 + Math.floor(rnd() * 200), h = 150 + Math.floor(rnd() * 100);
      return [{ to: 'new-float', x, y, w, h }, `newfloat ${x} ${y} ${w} ${h}`];
    };
    const r = rnd();
    let line;
    if (!tabs.length || (tabs.length < 12 && r < 0.35)) {
      const [t, words] = target(); const id = nextTab++;
      J.add(state, id, t); line = `add ${id} ${words}`;
    } else if (r < 0.55) {
      const id = pick(tabs), [t, words] = target();
      J.move(state, id, t); line = `move ${id} ${words}`;
    } else if (r < 0.62) { const id = pick(tabs); J.close(state, id); line = `close ${id}`; }
    else if (r < 0.68) { const id = pick(tabs); J.activate(state, id); line = `activate ${id}`; }
    else if (r < 0.74 && state.floats.length < 4) { const id = pick(tabs), x = Math.floor(rnd() * 300), y = Math.floor(rnd() * 200); J.float(state, id, x, y, 320, 240); line = `float ${id} ${x} ${y} 320 240`; }
    else if (r < 0.84 && floatTabs.length) {
      const id = pick(floatTabs), f = R.findTab(state, id).float, w = pick(['bounds', 'raise', 'min', 'max']);
      if (w === 'bounds') { const x = Math.floor(rnd() * 300), y = Math.floor(rnd() * 200); J.bounds(f, x, y, 300, 200); line = `bounds ${id} ${x} ${y} 300 200`; }
      else { if (w === 'raise') J.raise(state, f); else J[w](f); line = `${w} ${id}`; }
    } else {
      const deep = dockTabs.filter((t) => depthJ(state, t) >= 1);
      if (!deep.length) continue;
      const t = pick(deep);
      if (rnd() < 0.4) { const kk = Math.floor(rnd() * depthJ(state, t)); J.collapse(ancestorJ(state, t, kk)); line = `collapse ${t}:${kk}`; }
      else { const kk = 1 + Math.floor(rnd() * depthJ(state, t)), n = ancestorJ(state, t, kk), idx = Math.floor(rnd() * (n.children.length - 1)), f = 100 + Math.floor(rnd() * 800); J.splitat(n, idx, f); line = `splitat ${t}:${kk} ${idx} ${f}`; }
    }
    ops.push({ line, want: JSON.parse(JSON.stringify(canon(state))) });
  }
  // the same sequence through C
  const out = execFileSync(exe, { input: ops.map((o) => o.line).join('\n') + '\nreread\n', encoding: 'utf8' }).trim().split(/\r?\n/);
  for (let i = 0; i < ops.length; i++) {
    compared++;
    if (out[i] === 'refused' || out[i].startsWith('?')) { mismatch = `sequence ${q}, step ${i} (${ops[i].line}): the C port refused`; break; }
    const d = same(JSON.parse(out[i]), ops[i].want);
    if (d) { mismatch = `sequence ${q}, step ${i} (${ops[i].line}) ${d}\n  ops: ${ops.slice(0, i + 1).map((o) => o.line).join(' | ')}`; break; }
  }
  if (!mismatch && out[ops.length] !== out[ops.length - 1]) mismatch = `sequence ${q}: written and read back, a different layout`;
}
check(`${seqs} random sequences of ${steps} operations: the C layout as rails's after every one, and read back the same`, !mismatch, mismatch || `${compared} layouts compared`);

// ---- the geometry (the C side only: rails leaves it to CSS) ----
{
  const out = execFileSync(exe, { input: 'add 1 default\nadd 2 split 1:0 1\nadd 3 split 2:0 3\nwrite\n', encoding: 'utf8' }).trim().split(/\r?\n/);
  check('the layout as text: a row of a stack and a column', /^S \d+ 0 -1 -1 0 0 2 K \d+ 65536 -1 0 0 1 1 1 S \d+ 1 65536 -1 0 0 2 K /.test(out[3]), out[3]);
}

// the geometry on random layouts: every split's children tile it exactly along its axis (the gaps between them), span
// it across; a folded child takes the gap's width; the flexed ones share what's left in their weights' proportion (1 px)
{
  let bad = null, laid = 0;
  for (let q = 0; q < 40 && !bad; q++) {
    const lines = [];
    let id = 1;
    lines.push(`add ${id++} default`);
    for (let k = 0; k < 9; k++) {
      const t = 1 + Math.floor(rnd() * (id - 1));
      const r = rnd();
      if (r < 0.6) lines.push(`add ${id++} split ${t}:0 ${Math.floor(rnd() * 4)}`);
      else if (r < 0.8) lines.push(`add ${id++} stack ${t} -1`);
      else lines.push(`splitat ${t}:1 0 ${100 + Math.floor(rnd() * 800)}`);
    }
    if (rnd() < 0.5) lines.push(`collapse ${1 + Math.floor(rnd() * (id - 1))}:0`);
    lines.push('layout 1000 700 4');
    const out = execFileSync(exe, { input: lines.join('\n') + '\n', encoding: 'utf8' }).trim().split(/\r?\n/);
    const rects = JSON.parse(out[out.length - 1]);
    const at = new Map(rects.map((r) => [r.i, r]));
    for (const r of rects) {
      if (!r.split) continue;
      laid++;
      const kids = r.kids.map((k) => at.get(k)), row = r.dir === 0, G = 4;
      const along = (k) => row ? [k.x, k.w] : [k.y, k.h], across = (k) => row ? [k.y, k.h] : [k.x, k.w];
      let pos = row ? r.x : r.y;
      for (const k of kids) {
        const [p0, len] = along(k), [c0, clen] = across(k), [rc0, rclen] = across(r);
        if (p0 !== pos) { bad = `layout ${q}: a child at ${p0}, expected ${pos}\n ${lines.join(' | ')}`; break; }
        if (c0 !== rc0 || clen !== rclen) { bad = `layout ${q}: a child not spanning its split`; break; }
        if (k.x0 && len !== G) { bad = `layout ${q}: a folded child ${len} wide, not the gap`; break; }
        pos += len + G;
      }
      if (bad) break;
      if (pos - 4 !== (row ? r.x + r.w : r.y + r.h)) { bad = `layout ${q}: the children end at ${pos - 4}, the split at ${row ? r.x + r.w : r.y + r.h}`; break; }
      const flexed = kids.filter((k) => !k.x0), fsum = flexed.reduce((a, k) => a + k.f, 0), room = flexed.reduce((a, k) => a + along(k)[1], 0);
      for (const k of flexed) if (Math.abs(along(k)[1] - room * k.f / fsum) > 1.5) { bad = `layout ${q}: a child ${along(k)[1]} for its share ${(room * k.f / fsum).toFixed(1)}`; break; }
    }
  }
  check('the geometry: splits tiled exactly, the gaps between, folded children the gap, the rest by weight', !bad, bad || `${laid} splits laid out`);
}

console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
