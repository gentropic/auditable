// Surface spawning + tracking. A surface is an iframe that is an A-Bus peer
// implementing the §5.2 Surface contract. The shell keeps one A-Bus channel
// per surface and addresses each by its unique name.

import { findTab, findNode, isSplit } from '#rails';
import { WKS, setStatus } from './state.js';
import { kindDef, kindForExtension, kindForPath, surfaceUrl, surfaceAvailable, availableKindForExtension } from './surface-registry.js';

const _byUnique = new Map();   // A-Bus unique name → tab id
let _activeTabId = null;       // the focused tab (last activated) — drives the shell menubar's contextual surface actions

// Capability grants the shell issues to its own trusted built-in surfaces at
// spawn (capability-security §4). Keyed by surface kind → the scoped caps that
// kind legitimately needs to reach gated services. This is the TCB vouching for
// built-ins; anything not listed gets no privileged capability. Keep it minimal.
// (bus.js lists what is gated.) Notebooks and installed surfaces get nothing.
const _shellMembers = (members) => members.map((member) => ({ to: 'works', interface: 'Shell', member }));
const PRIVILEGED_GRANTS = {
  inspector: [{ to: 'works', interface: 'Inspect', member: '*' }],
  // The terminal is the user at a prompt: geas `pkg` / `profile` install and
  // provision, and it edits any file.
  terminal: [{ to: 'works', interface: '*', member: '*' }],
  // The user's text editor may open and save /etc/works.json and the like.
  text: [{ to: 'works', interface: 'VFS', member: '*' }, { to: 'works', interface: 'Settings', member: 'Set' }],
  // The Library adds sources, installs entries, applies profile entries.
  library: _shellMembers(['RegistryAddSource', 'RegistryRemoveSource', 'RegistryInstall',
    'ProfileProvision', 'ProfileProvisionSpec']),
  // Settings: preferences, mounts, the agent panel, PWA updates.
  settings: [
    { to: 'works', interface: 'Settings', member: 'Set' },
    { to: 'works', interface: 'Mcp', member: '*' },
    { to: 'works', interface: 'Updates', member: '*' },
    ..._shellMembers(['UnmountAt']),
  ],
};

// The focused surface record (or null) — the tab the shell menubar acts on.
export function getActiveSurface() {
  return _activeTabId ? (WKS.surfaces.get(_activeTabId) || null) : null;
}

// Call a method on the active surface's `Notebook` A-Bus interface — the shell
// menubar driving the focused notebook (Run All, etc.). No-op (returns false)
// when the active surface isn't a notebook. Fire-and-forget; errors are logged.
export function callActiveNotebook(member, args = []) {
  const rec = getActiveSurface();
  if (!rec || rec.kind !== 'notebook') return false;
  WKS.worksBus.call({ to: rec.uniqueName, path: '/', interface: 'Notebook', member }, args)
    .catch((e) => console.warn('[works] notebook ' + member + ' failed:', e));
  return true;
}

// A snapshot of the open surfaces — what an observer (the shell menubar, an
// agent's worksListSurfaces) can see on the desktop. `active` flags the focused
// tab. Read-only; no realm access.
export function listSurfaces() {
  const out = [];
  for (const rec of WKS.surfaces.values())
    out.push({ kind: rec.kind, path: rec.path, title: rec.title, active: rec.tabId === _activeTabId });
  return out;
}

// Resolve once a tab's surface has signalled Ready (or after `timeout` ms) — so
// the shell can drive a freshly-opened surface without racing its boot.
function waitTabReady(tabId, timeout = 4000) {
  const rec = WKS.surfaces.get(tabId);
  if (!rec) return Promise.resolve(false);
  if (rec.ready) return Promise.resolve(true);
  return new Promise((resolve) => {
    const t0 = Date.now();
    const iv = setInterval(() => {
      const r = WKS.surfaces.get(tabId);
      if (!r) { clearInterval(iv); resolve(false); }
      else if (r.ready) { clearInterval(iv); resolve(true); }
      else if (Date.now() - t0 > timeout) { clearInterval(iv); resolve(false); }
    }, 50);
  });
}

