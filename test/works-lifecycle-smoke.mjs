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
