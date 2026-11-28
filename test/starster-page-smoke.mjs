// STARSTER's page (gentropic.org/wuffle/1993): boots DOSBox in a real browser, runs STARSTER.EXE, and checks
// what the VGA shows — the 640x480 plot, F1's help, F9's Mode X, a dropped CSV becoming FIELD.DAT. Also that the
// page fetches nothing from anywhere but itself. Needs the assembled site:
//   node tools/starster/build.mjs && node tools/starster/web/publish.mjs tools/starster/build/site --emulators <dist>
// Run: node test/starster-page-smoke.mjs [site dir]   (default tools/starster/build/site)
import { chromium } from 'playwright';
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const site = path.resolve(process.argv[2] || path.join(root, 'tools/starster/build/site'));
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
const page = await browser.newPage({ viewport: { width: 1100, height: 1000 } });
const errs = [], foreign = [];
page.on('pageerror', (e) => errs.push(String(e)));
page.on('console', (m) => { if (m.type() === 'error') errs.push(m.text().split('\n')[0]); });
page.on('request', (r) => { if (!r.url().startsWith(BASE) && !r.url().startsWith('blob:') && !r.url().startsWith('data:')) foreign.push(r.url()); });
await page.goto(BASE);

// the canvas, as numbers: its size, and how many of its pixels are each colour
const frame = () => page.evaluate(() => {
  const c = document.getElementById('cv'), d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data, hist = {};
  for (let i = 0; i < d.length; i += 4) { const k = (d[i] << 16) | (d[i + 1] << 8) | d[i + 2]; hist[k] = (hist[k] || 0) + 1; }
  const mid = ((c.height >> 1) * c.width + (c.width >> 2) + 1) * 4;     // inside the help box, in its margin (not on its text)
  return { w: c.width, h: c.height, colours: Object.keys(hist).length, white: hist[0xFFFFFF] || 0, mid: [d[mid], d[mid + 1], d[mid + 2]],
    dark: Object.entries(hist).filter(([k]) => (k >> 16) < 40 && ((k >> 8) & 255) < 40 && (k & 255) < 60).reduce((a, [, v]) => a + v, 0) };
});
const until = async (fn, ms = 30000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { const v = await fn(); if (v) return v; await page.waitForTimeout(250); } return null; };

chk('the page offers a power switch, and fetched nothing yet but itself', await page.isVisible('#start') && foreign.length === 0);
await page.click('#start');
const plot = await until(async () => { const f = await frame(); return f.w === 640 && f.h === 480 && f.white > 100000 && f.colours >= 8 ? f : null; }, 45000);
chk(`DOSBox boots and STARSTER draws the 640x480 plot (${plot ? `${plot.colours} colours, ${plot.white} paper pixels` : 'nothing'})`, !!plot);
await page.screenshot({ path: path.join(root, 'tools/starster/build', 'page-12h.png') });

await page.keyboard.press('F1');
const help = await until(async () => { const f = await frame(); return f.mid[2] > 100 && f.mid[0] < 40 && f.mid[1] < 40 ? f : null; }, 8000);
chk(`F1 opens the help box (navy at the centre: ${help ? help.mid.join(',') : '—'})`, !!help);
await page.keyboard.press('Escape');
await page.waitForTimeout(800);

await page.click('#keys button[data-k="298"]');                  // F9, from the on-screen keys
const modex = await until(async () => { const f = await frame(); return f.w === 320 && f.h === 240 && f.dark > 20000 ? f : null; }, 10000);
chk(`the on-screen F9 switches to Mode X (${modex ? `${modex.w}x${modex.h}` : '—'})`, !!modex);
await page.screenshot({ path: path.join(root, 'tools/starster/build', 'page-modex.png') });

// a wuffle desk export, dropped: becomes C:\FIELD.DAT, and STARSTER reads it (10 planes)
const csv = 'dip direction,dip\n' + Array.from({ length: 10 }, (_, i) => `${(120 + i * 3) % 360},${40 + i}`).join('\n') + '\n';
await page.evaluate((text) => {
  const dt = new DataTransfer(); dt.items.add(new File([text], 'joints.csv', { type: 'text/csv' }));
  document.getElementById('screen').dispatchEvent(new DragEvent('drop', { dataTransfer: dt, bubbles: true, cancelable: true }));
}, csv);
await until(async () => (await page.textContent('#what')) === 'booting…', 5000);
const dropped = await until(async () => { const f = await frame(); return (await page.textContent('#what')) !== 'booting…' && f.w === 640 && f.white > 100000 ? f : null; }, 45000);
chk('a dropped CSV reboots into STARSTER with it', !!dropped && (await page.textContent('#status')).includes('FIELD.DAT'));
await page.screenshot({ path: path.join(root, 'tools/starster/build', 'page-dropped.png') });

chk(`nothing fetched from anywhere else (${foreign.join(', ') || 'none'})`, foreign.length === 0);
chk(`no page errors (${errs.join(' ; ') || 'none'})`, errs.length === 0);
await browser.close(); server.close();
console.log(`starster-page-smoke: ${pass} passed, ${fail} failed`);
process.exit(fail ? 1 : 0);