// Open a notebook (if `path` is given) and run all its cells; with no path, run
// the focused notebook. Drives the surface by its own tab — not "whatever's
// active" — so it's race-free for a just-opened notebook. Returns { ran, … }.
export async function runNotebookAt(path) {
  let tabId = null;
  if (path) {
    tabId = await openPath(path);
    if (!tabId) return { ran: false, reason: 'no surface for ' + path };
    await waitTabReady(tabId);
  } else {
    const rec = getActiveSurface();
    tabId = rec && rec.tabId;
  }
  const rec = tabId && WKS.surfaces.get(tabId);
  if (!rec || rec.kind !== 'notebook') return { ran: false, reason: 'not a notebook' };
  try {
    await WKS.worksBus.call(
      { to: rec.uniqueName, path: '/', interface: 'Notebook', member: 'RunAll' }, []);
    return { ran: true, path: rec.path };
  } catch (e) {
    return { ran: false, reason: String((e && e.message) || e) };
  }
}

// Close the surface (tab) showing `path`, if open. Goes through rails' normal
// close, which runs the Surface close protocol (CanClose → Flush). Resolves to
// whether it actually closed — false when none was open or the surface vetoed.
export async function closeSurfaceAt(path) {
  for (const r of WKS.surfaces.values()) {
    if (r.path !== path) continue;
    const tabId = r.tabId;
    WKS.rails.closeTab(tabId);
    const t0 = Date.now();
    while (WKS.surfaces.has(tabId) && WKS.surfaces.get(tabId).closing
           && Date.now() - t0 < CLOSE_STEP_MS * 2 + 500) {
      await new Promise((res) => setTimeout(res, 50));
    }
    return !WKS.surfaces.has(tabId);
  }
  return false;
}

// Call a member on a surface's A-Bus interface, resolved by KIND + PATH: reuse an
// already-open surface of that kind for the path, else open one and wait for it to
// be Ready. Returns the member's result (await-able, unlike the fire-and-forget
// callActiveNotebook). The generic relay behind the numen-for-Works surface tools
// (and the notebook bridge — see callNotebookAt).
export async function callSurfaceAt(kind, path, iface, member, args = []) {
  let rec = null;
  for (const r of WKS.surfaces.values())
    if (r.path === path && r.kind === kind) { rec = r; break; }
  if (!rec) {
    const tabId = await openPath(path);
    if (!tabId) throw new Error('no ' + kind + ' surface for ' + path);
    await waitTabReady(tabId);
    rec = WKS.surfaces.get(tabId);
  }
  if (!rec || rec.kind !== kind) throw new Error('not a ' + kind + ' surface: ' + path);
  return WKS.worksBus.call({ to: rec.uniqueName, path: '/', interface: iface, member }, args);
}

// The notebook bridge — a thin caller of the generic relay (kind 'notebook',
// interface 'Notebook'). Kept for the existing works.Notebook interface.
export async function callNotebookAt(path, member, args = []) {
  return callSurfaceAt('notebook', path, 'Notebook', member, args);
}

const basename = (p) => p.split('/').filter(Boolean).pop() || p;
const newTabId = () => 't' + Math.random().toString(36).slice(2, 10);

// The id of the stack (docked or float) that holds `tabId`, or null. Lets a
// surface ask the shell to spawn a sibling INTO its own stack (the launcher
// opening a card next to itself) without rails exposing a tab→stack lookup.
export function stackIdForTab(tabId) {
  const st = WKS.rails && WKS.rails.state;
  if (!st || !tabId) return null;
  return findTab(st, tabId)?.stack.id ?? null;
}

// A rails MoveTarget that lands a new tab in the same stack as `tabId`, or
// undefined (→ default placement) when the stack can't be resolved.
export function targetForTab(tabId) {
  const stackId = stackIdForTab(tabId);
  return stackId ? { to: 'stack', stackId } : undefined;
}

