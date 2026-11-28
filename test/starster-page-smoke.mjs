// StarStereo's page (gentropic.org/wuffle/1993): boots DOSBox in a real browser, runs STARSTER.EXE, and checks
// what the VGA shows and what the page does around it: the 640x480 plot, F1's Keys box, F10's menus, the on-screen
// F9 to Mode X, a dropped CSV landing on C: (live, no restart) and listed under Drives, MORE.COM on C:, the CPU
// switch restarting with the files carried — and that the page fetches nothing from anywhere but itself.
// Needs the assembled site:
//   node tools/starster/build.mjs && node tools/starster/web/publish.mjs tools/starster/build/site --emulators <dist>
// Run: node test/starster-page-smoke.mjs [site dir]   (default tools/starster/build/site)
import { chromium } from 'playwright';
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const site = path.resolve(process.argv[2] || path.join(root, 'tools/starster/build/site'));
const shots = path.join(root, 'tools/starster/build');
if (!fs.existsSync(path.join(site, 'emulators', 'wdosbox.wasm'))) { console.error(`no assembled site at ${site}`); process.exit(1); }
const MIME = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.TXT': 'text/plain', '.png': 'image/png' };
const server = http.createServer((req, res) => {
  const f = path.join(site, decodeURIComponent(req.url.split('?')[0]).replace(/\/$/, '/index.html'));
  if (!f.startsWith(site)) { res.writeHead(403); res.end(); return; }
  fs.readFile(f, (e, d) => { if (e) { res.writeHead(404); res.end(); return; } res.writeHead(200, { 'Content-Type': MIME[path.extname(f)] || 'application/octet-stream' }); res.end(d); });
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const BASE = `http://127.0.0.1:${server.address().port}/`;

let pass = 0, fail = 0;
const chk = (n, ok) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${n}`); ok ? pass++ : fail++; };
const browser = await chromium.launch();
const page = await browser.newPage({ viewport: { width: 1280, height: 1100 } });
const errs = [], foreign = [];
page.on('pageerror', (e) => errs.push(String(e)));
page.on('console', (m) => { if (m.type() === 'error') errs.push(m.text().split('\n')[0]); });
page.on('request', (r) => { if (!r.url().startsWith(BASE) && !r.url().startsWith('blob:') && !r.url().startsWith('data:')) foreign.push(r.url()); });
await page.goto(BASE);

// the canvas, as numbers: its size, how many pixels are each colour, and two probe pixels
const frame = () => page.evaluate(() => {
  const c = document.getElementById('cv'), d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data, hist = {};
  for (let i = 0; i < d.length; i += 4) { const k = (d[i] << 16) | (d[i + 1] << 8) | d[i + 2]; hist[k] = (hist[k] || 0) + 1; }
  const px = (x, y) => { const i = (y * c.width + x) * 4; return [d[i], d[i + 1], d[i + 2]]; };
  return { w: c.width, h: c.height, colours: Object.keys(hist).length, white: hist[0xFFFFFF] || 0, top: px(4, 4), mid: px(c.width >> 1, c.height >> 1),
    dark: Object.entries(hist).filter(([k]) => (k >> 16) < 40 && ((k >> 8) & 255) < 40 && (k & 255) < 60).reduce((a, [, v]) => a + v, 0) };
});
const until = async (fn, ms = 30000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { const v = await fn(); if (v) return v; await page.waitForTimeout(250); } return null; };
const grey = (p) => p[0] > 170 && p[0] < 210 && Math.abs(p[0] - p[1]) < 8 && Math.abs(p[1] - p[2]) < 8;
const onC = (name) => page.evaluate((n) => [...document.querySelectorAll('#lsC li span')].some((s) => s.textContent === n), name);

chk('the page offers a power switch and a CPU switch, and fetched nothing yet but itself',
  await page.isVisible('#start') && (await page.$$eval('#cpu option', (o) => o.length)) === 4 && foreign.length === 0);
await page.selectOption('#cpu', 'max');                        // Turbo: the test needn't wait for a 386
chk('Turbo lights its LED', await page.evaluate(() => document.getElementById('turbo').classList.contains('on')));
await page.click('#start');
const plot = await until(async () => { const f = await frame(); return f.w === 640 && f.h === 480 && f.white > 100000 && f.colours >= 8 && grey(f.top) ? f : null; }, 45000);
chk(`DOSBox boots into StarStereo: the 640x480 plot under its grey menu bar (${plot ? `${plot.colours} colours` : 'nothing'})`, !!plot);
await page.waitForTimeout(500);
await page.keyboard.press('Escape');                           // past the splash
await page.waitForTimeout(800);
await page.screenshot({ path: path.join(shots, 'page-12h.png') });

const listed = await until(() => page.evaluate(() => { const l = [...document.querySelectorAll('#lsC li span')].map((s) => s.textContent); return l.length ? l : null; }), 8000);
chk(`Drives lists C: (${(listed || []).join(', ')})`, !!listed && ['STARSTER.EXE', 'MORE.COM', 'FIELD94.DAT', 'README.TXT'].every((n) => listed.includes(n)));

await page.keyboard.press('F1');
const keys = await until(async () => { const f = await frame(); return grey(f.mid) ? f : null; }, 8000);
chk('F1 opens the Keys box (grey, over the net)', !!keys);
await page.keyboard.press('Escape');
await page.waitForTimeout(600);
await page.keyboard.press('F10');
const menu = await until(async () => { const f = await frame(); return f.top[2] > 100 && f.top[0] < 40 ? f : null; }, 8000);
chk('F10 opens the File menu (File goes navy in the bar)', !!menu);
await page.screenshot({ path: path.join(shots, 'page-menu.png') });
await page.keyboard.press('Escape');
await page.waitForTimeout(600);

await page.click('#keys button[data-k="298"]');               // F9, from the on-screen keys
const modex = await until(async () => { const f = await frame(); return f.w === 320 && f.h === 240 && f.dark > 20000 ? f : null; }, 10000);
chk(`the on-screen F9 switches to Mode X (${modex ? `${modex.w}x${modex.h}` : '—'})`, !!modex);
await page.screenshot({ path: path.join(shots, 'page-modex.png') });

// a wuffle desk export, dropped: onto C:, live — no restart
const csv = 'dip direction,dip\n' + Array.from({ length: 10 }, (_, i) => `${(120 + i * 3) % 360},${40 + i}`).join('\n') + '\n';
await page.evaluate(() => { window.__ciBefore = window.__starster.ci; });
await page.evaluate((text) => {
  const dt = new DataTransfer(); dt.items.add(new File([text], 'joints.csv', { type: 'text/csv' }));
  document.getElementById('screen').dispatchEvent(new DragEvent('drop', { dataTransfer: dt, bubbles: true, cancelable: true }));
}, csv);
const dropped = await until(() => onC('joints.csv'), 10000);
chk('a dropped CSV lands on C: and is listed, with no restart',
  !!dropped && (await page.textContent('#status')).includes('on C:') && await page.evaluate(() => window.__starster.ci === window.__ciBefore));

// the CPU switch: a restart at the new speed, carrying C:'s files
await page.selectOption('#cpu', '15000');
const carried = await until(async () => {
  const f = await frame();
  return f.w === 640 && f.white > 100000 && await page.evaluate(() => window.__starster.ci && window.__starster.ci !== window.__ciBefore) && await onC('joints.csv') ? f : null;
}, 60000);
chk('changing the CPU restarts at that speed, and the dropped file comes along',
  !!carried && !(await page.evaluate(() => document.getElementById('turbo').classList.contains('on'))));

chk(`nothing fetched from anywhere else (${foreign.join(', ') || 'none'})`, foreign.length === 0);
chk(`no page errors (${errs.join(' ; ') || 'none'})`, errs.length === 0);
await browser.close(); server.close();
console.log(`starster-page-smoke: ${pass} passed, ${fail} failed`);
process.exit(fail ? 1 : 0);
