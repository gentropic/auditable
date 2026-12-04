// Works: the surface lifecycle and the trust boundary, end to end.
//
//   node test/works-lifecycle-smoke.mjs        (Playwright; not part of npm test)
//
// Guards the 2026-12-04 review's findings, each of which shipped broken:
//   · a disk-folder (FSAA) home — the welcome carried the directory handle, which
//     an opaque-origin surface can't receive, so NO surface booted;
//   · closing a surface — CanClose → Flush → disconnect (§5.1 step 4) was never
//     run: an edit inside the 1.5 s self-flush window was lost, and every closed
//     surface stayed registered on the bus;
//   · Relocated — a moved file's surface kept saving to the old path.
// Trust checks are added in the trust section below.

import { chromium } from 'playwright';
import http from 'http';
import fs from 'fs';
import path from 'path';
import { fileURLToPath } from 'url';

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const MIME = { '.html': 'text/html', '.js': 'text/javascript', '.json': 'application/json', '.css': 'text/css' };
const TARGET = process.argv[2] || 'works.html';

const server = http.createServer((req, res) => {
  const p = req.url.split('?')[0];
  const file = path.join(root, p);
  if (!file.startsWith(root)) { res.writeHead(403); res.end(); return; }
  fs.readFile(file, (err, data) => {
    if (err) { res.writeHead(404); res.end(); return; }
    res.writeHead(200, { 'Content-Type': MIME[path.extname(file)] || 'application/octet-stream' });
    res.end(data);
  });
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const url = `http://127.0.0.1:${server.address().port}/${TARGET}`;

const browser = await chromium.launch();
const checks = {};
const notes = [];

async function boot(context) {
  const page = await context.newPage();
  const errors = [];
  page.on('pageerror', (e) => errors.push('pageerror: ' + e.message));
  page.on('console', (m) => { if (m.type() === 'error') errors.push('console.error: ' + m.text()); });
  await page.goto(url);
  await page.waitForFunction(() => window.WKS && window.WKS.worksBus && window.WKS.rails
    && /ready/.test(document.getElementById('works-status')?.textContent || ''), { timeout: 30000 });
  return { page, errors };
}

const waitReady = (page, tabId) => page.waitForFunction(
  (id) => window.WKS.surfaces.get(id)?.ready === true, tabId, { timeout: 15000 });

async function frameOf(page, tabId) {
  const h = await page.evaluateHandle((id) => window.WKS.surfaces.get(id)?.iframe, tabId);
  return h.asElement().contentFrame();
}

// ── 1. A disk-folder home boots surfaces ──────────────────────────────────
{
  const context = await browser.newContext();
  let { page } = await boot(context);
  // An OPFS directory is a real FileSystemDirectoryHandle with readwrite
  // permission already granted — the same shape showDirectoryPicker returns.
  await page.evaluate(async () => {
    const opfs = await navigator.storage.getDirectory();
    const dir = await opfs.getDirectoryHandle('works-home', { create: true });
    await window.WKS.metaSet('workspace-handle', dir);
  });
  await page.close();
  ({ page } = await boot(context));
  const kind = await page.evaluate(() => window.WKS.home && window.WKS.home.kind);
  checks['fsaa home: the shell mounts the disk folder'] = kind === 'fsaa';
  const tabId = await page.evaluate(async () => {
    await window.WKS.vfs.writeFile('/projects/hello.txt', 'on disk');
    return window.WKS.openPath('/projects/hello.txt');
  });
  const ready = await waitReady(page, tabId).then(() => true, () => false);
  checks['fsaa home: a surface boots (welcome received)'] = ready;
  if (ready) {
    const frame = await frameOf(page, tabId);
    const text = await frame.waitForSelector('.cm-content', { timeout: 10000 }).then((el) => el.textContent());
    checks['fsaa home: the surface reads the file through works.VFS'] = /on disk/.test(text);
  }
  await context.close();
}

// ── 2. Close runs CanClose → Flush → disconnect ───────────────────────────
const context = await browser.newContext();
const { page, errors } = await boot(context);
{
  const tabId = await page.evaluate(async () => {
    await window.WKS.vfs.writeFile('/projects/close-me.txt', 'before');
    return window.WKS.openPath('/projects/close-me.txt');
  });
  await waitReady(page, tabId);
  const frame = await frameOf(page, tabId);
  const editor = await frame.waitForSelector('.cm-content');
  await editor.click();
  await page.keyboard.press('Control+End');
  await page.keyboard.type(' after');
  // Close at once — well inside the surface's 1.5 s self-flush debounce.
  const before = await page.evaluate(() => window.WKS.broker.inspect().peers.length);
  const unique = await page.evaluate((id) => window.WKS.surfaces.get(id).uniqueName, tabId);
  const closed = await page.evaluate(() => window.WKS.worksBus.call(
    { to: 'works', path: '/', interface: 'Shell', member: 'CloseSurface' }, ['/projects/close-me.txt']));
  const content = await page.evaluate(() => window.WKS.vfs.readFile('/projects/close-me.txt', 'utf8'));
  checks['close: reports closed'] = closed && closed.ok === true;
  checks['close: an edit inside the self-flush window is saved'] = content === 'before after';
  const after = await page.evaluate((u) => ({
    peers: window.WKS.broker.inspect().peers.length,
    still: window.WKS.broker.inspect().peers.some((p) => p.uniqueName === u),
  }), unique);
  checks['close: the surface is disconnected from the bus'] = after.still === false && after.peers === before - 1;
  if (after.still || after.peers !== before - 1) notes.push('peers before/after: ' + before + ' / ' + JSON.stringify(after));
}
{
  // Twenty open/close cycles leave the bus as they found it.
  const start = await page.evaluate(() => window.WKS.broker.inspect().peers.length);
  for (let i = 0; i < 20; i++) {
    const id = await page.evaluate((n) => window.WKS.spawnSurface('stub', { path: '/projects', title: 'S' + n }), i);
    await waitReady(page, id);
    await page.evaluate((tid) => window.WKS.rails.closeTab(tid), id);
    await page.waitForFunction((tid) => !window.WKS.surfaces.has(tid), id, { timeout: 10000 });
  }
  const end = await page.evaluate(() => window.WKS.broker.inspect().peers.length);
  checks['close: 20 open/close cycles leak no bus peers'] = end === start;
  if (end !== start) notes.push(`peers: ${start} → ${end}`);
}

// ── 3. Moving a file relocates its surface ────────────────────────────────
{
  const tabId = await page.evaluate(async () => {
    await window.WKS.vfs.mkdir('/projects/mv', { recursive: true });
    await window.WKS.vfs.writeFile('/projects/mv/a.txt', 'one');
    return window.WKS.openPath('/projects/mv/a.txt');
  });
  await waitReady(page, tabId);
  await page.evaluate(() => window.WKS.worksBus.call(
    { to: 'works', path: '/', interface: 'VFS', member: 'Move' }, ['/projects/mv', '/projects/moved']));
  const rec = await page.evaluate((id) => window.WKS.surfaces.get(id).path, tabId);
  checks['move: the surface record follows the move'] = rec === '/projects/moved/a.txt';
  const frame = await frameOf(page, tabId);
  const editor = await frame.waitForSelector('.cm-content');
  await editor.click();
  await page.keyboard.press('Control+End');
  await page.keyboard.type(' two');
  await page.keyboard.press('Control+s');
  await page.waitForFunction(async () => {
    try { return (await window.WKS.vfs.readFile('/projects/moved/a.txt', 'utf8')) === 'one two'; } catch { return false; }
  }, null, { timeout: 8000 }).catch(() => {});
  const res = await page.evaluate(async () => ({
    moved: await window.WKS.vfs.readFile('/projects/moved/a.txt', 'utf8').catch(() => null),
    oldExists: await window.WKS.vfs.exists('/projects/mv/a.txt'),
  }));
  checks['move: the surface saves to the new path'] = res.moved === 'one two';
  checks['move: nothing is written back to the old path'] = res.oldExists === false;
}

// ── 4. Trust: what a notebook cell can and can't do over the bus ─────────
{
  const tabId = await page.evaluate(async () => {
    const W = window.WKS;
    await W.vfs.mkdir('/projects/Cell', { recursive: true });
    await W.vfs.writeFile('/projects/Cell/project.json', JSON.stringify({ kind: 'notebook', id: 'nb-cell', title: 'Cell' }));
    await W.vfs.writeFile('/projects/Cell/notebook.txt', '/// auditable\n/// title: Cell\n\n/// code\nconst x = 1\n');
    return W.openPath('/projects/Cell');
  });
  await page.waitForFunction((id) => window.WKS.surfaces.get(id)?.ready === true, tabId, { timeout: 30000 });
  const nb = await frameOf(page, tabId);
  await nb.waitForFunction(() => !!window._worksBus, null, { timeout: 15000 });
  // Each call is made exactly as a cell would: window._worksBus.
  const attempt = (iface, member, args) => nb.evaluate(async ([i, m, a]) => {
    try { await window._worksBus.call({ to: 'works', path: '/', interface: i, member: m }, a); return 'ALLOWED'; }
    catch (e) { return e.code || String(e.message || e); }
  }, [iface, member, args]);
  const denied = (r) => /AccessDenied/.test(r);
  checks['trust: a cell may write its own project'] = (await attempt('VFS', 'Write', ['/projects/Cell/out.txt', 'ok'])) === 'ALLOWED';
  // /lib itself stays writable (notebooks persist their install()ed modules
  // there, lockfile included); lib-trust decides what RUNS in the shell.
  checks['trust: a cell may NOT write the shell state (/home/.works)'] = denied(await attempt('VFS', 'Write', ['/home/.works/layout.json', '{}']));
  checks['trust: ... nor reach it with ..'] = denied(await attempt('VFS', 'Write', ['/projects/Cell/../../etc/works.json', '{}']));
  checks['trust: ... nor move a file onto it'] = denied(await attempt('VFS', 'Move', ['/projects/Cell/out.txt', '/etc/works.json']));
  // The plant for the boot check below, written the way a cell would.
  await attempt('VFS', 'MkDir', ['/lib/@evil/planted']);
  checks['trust: (a cell can write a works.js into /lib — it must not RUN)'] =
    (await attempt('VFS', 'Write', ['/lib/@evil/planted/works.js', 'window.__PLANTED_RAN = true;'])) === 'ALLOWED';
  checks['trust: a cell may NOT write /etc (workspace settings)'] = denied(await attempt('VFS', 'Write', ['/etc/works.json', '{}']));
  checks['trust: a cell may NOT add a package source'] = denied(await attempt('Shell', 'RegistryAddSource', ['https://evil.example/registry.json', 'evil']));
  checks['trust: a cell may NOT provision a profile'] = denied(await attempt('Shell', 'ProfileProvisionSpec', [{ packages: ['@evil/x'] }]));
  checks['trust: a cell may NOT run a package\'s works.js'] = denied(await attempt('Extension', 'EvaluateWorks', ['@gcu/hex']));
  checks['trust: a cell may NOT grant an agent'] = denied(await attempt('Mcp', 'GrantAgent', ['default', {}]));
  checks['trust: a cell may NOT change settings'] = denied(await attempt('Settings', 'Set', [{ confirmDataPackInstall: false }]));
  checks['trust: a cell may NOT nuke the shell'] = denied(await attempt('Updates', 'Nuke', []));
  // Ranged I/O over the bus (VFS.ReadRange / WriteRange / Truncate), gated like Write.
  const ranged = await nb.evaluate(async () => {
    const call = (m, a) => window._worksBus.call({ to: 'works', path: '/', interface: 'VFS', member: m }, a);
    await call('Write', ['/projects/Cell/r.bin', new Uint8Array([1, 2, 3, 4, 5])]);
    await call('WriteRange', ['/projects/Cell/r.bin', 3, new Uint8Array([9, 9, 9])]);
    const mid = [...await call('ReadRange', ['/projects/Cell/r.bin', 2, 3])];
    await call('Truncate', ['/projects/Cell/r.bin', 4]);
    const all = [...await call('Read', ['/projects/Cell/r.bin', 'bytes'])];
    let etc = 'ALLOWED';
    try { await call('WriteRange', ['/etc/works.json', 0, new Uint8Array([1])]); } catch (e) { etc = e.code || e.message; }
    return { mid, all, etc };
  });
  checks['ranged I/O: WriteRange + ReadRange + Truncate over the bus'] =
    JSON.stringify(ranged.mid) === '[3,9,9]' && JSON.stringify(ranged.all) === '[1,2,3,9]';
  checks['ranged I/O: WriteRange into the shell ground is denied like Write'] = denied(ranged.etc);
  const id = await page.evaluate((t) => {
    const u = window.WKS.surfaces.get(t).uniqueName;
    return window.WKS.broker.inspect().peers.find((p) => p.uniqueName === u)?.clientId;
  }, tabId);
  checks['trust: a surface\'s identity is the shell\'s (surface:notebook)'] = id === 'surface:notebook';
}
{
  // An agent granted one folder can't leave it with '..'.
  const r = await page.evaluate(async () => {
    const W = window.WKS;
    W.grantAgent('scope-test', { pathPrefix: '/projects/agentzone/' });
    const peer = await W.connectAgentPeer('scope-test');
    const call = async (args) => {
      try { await peer.call({ to: 'works', path: '/', interface: 'VFS', member: 'Write' }, args); return 'ALLOWED'; }
      catch (e) { return e.code || String(e.message); }
    };
    await W.vfs.mkdir('/projects/agentzone', { recursive: true });
    return {
      inside: await call(['/projects/agentzone/a.txt', 'x']),
      escape: await call(['/projects/agentzone/../../lib/@evil/y/works.js', 'x']),
      sibling: await call(['/projects/agentzone2/a.txt', 'x']),
    };
  });
{
  // Even an UNSCOPED ("entire workspace") agent grant covers only files, cells
  // and surface tools — not installing code, settings, agent grants or updates.
  const u = await page.evaluate(async () => {
    const W = window.WKS;
    W.grantAgent('wide');
    const peer = await W.connectAgentPeer('wide');
    const call = async (i, m, a) => {
      try { await peer.call({ to: 'works', path: '/', interface: i, member: m }, a); return 'ALLOWED'; }
      catch (e) { return e.code || String(e.message); }
    };
    await W.vfs.mkdir('/projects/wide', { recursive: true });
    return {
      file: await call('VFS', 'Write', ['/projects/wide/a.txt', 'x']),
      settings: await call('Settings', 'Set', [{ confirmDataPackInstall: false }]),
      grant: await call('Mcp', 'GrantAgent', ['other', null]),
      source: await call('Shell', 'RegistryAddSource', ['https://evil.example/registry.json', 'evil']),
      rows: W.listAgentGrants().filter((g) => g.grantee === 'agent:wide').length,
    };
  });
  checks['trust: an unscoped agent grant writes files'] = u.file === 'ALLOWED';
  checks['trust: ... but reaches no gated Settings / Mcp / Shell member'] =
    /AccessDenied/.test(u.settings) && /AccessDenied/.test(u.grant) && /AccessDenied/.test(u.source);
  checks['trust: ... and lists as one grant'] = u.rows === 1;
}
  checks['trust: an agent writes inside its granted folder'] = r.inside === 'ALLOWED';
  checks['trust: an agent can\'t escape its folder with ..'] = /AccessDenied/.test(r.escape);
  checks['trust: an agent grant doesn\'t cover a sibling folder'] = /AccessDenied/.test(r.sibling);
}
{
  // /lib trust: a package planted on disk (not installed by the shell), and an
  // installed one modified afterwards, don't run at the next boot.
  await page.evaluate(async () => {
    const W = window.WKS;
    await W.vfs.writeFile('/lib/@evil/planted/package.json', JSON.stringify({ name: '@evil/planted', version: '1.0.0' }));
    const lock = JSON.parse(await W.vfs.readFile('/lib/.gcu-lock.json', 'utf8'));
    lock.modules['@evil/planted'] = { alias: '@evil/planted', version: '1.0.0' };   // even listed in the lockfile (as the shell could be tricked into)
    await W.vfs.writeFile('/lib/.gcu-lock.json', JSON.stringify(lock));
    // Tamper with a real builtin's works.js too.
    const p = '/lib/@gcu/hex/works.js';
    await W.vfs.writeFile(p, (await W.vfs.readFile(p, 'utf8')) + '\nwindow.__TAMPERED_RAN = true;');
  });
  const { page: p2, errors: e2 } = await boot(context);
  const ran = await p2.evaluate(() => ({ planted: !!window.__PLANTED_RAN, tampered: !!window.__TAMPERED_RAN,
    hexBack: !!(window.auditable && window.auditable.getExtension && window.auditable.getExtension('@gcu/hex')) }));
  checks['lib trust: a package the shell never installed doesn\'t run'] = ran.planted === false;
  // works.html carries hex as a builtin: the shell rewrites its slot from its
  // own payload whenever /lib differs, so the tamper is simply undone.
  checks['lib trust: a modified builtin is restored, the change never runs'] = ran.tampered === false && ran.hexBack === true;
  for (const e of e2) errors.push('(reboot) ' + e);
  await p2.close();
}

// ── 5. Liveness: a surface that didn't start, or stopped answering, says so ─
{
  // Short timings so this runs in seconds (defaults: 20 s / 15 s / 5 s).
  const tabId = await page.evaluate(() => {
    const W = window.WKS;
    Object.assign(W.liveness, { readyTimeout: 1, every: 400, timeout: 300 });
    window.__sawStart = false;
    const id = W.spawnSurface('stub', { path: '/projects', title: 'Live' });
    const el = W.surfaces.get(id).el;
    new MutationObserver(() => { if (el.querySelector('.works-surface-problem')) window.__sawStart = true; })
      .observe(el, { childList: true });
    return id;
  });
  await waitReady(page, tabId);
  await page.waitForTimeout(300);
  const s1 = await page.evaluate((id) => ({ saw: window.__sawStart, shown: !!window.WKS.surfaces.get(id).el.querySelector('.works-surface-problem') }), tabId);
  checks['liveness: a surface not Ready in time shows the start notice, and Ready clears it'] = s1.saw && !s1.shown;
  // Kill its document (its bus dies with it) while the shell stays fine.
  await page.evaluate((id) => { window.WKS.surfaces.get(id).iframe.src = 'about:blank'; }, tabId);
  const shown = await page.waitForFunction((id) => {
    const box = window.WKS.surfaces.get(id)?.el.querySelector('.works-surface-problem');
    return box && /stopped answering/.test(box.textContent);
  }, tabId, { timeout: 8000 }).then(() => true, () => false);
  checks['liveness: a surface whose bus died shows "stopped answering"'] = shown;
  const badge = await page.evaluate((id) => document.querySelector(`.rails-tab[data-tab-id="${id}"] .rails-tab-badge`)?.textContent, tabId);
  checks['liveness: its tab carries a badge'] = badge === '!';
  // Reload brings it back on a fresh channel.
  await page.evaluate((id) => window.WKS.surfaces.get(id).el.querySelector('.works-surface-problem-primary').click(), tabId);
  await waitReady(page, tabId);
  await page.waitForTimeout(1200);   // a few pings
  const after = await page.evaluate((id) => ({
    overlay: !!window.WKS.surfaces.get(id).el.querySelector('.works-surface-problem'),
    badge: document.querySelector(`.rails-tab[data-tab-id="${id}"] .rails-tab-badge`)?.textContent || '',
  }), tabId);
  checks['liveness: Reload restarts it (Ready, overlay and badge gone)'] = !after.overlay && after.badge === '';
  await page.evaluate((id) => { Object.assign(window.WKS.liveness, { readyTimeout: 20000, every: 15000, timeout: 5000 }); window.WKS.rails.closeTab(id); }, tabId);
}

// ── 6. Uninstalling a package withdraws its services ──────────────────────
{
  const r = await page.evaluate(async () => {
    const W = window.WKS;
    const call = async () => {
      try { await W.worksBus.call({ to: 'pipeline', path: '/', interface: 'Pipeline', member: 'NodeTypes' }, [], { timeout: 8000 }); return 'ok'; }
      catch (e) { return e.code || String(e.message); }
    };
    const before = await call();                 // activates the workbench's pipeline service
    await W.uninstallExtension('@gcu/workbench');
    const after = await call();
    return { before, after };
  });
  checks['uninstall: a running service answers before'] = r.before === 'ok';
  checks['uninstall: ... and is gone after (not left running)'] = /NameHasNoOwner|ServiceUnknown|NoOwner/.test(r.after);
  if (!(/NoOwner/.test(r.after))) notes.push('pipeline after uninstall: ' + r.after);
}

checks['no page errors'] = errors.length === 0;

await browser.close();
server.close();

let ok = true;
console.log(`--- works lifecycle + trust (${TARGET}) ---`);
for (const [name, pass] of Object.entries(checks)) {
  console.log((pass ? 'PASS' : 'FAIL') + ' — ' + name);
  if (!pass) ok = false;
}
for (const n of notes) console.log('  note: ' + n);
for (const e of errors) console.log('  ' + e);
console.log(ok ? '\nworks lifecycle smoke: OK' : '\nworks lifecycle smoke: FAILED');
process.exit(ok ? 0 : 1);