// Connect a surface record to the bus — at spawn, and again on Reload. Each
// wiring is a generation: a welcome or a liveness check from an older one is
// ignored.
function _wire(rec) {
  const gen = rec.gen = (rec.gen || 0) + 1;
  // One A-Bus channel per surface: the shell keeps port1 (broker side), the
  // surface receives port2 in its welcome. A surface's identity is the shell's
  // assignment ('surface:<kind>'), not what its Hello claims — it can't pose as
  // an agent or as the shell.
  const ch = new MessageChannel();
  const uniqueName = WKS.broker.connect(ch.port1, { clientId: 'surface:' + rec.kind });
  rec.uniqueName = uniqueName;
  rec.ready = false;
  _byUnique.set(uniqueName, rec.tabId);

  // Capability-security §4: the shell (the TCB) vouches for its own built-in
  // surfaces — privileged capabilities are granted here by trusted kind, scoped
  // to exactly what that kind needs. Untrusted principals (notebooks, installed
  // .gcupkg surfaces) get nothing here.
  for (const cap of (PRIVILEGED_GRANTS[rec.kind] || [])) WKS.broker.grant(uniqueName, cap);

  // Hand the surface its port + bootstrap once its document has loaded.
  rec.iframe.addEventListener('load', () => {
    if (rec.gen !== gen) return;
    rec.iframe.contentWindow.postMessage(
      {
        type: 'abus:welcome',
        port: ch.port2,
        tab: { id: rec.tabId, path: rec.path, kind: rec.kind },
        // The home's KIND only. Surfaces are opaque-origin sandboxed frames: they
        // can't open the shell's IndexedDB, and a FileSystemDirectoryHandle can't
        // even be posted to them — it fails to deserialize, the frame gets a
        // `messageerror` instead of this welcome, and no surface boots at all on a
        // disk-folder home. All workspace I/O goes through works.VFS.
        home: WKS.home ? { kind: WKS.home.kind } : null,
      },
      '*', [ch.port2]);
  }, { once: true });

  // A surface that never signals Ready didn't start (a boot error).
  setTimeout(() => {
    if (rec.gen === gen && !rec.ready && WKS.surfaces.get(rec.tabId) === rec) _showProblem(rec, 'start');
  }, LIVENESS.readyTimeout);
}

// ── Liveness ────────────────────────────────────────────────────────────────
// Surfaces run on the shell's own thread (measured: a busy loop in a sandboxed
// frame stops the shell's timers too), so a HUNG surface hangs the shell with
// it and nothing here can see it while it lasts. What the shell can see: a
// surface that never started, and one whose bus died while the shell is fine.
// A ping that ran long because the shell itself was blocked (a long
// synchronous cell, say) doesn't count, and it takes two misses in a row. The
// shell never reloads a surface by itself — the tab says so and offers Reload.
// Timings (ms). Mutable so a smoke can run them in seconds: WKS.liveness.
const LIVENESS = { readyTimeout: 20000, every: 15000, timeout: 5000 };

function _watchAlive(rec) {
  const gen = rec.gen;
  let misses = 0;
  const tick = async () => {
    if (rec.gen !== gen || WKS.surfaces.get(rec.tabId) !== rec) return;
    const t0 = Date.now();
    let ok = true;
    try {
      await WKS.worksBus.call({ to: rec.uniqueName, path: '/', interface: 'Peer', member: 'Ping' }, [],
        { timeout: LIVENESS.timeout });
    } catch { ok = false; }
    if (rec.gen !== gen) return;
    const blocked = Date.now() - t0 > LIVENESS.timeout + 2000;   // the shell itself was stalled
    if (ok) { misses = 0; if (rec.problem === 'answer') _hideProblem(rec); }
    else if (!blocked && ++misses >= 2) _showProblem(rec, 'answer');
    setTimeout(tick, LIVENESS.every);
  };
  setTimeout(tick, LIVENESS.every);
}

