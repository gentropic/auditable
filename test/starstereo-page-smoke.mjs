// StarStereo's page (gentropic.org/wuffle/1993): the GCU workbench around DOS machines running STARSTER.EXE.
// Boots DOSBox in a real browser and checks the machine and the page around it:
//   the 640x480 plot under StarStereo's menu bar; F10 and Alt reach DOS (not the page's menu bar) while a
//   machine has the keys; the drives panel lists C: and E:; a file put on E: from the page is on the running
//   machine at once; a file DOS writes on E: comes back to the page and onto a second PC's E:; the editor saves
//   onto a drive and the machine sees it; the host key (Right Ctrl) moves the keys between panes and DOS never
//   sees it; the CPU switch restarts with the drives carried; everything is kept across a reload (IndexedDB);
//   Reset everything starts over — and the page fetches nothing from anywhere but itself.
// Needs the assembled site:
//   node tools/starstereo/build.mjs && node tools/starstereo/web/publish.mjs tools/starstereo/build/site --emulators <dist>
// Run: node test/starstereo-page-smoke.mjs [site dir]   (default tools/starstereo/build/site)
import { chromium } from 'playwright';
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const site = path.resolve(process.argv[2] || path.join(root, 'tools/starstereo/build/site'));
const shots = path.join(root, 'tools/starstereo/build');
if (!fs.existsSync(path.join(site, 'emulators', 'wdosbox.wasm'))) { console.error(`no assembled site at ${site}`); process.exit(1); }
const MIME = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm', '.TXT': 'text/plain', '.png': 'image/png' };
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
const context = await browser.newContext({ viewport: { width: 1500, height: 1000 }, colorScheme: 'dark' });
const page = await context.newPage();
const errs = [], foreign = [];
page.on('pageerror', (e) => errs.push(String(e)));
page.on('console', (m) => { if (m.type() === 'error') errs.push(m.text().split('\n')[0]); });
page.on('request', (r) => { if (!r.url().startsWith(BASE) && !r.url().startsWith('blob:') && !r.url().startsWith('data:')) foreign.push(r.url()); });
const until = async (fn, ms = 30000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { const v = await fn(); if (v) return v; await page.waitForTimeout(250); } return null; };
const ready = () => until(() => page.evaluate(() => !!window.__starster), 15000);

// a machine's screen, as numbers: its size, how many pixels are each colour, two probe pixels
const frame = (i = 0) => page.evaluate((i) => {
  const c = [...window.__starster.machines.values()][i].src, d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data, hist = {};
  for (let k = 0; k < d.length; k += 4) { const v = (d[k] << 16) | (d[k + 1] << 8) | d[k + 2]; hist[v] = (hist[v] || 0) + 1; }
  const px = (x, y) => { const k = (y * c.width + x) * 4; return [d[k], d[k + 1], d[k + 2]]; };
  return { w: c.width, h: c.height, colours: Object.keys(hist).length, white: hist[0xFFFFFF] || 0, top: px(4, 4), mid: px(c.width >> 1, c.height >> 1) };
}, i);
const grey = (p) => p[0] > 170 && p[0] < 210 && Math.abs(p[0] - p[1]) < 8 && Math.abs(p[1] - p[2]) < 8;
const plotUp = (i = 0, ms = 45000) => until(async () => { const f = await frame(i); return f.w === 640 && f.h === 480 && f.white > 100000 && f.colours >= 8 && grey(f.top) ? f : null; }, ms);
const pc = (i) => `[...window.__starster.machines.values()][${i}]`;
const onDrive = (i, d, name) => page.evaluate(async ([i, d, name]) => { const m = [...window.__starster.machines.values()][i]; const t = await m.tree(); return t[d].some(([n]) => n === name); }, [i, d, name]);
const dosRead = (i, p) => page.evaluate(async ([i, p]) => { const m = [...window.__starster.machines.values()][i]; return new TextDecoder().decode(await m.ci.fsReadFile(p)); }, [i, p]);
const listed = () => page.evaluate(() => [...document.querySelectorAll('.drives .row.file .n')].map((s) => s.textContent));
const hold = async (key, ms = 120) => { await page.keyboard.down(key); await page.waitForTimeout(ms); await page.keyboard.up(key); };
// typed at the DOS prompt (each key held long enough for DOSBox)
const typeDos = async (s) => { for (const ch of s) { if (ch === '\n') await hold('Enter'); else if (ch === ':') { await page.keyboard.down('Shift'); await hold('Semicolon'); await page.keyboard.up('Shift'); } else if (ch === '>') { await page.keyboard.down('Shift'); await hold('Period'); await page.keyboard.up('Shift'); } else if (ch === '\\') await hold('Backslash'); else if (ch === ' ') await hold('Space'); else if (ch === '.') await hold('Period'); else await hold(/\d/.test(ch) ? 'Digit' + ch : 'Key' + ch.toUpperCase()); await page.waitForTimeout(30); } };