function _showProblem(rec, kind) {
  rec.problem = kind;
  let box = rec.el.querySelector('.works-surface-problem');
  if (!box) {
    box = document.createElement('div');
    box.className = 'works-surface-problem';
    rec.el.appendChild(box);
  }
  box.innerHTML = '';
  const msg = document.createElement('p');
  msg.textContent = kind === 'start'
    ? 'This ' + (kindDef(rec.kind)?.label || rec.kind) + ' surface didn\'t start.'
    : 'This ' + (kindDef(rec.kind)?.label || rec.kind) + ' surface stopped answering.';
  const hint = document.createElement('p');
  hint.className = 'works-surface-problem-hint';
  hint.textContent = kind === 'start'
    ? 'Reloading it runs it again from the start.'
    : 'Reloading it starts it again; edits it had not saved yet are lost.';
  const actions = document.createElement('div');
  const reload = document.createElement('button');
  reload.textContent = 'Reload';
  reload.className = 'works-surface-problem-primary';
  reload.addEventListener('click', () => reloadSurface(rec.tabId));
  const close = document.createElement('button');
  close.textContent = 'Close';
  close.addEventListener('click', () => WKS.rails.closeTab(rec.tabId));
  actions.append(reload, close);
  box.append(msg, hint, actions);
  try { WKS.rails.updateTab(rec.tabId, { badge: '!' }); } catch { /* */ }
}

function _hideProblem(rec) {
  rec.problem = null;
  rec.el.querySelector('.works-surface-problem')?.remove();
  try { WKS.rails.updateTab(rec.tabId, { badge: '' }); } catch { /* */ }
}

// Start a surface over: drop its bus peer, load its page again, welcome it on a
// fresh channel. Whatever it hadn't saved is gone (the user chose this).
export function reloadSurface(tabId) {
  const rec = WKS.surfaces.get(tabId);
  if (!rec) return false;
  _hideProblem(rec);
  if (rec.uniqueName) {
    _byUnique.delete(rec.uniqueName);
    try { WKS.broker.disconnect(rec.uniqueName); } catch { /* */ }
  }
  _wire(rec);
  rec.iframe.src = surfaceUrl(rec.kind);   // re-setting src navigates again
  return true;
}

// Create a surface (iframe + A-Bus channel + record) for a given tab id.
// Used by spawnSurface for a brand-new tab, and by layout.js renderPanel
// when a tab is being restored from a saved layout.
export function createSurface(tabId, kind, opts = {}) {
  const def = kindDef(kind);
  if (!def) throw new Error('unknown surface kind: ' + kind);

  const iframe = document.createElement('iframe');
  iframe.className = 'works-surface-frame';
  // Real isolation (works-capability-security-spec §3 / §9 ★ TCB boundary):
  // sandbox WITHOUT allow-same-origin → an opaque origin, so a surface
  // physically cannot reach the shell realm (window.parent.WKS) — only
  // postMessage/A-Bus. The broker connection + VFS already ride A-Bus and
  // event.source identity checks are cross-origin-safe, so this is
  // low-breakage; the red-team probe in works-smoke is the regression guard.
  // Token set (audited against every surface's needs, not just the works
  // subset smoke runs): allow-downloads (export), allow-modals (native
  // alert/confirm/prompt — text discard-confirm, settings reset-confirm, hex
  // goto-prompt), allow-popups + -to-escape-sandbox (settings' external
  // target=_blank links open as real tabs, not sandboxed-null). NONE of these
  // grant realm reach — the credential-isolation TCB (no allow-same-origin)
  // holds. Permissions-Policy `allow`: device APIs (wasm4 gamepad, terminal +
  // others' clipboard). Set before src so it governs the one-and-only load.
  iframe.setAttribute('sandbox',
    'allow-scripts allow-downloads allow-modals allow-popups allow-popups-to-escape-sandbox');
  iframe.setAttribute('allow', 'gamepad; clipboard-read; clipboard-write');
  // The surface's embedded payload (§15.1), decompressed to a blob URL at
  // boot. Set before the iframe enters the DOM, so its one and only load is
  // the real surface — no about:blank phase, no double-fired welcome.
  iframe.src = surfaceUrl(kind);

  const rec = {
    tabId, kind, iframe, uniqueName: null,
    path: opts.path || '/', title: opts.title || def.label,
    ready: false, dirty: false,
  };
  // The tab's pane: the iframe plus a problem overlay (didn't start / stopped
  // answering) that sits over it when needed.
  rec.el = document.createElement('div');
  rec.el.className = 'works-surface-pane';
  rec.el.appendChild(iframe);
  WKS.surfaces.set(tabId, rec);
  _wire(rec);
  return rec;
}

// ── Placement ────────────────────────────────────────────────────────────
// The docked area is a rails split tree. Works gives it two regions:
//   · the MAIN area — every docked stack except the panel; new surfaces land
//     in the stack you were last looking at, the way an editor group works.
//   · the PANEL — one docked stack tagged `role: 'panel'` running the full
//     width along the bottom (terminal, A-Bus inspector), collapsible to a
//     strip. The tag rides in the saved layout, so it survives a reload.
// Nothing stops the user dragging anything anywhere; these are only defaults.

const PANEL_SHARE = 0.3;   // the panel's share of its column when (re)created

function dockedStacks(node, out = []) {
  if (!node) return out;
  if (isSplit(node)) for (const c of node.children) dockedStacks(c, out);
  else out.push(node);
  return out;
}

// The panel stack, or null.
export function panelStack() {
  const st = WKS.rails && WKS.rails.state;
  return st ? dockedStacks(st.root).find((s) => s.role === 'panel') || null : null;
}

// The docked, non-panel stack the user is working in: the active tab's, else
// the first one in the tree. Null when only the panel (or nothing) is docked.
function mainStack() {
  const st = WKS.rails && WKS.rails.state;
  if (!st || !st.root) return null;
  const hit = _activeTabId ? findTab(st, _activeTabId) : null;
  if (hit && hit.container === 'dock' && hit.stack.role !== 'panel') return hit.stack;
  return dockedStacks(st.root).find((s) => s.role !== 'panel') || null;
}

// Where a new surface goes by default (a rails MoveTarget, or undefined for
// rails' own default on an empty dock). With only the panel docked, the main
// area is re-created above it.
export function mainTarget() {
  const st = WKS.rails && WKS.rails.state;
  if (!st || !st.root) return undefined;
  const main = mainStack();
  if (main) return { to: 'stack', stackId: main.id };
  return { to: 'split', nodeId: st.root.id, side: 'top' };
}

// Beside the stack the user is working in ("open to the side").
export function sideTarget(side = 'right') {
  const main = mainStack();
  return main ? { to: 'split', nodeId: main.id, side } : mainTarget();
}

// Give the panel its default share of the column it sits in. Called when a
// layout change has just created the panel or re-created the area above it,
// where rails' even split would hand it half the height.
// The panel REGION: the panel stack, or the split holding it when the user
// split the panel sideways — whichever node sits directly in a column. That
// node is what collapses and what gets the panel's share.
function panelRegion() {
  const panel = panelStack();
  if (!panel) return null;
  let hit = findNode(WKS.rails.state, panel.id);
  while (hit && hit.parent && hit.parent.dir !== 'col') hit = findNode(WKS.rails.state, hit.parent.id);
  return hit && hit.parent ? hit : null;
}

function fitPanel() {
  const hit = panelRegion();
  if (!hit) return;
  const panel = hit.node;
  const others = hit.parent.children.filter((c) => c !== panel && c.size == null);
  const sum = others.reduce((a, c) => a + (c.flex ?? 1), 0) || 1;
  delete panel.size;
  panel.flex = sum * PANEL_SHARE / (1 - PANEL_SHARE);
}