await page.goto(BASE);
await ready();
chk('the workbench comes up: the drives, one PC (off), the menu bar, and nothing fetched but itself',
  await page.isVisible('.drives') && await page.isVisible('.pc .off button') && (await page.$$eval('#menus button', (b) => b.map((x) => x.textContent))).join() === 'File,Machine,View,Help' && foreign.length === 0);
const first = await until(async () => { const l = await listed(); return l.includes('WORKSPAC.TXT') ? l : null; }, 5000);
chk(`the drives list C: and the workspace (${(first || []).join(', ')})`, !!first && ['STARSTER.EXE', 'FIELD94.DAT', 'README.TXT', 'MORE.COM', 'WORKSPAC.TXT'].every((n) => first.includes(n)));

await page.evaluate((p) => eval(p).setCpu('max'), pc(0));     // Turbo: the test needn't wait for a 386
await page.click('.pc .off button');
const plot = await plotUp(0);
chk(`PC 1 boots into StarStereo: the 640x480 plot under its grey menu bar (${plot ? `${plot.colours} colours` : 'nothing'})`, !!plot);
await page.waitForTimeout(500);
await page.click('.pc canvas');
await hold('Escape');                                           // past the splash
await page.waitForTimeout(800);
await page.screenshot({ path: path.join(shots, 'page-workbench.png') });

await hold('F10');
const menu = await until(async () => { const f = await frame(); return f.top[2] > 100 && f.top[0] < 40 ? f : null; }, 8000);
chk('F10 with the machine focused opens StarStereo\'s menu, not the page\'s', !!menu && !(await page.evaluate(() => !!document.querySelector('.gcu-menu'))));
await hold('Escape'); await page.waitForTimeout(500);

// the host key: Right Ctrl + 1 → the drives have the keys; DOS saw no Ctrl
await page.keyboard.down('ControlRight');
const hinted = await page.isVisible('.hosthint');
await page.keyboard.press('Digit1');
await page.keyboard.up('ControlRight');
chk('Right Ctrl shows the panes, and Right Ctrl+1 gives the keys to the drives', hinted && await page.evaluate(() => document.activeElement?.classList.contains('drives')));
await page.keyboard.down('ControlRight'); await page.keyboard.press('Digit2'); await page.keyboard.up('ControlRight');
chk('Right Ctrl+2 gives them back to PC 1', await page.evaluate((p) => document.activeElement === eval(p).cv, pc(0)));

// the page puts a file on E: → it is on the running machine at once
await page.evaluate(() => { const s = window.__starster; return s.store.write('/work/JOINTS.CSV', new TextEncoder().encode('dipdir,dip\r\n120,40\r\n130,42\r\n')); });
chk('a file the page puts on E: is on the running machine, no restart', !!(await until(() => onDrive(0, 'E', 'JOINTS.CSV'), 5000)));

// the editor: open WORKSPAC.TXT, change it, Ctrl+S → the machine reads the new text
await page.evaluate(() => { const s = window.__starster; s.editors.edit(s.where(null, 'E', 'WORKSPAC.TXT')); });
await until(() => page.isVisible('.ed textarea'), 5000);
await page.click('.ed textarea'); await page.keyboard.press('Control+End'); await page.keyboard.type('EDITED ON THE PAGE');
await page.keyboard.press('Control+s');
const edited = await until(async () => (await dosRead(0, 'E/WORKSPAC.TXT')).includes('EDITED ON THE PAGE\r\n') || (await dosRead(0, 'E/WORKSPAC.TXT')).endsWith('EDITED ON THE PAGE'), 5000);
chk('the editor saves onto E: and the running machine has the new text (DOS line ends)', !!edited && (await dosRead(0, 'E/WORKSPAC.TXT')).includes('\r\n'));
await page.screenshot({ path: path.join(shots, 'page-editor.png') });