// The target that makes a brand-new panel: full width along the bottom.
function newPanelTarget() {
  const st = WKS.rails.state;
  return st.root ? { to: 'split', nodeId: st.root.id, side: 'bottom' } : undefined;
}

// Tag the stack holding `tabId` as the panel (when it is docked).
function claimPanel(tabId) {
  const hit = findTab(WKS.rails.state, tabId);
  if (!hit || hit.container !== 'dock') return;
  hit.stack.role = 'panel';
  hit.stack.collapsible = true;
  fitPanel();
}

function expandPanel() {
  const region = panelRegion();
  if (region && region.node.collapsed) WKS.rails.toggleCollapsed(region.node.id);
}

// Spawn a surface into the panel, creating the panel when there is none and
// expanding it when it is collapsed.
export function spawnInPanel(kind, opts = {}) {
  let tabId = null;
  WKS.rails.batch(() => {
    const panel = panelStack();
    if (panel) {
      expandPanel();
      tabId = spawnSurface(kind, opts, { to: 'stack', stackId: panel.id });
    } else {
      tabId = spawnSurface(kind, opts, newPanelTarget());
      claimPanel(tabId);
    }
  });
  return tabId;
}

// Move an existing tab into the panel (creating it if needed).
export function moveTabToPanel(tabId) {
  WKS.rails.batch(() => {
    const panel = panelStack();
    if (panel) {
      expandPanel();
      WKS.rails.moveTab(tabId, { to: 'stack', stackId: panel.id });
    } else {
      WKS.rails.moveTab(tabId, newPanelTarget());
      claimPanel(tabId);
    }
  });
  WKS.rails.activateTab(tabId);
}

// Move a tab out of the panel (or a float) into the main area.
export function moveTabToMain(tabId) {
  WKS.rails.batch(() => {
    const target = mainTarget();
    WKS.rails.moveTab(tabId, target || { to: 'split', side: 'top' });
    if (target && target.to === 'split') fitPanel();
  });
  WKS.rails.activateTab(tabId);
}

// Collapse / expand the panel; with no panel, open a terminal in one.
export function togglePanel() {
  const panel = panelStack();
  if (!panel) { spawnInPanel('terminal', { title: 'Terminal' }); return; }
  const region = panelRegion();
  if (region) WKS.rails.toggleCollapsed(region.node.id);   // else it IS the whole dock — nothing to fold into
}

// Spawn a surface of `kind` into a new rails tab. Returns the tab id.
// `target` is a rails MoveTarget; without one the surface joins the main area.
export function spawnSurface(kind, opts = {}, target) {
  const tabId = newTabId();
  const rec = createSurface(tabId, kind, opts);
  WKS.rails.batch(() => {
    const t = target || mainTarget();
    WKS.rails.addTab({
      id: tabId, title: rec.title, kind: 'surface',
      // Consumer payload — serialized with the layout, read back by
      // renderPanel to re-create the surface on restore.
      surfaceKind: kind, path: rec.path,
    }, t);
    // Re-creating the main area above a lone panel splits the dock evenly;
    // give the panel back its usual share.
    if (!target && t && t.to === 'split') fitPanel();
  });
  WKS.rails.activateTab(tabId);
  _activeTabId = tabId;
  return tabId;
}

// Open a VFS path in a surface, resolving its kind via the registry. One
// tab per path — re-opening an already-open path just activates its tab.
export async function openPath(p, target) {
  for (const rec of WKS.surfaces.values()) {
    if (rec.path === p) { WKS.rails.activateTab(rec.tabId); return rec.tabId; }
  }

  let kind = null;
  let title = basename(p);
  try {
    if (await WKS.vfs.exists(p + '/project.json')) {
      const meta = JSON.parse(await WKS.vfs.readFile(p + '/project.json'));
      kind = meta.kind;
      title = meta.title || title;
    } else if (await WKS.vfs.exists(p + '/book.json')) {
      // A directory holding a book.json opens in the reader (books follow the
      // project shape but are marked by book.json, not project.json).
      kind = 'book';
      try { title = (JSON.parse(await WKS.vfs.readFile(p + '/book.json')).title) || title; } catch {}
    } else {
      // Fast path first: extension + extensionlessName match. If that
      // misses, fall through to the detect-callback cascade (Slice 2 —
      // EXTENSION_SPEC §3.8.3). Async because detect needs VFS reads.
      kind = kindForExtension(basename(p));
      if (!kind) kind = await kindForPath(p, { vfs: WKS.vfs });
    }
  } catch { /* fall through to the no-surface case */ }

  if (!kind || !kindDef(kind)) {
    setStatus('No surface for ' + p);
    return null;
  }
  // Registered but payload-less — a lean build that knows the kind without
  // carrying its surface (works-core + 'notebook' until the notebook ships
  // as an installable package). For extension-dispatched files, fall through
  // to another registered kind that IS carried (.md: doc absent → preview's
  // rendered markdown). Otherwise degrade to a status, not a throw.
  if (!surfaceAvailable(kind)) {
    const alt = availableKindForExtension(basename(p));
    if (alt) { kind = alt; }
    else {
      setStatus('The ' + kind + ' surface isn\'t in this build — install it to open ' + basename(p));
      return null;
    }
  }
  return spawnSurface(kind, { path: p, title }, target);
}

// ── Closing a surface (§5.1 step 4: CanClose → Flush → disconnect) ─────────
// rails asks canCloseTab synchronously; the Surface contract is async. So the
// first ask always answers "not yet" and starts the protocol: CanClose (the
// surface may veto — e.g. the user cancels a discard prompt), then Flush (an
// edit still inside the surface's self-flush debounce lands now instead of
// being lost), then the close is replayed with the protocol marked done.
// A surface that never became Ready, or that doesn't answer in time (crashed,
// hung), can't hold its tab hostage: no answer counts as "yes".
const CLOSE_STEP_MS = 4000;
const _closeApproved = new Set();   // tab ids whose close protocol has finished

function _surfaceCall(rec, member, args = []) {
  return Promise.race([
    WKS.worksBus.call({ to: rec.uniqueName, path: '/', interface: 'Surface', member }, args),
    new Promise((_, rej) => setTimeout(() => rej(new Error('timeout')), CLOSE_STEP_MS)),
  ]);
}

export function canCloseTab(tab) {
  if (!tab || tab.kind !== 'surface' || tab.preserveOnClose) return true;
  if (_closeApproved.has(tab.id)) return true;
  const rec = WKS.surfaces.get(tab.id);
  if (!rec || !rec.ready || !rec.uniqueName) return true;
  if (rec.closing) return false;            // protocol already running
  rec.closing = true;
  (async () => {
    let ok = true;
    try { ok = (await _surfaceCall(rec, 'CanClose')) !== false; }
    catch { ok = true; }                    // unresponsive: it can't veto
    if (ok) {
      try { await _surfaceCall(rec, 'Flush'); }
      catch (e) {
        console.warn('[works] flush on close failed for ' + rec.path + ':', e);
        setStatus('Closed ' + rec.title + ' — its last edits may not have been saved');
      }
    }
    rec.closing = false;
    if (!ok) return;
    _closeApproved.add(tab.id);
    try { WKS.rails.closeTab(tab.id); }
    finally { _closeApproved.delete(tab.id); }
  })();
  return false;
}

// Close every surface tab, running each one's close protocol. Resolves once
// they're all gone (or vetoed). Used by tests and by shell actions that need a
// clean desktop.
export async function closeAllSurfaces() {
  const ids = [...WKS.surfaces.keys()];
  for (const id of ids) WKS.rails.closeTab(id);
  const t0 = Date.now();
  while ([...WKS.surfaces.values()].some((r) => r.closing) && Date.now() - t0 < CLOSE_STEP_MS * 2 + 500) {
    await new Promise((r) => setTimeout(r, 50));
  }
}