// a second PC: E: is shared
await page.evaluate(() => window.__starster.newMachine());
await until(() => page.evaluate(() => window.__starster.machines.size === 2), 5000);
await page.evaluate((p) => eval(p).setCpu('max'), pc(1));
await page.evaluate((p) => eval(p).boot(), pc(1));
const plot2 = await plotUp(1);
chk('a second PC boots, with the workspace\'s files on its E:', !!plot2 && await onDrive(1, 'E', 'JOINTS.CSV'));

// DOS writes on E: (at the prompt on PC 2) → the page keeps it, and PC 1 has it too
await page.evaluate((p) => eval(p).focus(), pc(1));
await page.waitForTimeout(300);
await hold('Escape'); await page.waitForTimeout(400);
await page.keyboard.down('Alt'); await hold('KeyX'); await page.keyboard.up('Alt');       // Alt-X: StarStereo exits to DOS
await page.waitForTimeout(1500);
await typeDos('echo written by dos > e:\\dosnote.txt\n');
const back = await until(async () => (await listed()).includes('DOSNOTE.TXT') && await onDrive(0, 'E', 'DOSNOTE.TXT'), 15000);
chk('a file DOS writes on E: on PC 2 comes back to the drives panel and onto PC 1\'s E:', !!back && /written by dos/i.test(await dosRead(0, 'E/DOSNOTE.TXT')));
await page.screenshot({ path: path.join(shots, 'page-two-pcs.png') });

// the CPU switch: a restart at the new speed, the drives carried
await page.evaluate((p) => { window.__ci0 = eval(p).ci; return eval(p).setCpu('15000'); }, pc(0));
const carried = await until(async () => await page.evaluate((p) => eval(p).ci && eval(p).ci !== window.__ci0, pc(0)) && await onDrive(0, 'E', 'DOSNOTE.TXT') && await plotUp(0, 1000), 60000);
chk('changing the CPU restarts at that speed, and the drives come along', !!carried && (await page.evaluate((p) => eval(p).cpu, pc(0))) === '15000');

// kept across a reload: the two PCs, the workspace, the edit
await page.evaluate(async () => { for (const m of window.__starster.machines.values()) await m.stop(); });
await page.reload(); await ready();
await until(() => page.evaluate(() => window.__starster.machines.size === 2), 5000);
const keptText = await page.evaluate(async () => new TextDecoder().decode(await window.__starster.store.read('/work/WORKSPAC.TXT')));
chk('a reload keeps both PCs, their CPUs, the workspace and the edit (IndexedDB)',
  (await page.evaluate(() => [...window.__starster.machines.values()].map((m) => m.cpu).join())) === '15000,max' && (await listed()).includes('DOSNOTE.TXT') && keptText.includes('EDITED ON THE PAGE'));

// Reset everything: back to the first visit
await page.evaluate(() => { document.querySelector('#menus button').click(); });
await page.waitForTimeout(300);
await page.click('.gcu-menu >> text=Reset everything…');
await page.waitForTimeout(300);
await Promise.all([page.waitForNavigation(), page.click('.gcu-dialog button[data-default="true"]')]);
await ready();
await until(() => page.evaluate(() => window.__starster.machines.size === 1), 5000);
chk('File › Reset everything starts over: one PC, the workspace as it came', (await page.evaluate(() => window.__starster.machines.size)) === 1 && !(await listed()).includes('DOSNOTE.TXT') && (await listed()).includes('WORKSPAC.TXT'));

chk(`nothing fetched from anywhere else (${foreign.join(', ') || 'none'})`, foreign.length === 0);
chk(`no page errors (${errs.join(' ; ') || 'none'})`, errs.length === 0);
await browser.close(); server.close();
console.log(`starstereo-page-smoke: ${pass} passed, ${fail} failed`);
process.exit(fail ? 1 : 0);