// Move a workspace entry and keep open surfaces on it. Surfaces at or under
// `from` flush FIRST (an unsaved edit would otherwise self-flush to the old path
// after the move and resurrect it), then the entry moves, then each surface is
// told its new path. Every shell-side move goes through here.
export async function moveEntry(from, to) {
  const base = from.endsWith('/') ? from : from + '/';
  const under = [...WKS.surfaces.values()].filter((r) =>
    r.ready && r.uniqueName && (r.path === from || r.path.startsWith(base)));
  await Promise.all(under.map((r) => _surfaceCall(r, 'Flush').catch(() => {})));
  await WKS.vfs.rename(from, to);
  relocateSurfaces(from, to);
}

// A file or directory moved from `from` to `to`: every open surface at that
// path or under it is told its new path (Surface.Relocated) and its record +
// tab follow. Returns the number of surfaces relocated.
export function relocateSurfaces(from, to) {
  const base = from.endsWith('/') ? from : from + '/';
  let n = 0;
  for (const rec of WKS.surfaces.values()) {
    let np = null;
    if (rec.path === from) np = to;
    else if (rec.path.startsWith(base)) np = to + rec.path.slice(from.length);
    if (np == null) continue;
    rec.path = np;
    WKS.rails.updateTab(rec.tabId, { path: np });
    if (rec.ready && rec.uniqueName) {
      WKS.worksBus.call({ to: rec.uniqueName, path: '/', interface: 'Surface', member: 'Relocated' }, [np])
        .catch((e) => console.warn('[works] Relocated failed for ' + np + ':', e));
    }
    n++;
  }
  return n;
}

// Reflect a surface's Surface-interface signals onto its tab + record.
export function setupSurfaces() {
  WKS.worksBus.subscribe({ interface: 'Surface' }, (msg) => {
    const tabId = _byUnique.get(msg.from);
    if (!tabId) return;
    const rec = WKS.surfaces.get(tabId);
    if (!rec) return;
    const arg = (msg.args || [])[0];
    if (msg.member === 'Ready') {
      rec.ready = true;
      if (rec.problem) _hideProblem(rec);
      _watchAlive(rec);
    } else if (msg.member === 'TitleChanged') {
      rec.title = arg;
      WKS.rails.updateTab(tabId, { title: arg });
    } else if (msg.member === 'DirtyChanged') {
      rec.dirty = !!arg;
    }
  });

  // When a tab is genuinely closed (not just moved between stacks), drop
  // the surface record + broker uniqueName mapping, and DISCONNECT the peer
  // (§5.1 step 4). Browser MessagePorts never fire 'close', so without the
  // explicit disconnect a closed surface keeps its names, subscriptions and
  // session grants in the broker for the rest of the session, and a call in
  // flight to it never settles. (The record drop also stops openPath reusing a
  // tab rails has already discarded — "close preview → recreate the file →
  // reopen" for volatile paths like /sys/*.)
  WKS.rails.on('tab:close', ({ tab, preserved }) => {
    if (preserved || !tab) return;          // dnd move between stacks
    if (tab.id === _activeTabId) _activeTabId = null;
    const rec = WKS.surfaces.get(tab.id);
    if (!rec) return;
    if (rec.uniqueName) {
      _byUnique.delete(rec.uniqueName);
      try { WKS.broker.disconnect(rec.uniqueName); } catch (e) { console.warn('[works] disconnect failed:', e); }
    }
    WKS.surfaces.delete(tab.id);
  });

  // Tell open surfaces when their file or project moves (§5.2 Relocated).
  // tree.js renames emit this; a surface under the moved path gets its new path.
  WKS.relocateSurfaces = relocateSurfaces;
  WKS.reloadSurface = reloadSurface;     // start a surface over (the problem overlay's Reload)
  WKS.liveness = LIVENESS;               // liveness timings (tests shorten them)

  // Track the focused tab so the menubar's contextual surface actions (Run All
  // on the active notebook, etc.) know what to act on.
  WKS.rails.on('tab:activate', ({ tab }) => { if (tab) _activeTabId = tab.id; });
}
