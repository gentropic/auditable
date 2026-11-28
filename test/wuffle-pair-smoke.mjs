// wuffle pair smoke — a desk and a phone (two isolated Chromium contexts) paired through the REAL relays
// (thurn + taxis): the desk's link opens the compass, the phone's orientation becomes the desk's cursor, its
// measure button records through the console's own `add`, a held press records the held reading, and rotate
// mode turns the net. Also: neither page opens a socket before a pairing starts. Needs the network.
// Run: node test/wuffle-pair-smoke.mjs   (needs `node build.js --target=wuffle`; `--dev` runs the dev tree)
import { chromium } from 'playwright';
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { compass, conversions, mat3 } from '../ext/bearing/index.js';

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const DEV = process.argv.includes('--dev');
const PAGE = DEV ? '/tools/wuffle/index.html' : '/wuffle.html';
const MIME = { '.html': 'text/html', '.js': 'text/javascript', '.json': 'application/json', '.css': 'text/css' };
const server = http.createServer((req, res) => {
  const file = path.join(root, decodeURIComponent(req.url.split('?')[0]));
  if (!file.startsWith(root)) { res.writeHead(403); res.end(); return; }
  fs.readFile(file, (err, data) => { if (err) { res.writeHead(404); res.end(); return; } res.writeHead(200, { 'Content-Type': MIME[path.extname(file)] || 'application/octet-stream' }); res.end(data); });
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const BASE = `http://127.0.0.1:${server.address().port}`;
if (!DEV && !fs.existsSync(path.join(root, 'wuffle.html'))) { console.error('wuffle.html not built — run: node build.js --target=wuffle'); process.exit(1); }

let pass = 0, fail = 0;
const chk = (name, ok) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${name}`); ok ? pass++ : fail++; };
const until = async (page, fn, arg, ms = 20000) => page.waitForFunction(fn, arg, { timeout: ms }).then(() => true).catch(() => false);
const near = (a, b, t) => Math.abs(a - b) <= t;
const azNear = (a, b, t) => Math.abs(((a - b) % 360 + 540) % 360 - 180) <= t;

const browser = await chromium.launch();
const open = async (who, opts = {}) => {
  const ctx = await browser.newContext(opts);
  const page = await ctx.newPage();
  const sockets = [], errs = [];
  page.on('websocket', (ws) => sockets.push(ws.url()));
  page.on('pageerror', (e) => errs.push(String(e)));
  page.on('console', (m) => { if (m.type() === 'error' && !/WebSocket connection to/.test(m.text())) errs.push(m.text()); });
  return { page, sockets, errs };
};

// ── the desk
const desk = await open('desk', { viewport: { width: 1280, height: 800 } });
await desk.page.goto(`${BASE}${PAGE}?desk`);
chk('the desk boots', await until(desk.page, () => !!window.__wuffleDesk?.phone));
await desk.page.evaluate(() => window.__wuffleDesk.restored);
await desk.page.evaluate(() => window.__wuffleDesk.addData('dd,dip\n045,30\n130,60\n', 'two.csv'));
await desk.page.waitForTimeout(600);
chk(`no socket before pairing (desk opened ${desk.sockets.length})`, desk.sockets.length === 0);
const menu = await desk.page.evaluate(() => { const T = [...document.querySelectorAll('.wmenus *')].find((e) => e.textContent.trim() === 'Tools'); return !!T; });
chk('the Tools menu is there to pair from', menu);

await desk.page.evaluate(() => window.__wuffleDesk.phone.start());
const url = await desk.page.evaluate(() => window.__wuffleDesk.phone.url);
chk(`the pairing link opens this page with the room in the fragment (${url && url.replace(/#pair=.*/, '#pair=…')})`, /^http:\/\/127\.0\.0\.1:\d+\/.*#pair=[A-Za-z0-9_-]+$/.test(url || ''));
const chipWaiting = await desk.page.evaluate(() => document.querySelector('.wphone')?.textContent);
chk(`the desk's chip waits (“${chipWaiting}”), the badge says paired`, /waiting|connecting/.test(chipWaiting || '') && (await desk.page.evaluate(() => document.querySelector('.wposture').textContent)) === '● paired');

// ── the phone (a phone-sized context with touch); before it opens the link, a plain compass page connects nowhere
const phone = await open('phone', { viewport: { width: 400, height: 800 }, hasTouch: true, isMobile: true });
await phone.page.goto(`${BASE}${PAGE}`);
await until(phone.page, () => !!window.__wuffle);
await phone.page.waitForTimeout(400);
chk(`a compass page without a pairing opens no socket (${phone.sockets.length})`, phone.sockets.length === 0);
await phone.page.goto(url);
chk('the link opens the compass', await until(phone.page, () => !!window.__wuffle && !!window.__wuffle.link));
chk('the fragment is taken off the address bar', await phone.page.evaluate(() => !location.hash));
chk('desk and phone find each other through thurn + taxis', await until(desk.page, () => window.__wuffleDesk.phone.connected, null, 30000)
  && await until(phone.page, () => window.__wuffle.link.connected, null, 10000));
chk(`the phone's chip says what it drives (“${await phone.page.evaluate(() => document.getElementById('link').textContent)}”)`,
  await phone.page.evaluate(() => document.getElementById('link').textContent === 'desk · cursor'));

// orientation on the phone: a stream of deviceorientationabsolute events, as Android sends
const tilt = (a, b, g, n = 6) => phone.page.evaluate(async ([a, b, g, n]) => {
  for (let i = 0; i < n; i++) { window.dispatchEvent(new DeviceOrientationEvent('deviceorientationabsolute', { alpha: a, beta: b, gamma: g, absolute: true })); await new Promise((r) => setTimeout(r, 60)); }
}, [a, b, g, n]);
await tilt(20, 35, -10);
chk('the phone’s frame reaches the desk', await until(desk.page, () => !!window.__wuffleDesk.phone.reading, null, 5000));
const rd = await desk.page.evaluate(() => window.__wuffleDesk.phone.reading);
const ph = await phone.page.evaluate(() => window.__wuffle.reading);
const pole = rd.R[8] > 0 ? [-rd.R[2], -rd.R[5], -rd.R[8]] : [rd.R[2], rd.R[5], rd.R[8]];
const [dd, dip] = conversions.dcosToPlane(pole);
chk(`the desk reads the phone’s plane (${dd.toFixed(1)}/${dip.toFixed(1)} vs the phone's ${ph.d1.toFixed(1)}/${ph.d2.toFixed(1)}; north ${rd.north})`,
  azNear(dd, ph.d1, 0.2) && near(dip, ph.d2, 0.2) && rd.north === 'magnetic');
const cursor = await until(desk.page, () => !!document.querySelector('.wphone-g .wphone-gc')?.getAttribute('d'), null, 3000);
chk('the cursor is drawn on the active net (a great circle + its pole)', cursor && await desk.page.evaluate(() => !!document.querySelector('.wphone-g .wphone-pole')));
chk(`the status line reads the phone (“${await desk.page.evaluate(() => document.querySelector('.wst-hover').textContent)}”)`,
  await desk.page.evaluate(() => /^phone · plane \d/.test(document.querySelector('.wst-hover').textContent)));

// measure → the desk's console adds it, into "phone planes"
await phone.page.tap('#measure');
chk('a measurement goes in through the console’s add', await until(desk.page, () => window.__wuffleDesk.project.datasets.some((d) => d.name === 'phone planes' && d.rows.length === 1), null, 5000));
const row1 = await desk.page.evaluate(() => { const d = window.__wuffleDesk.project.datasets.find((x) => x.name === 'phone planes'); return { row: d.rows[0], kind: d.kind, cols: d.columns }; });
const log1 = await phone.page.evaluate(() => window.__wuffle.log.at(-1));
chk(`the row is the phone's own measurement (${JSON.stringify(row1.row)} vs ${log1.d1}/${log1.d2})`,
  row1.kind === 'planes' && Object.values(row1.row).includes(log1.d1) && Object.values(row1.row).includes(log1.d2) && JSON.stringify(row1.row).includes('phone 1 · magnetic N'));
chk('the phone keeps it in its own log too', await phone.page.evaluate(() => window.__wuffle.log.length === 1));
chk('and it is drawn on the active net', await desk.page.evaluate(() => { const p = window.__wuffleDesk.project, d = p.datasets.find((x) => x.name === 'phone planes'); return p.layersOf(p.activeDiagram).some((L) => L.datasetId === d.id); }));
chk('the console has the add, as typed (its history + transcript)', await desk.page.evaluate(() => {
  const C = window.__wuffleDesk.console;
  return C.history.some((l) => /^add p \d{3}\/\d+ --to "phone planes"/.test(l)) && /phone planes/.test(C.transcript);
}));

// held: press, the phone moves, release — the HELD reading is what's recorded
await tilt(100, 50, 5);
const before = await phone.page.evaluate(() => ({ ...window.__wuffle.reading }));
const box = await phone.page.locator('#measure').boundingBox();
await phone.page.mouse.move(box.x + box.width / 2, box.y + box.height / 2);
await phone.page.mouse.down();
chk('pressing holds the reading', await phone.page.evaluate(() => !!window.__wuffle.held && document.getElementById('measure').classList.contains('held')));
await tilt(250, 10, 30);
const during = await phone.page.evaluate(() => ({ ...window.__wuffle.reading }));
chk(`the dial doesn't move while held (${before.d1.toFixed(0)}/${before.d2.toFixed(0)} → ${during.d1.toFixed(0)}/${during.d2.toFixed(0)})`, before.d1 === during.d1 && before.d2 === during.d2);
await phone.page.mouse.up();
await until(desk.page, () => window.__wuffleDesk.project.datasets.find((d) => d.name === 'phone planes')?.rows.length === 2, null, 5000);
const log2 = await phone.page.evaluate(() => window.__wuffle.log.at(-1));
chk(`release records the held reading (${log2.d1}/${log2.d2}, held ${Math.round(before.d1)}/${Math.round(before.d2)}), once`,
  log2.d1 === Math.round(before.d1) % 360 && log2.d2 === Math.round(before.d2) && await phone.page.evaluate(() => window.__wuffle.log.length === 2));
chk('… and on the desk', await desk.page.evaluate((v) => { const d = window.__wuffleDesk.project.datasets.find((x) => x.name === 'phone planes'); return d.rows.length === 2 && Object.values(d.rows[1]).includes(v); }, log2.d1));

// rotate, ANCHORED (the default): the phone flat, screen up, top north IS the unturned net; M = R
chk('the desk turns anchored by default', await desk.page.evaluate(() => { try { localStorage.removeItem('wuffle.pair.anchor'); } catch {} return window.__wuffleDesk.phone.anchor === 'absolute'; }));
await desk.page.evaluate(() => window.__wuffleDesk.phone.setMode('rotate'));
chk('the phone hears the desk’s mode', await until(phone.page, () => document.getElementById('link').textContent === 'desk · rotate' && window.__wuffle.link.anchor === 'absolute', null, 5000));
chk('the cursor goes in rotate mode', await desk.page.evaluate(() => !document.querySelector('.wphone-g')));
const netM = () => desk.page.evaluate(() => { const p = window.__wuffleDesk.project; return p.diagram(p.activeDiagram).props.matrix; });
const dev = (M, W) => (M ? Math.max(...M.map((x, i) => Math.abs(x - W[i]))) : Infinity);
await tilt(0, 0, 0); await desk.page.waitForTimeout(300);
let M = await netM();
chk(`flat, screen up, top north = the net unturned (max |Δ| from I ${dev(M, mat3.identity()).toExponential(1)})`, dev(M, mat3.identity()) < 2e-3);
await tilt(0, 40, 0); await desk.page.waitForTimeout(300);
M = await netM();
chk(`top tipped up 40°: the net is the phone’s frame (M = R, max |Δ| ${dev(M, compass.deviceOrientationMatrix(0, 40, 0)).toExponential(1)})`, dev(M, compass.deviceOrientationMatrix(0, 40, 0)) < 2e-3);
// from the phone: its chip opens the desk's choices (it used to unpair)
await phone.page.tap('#link');
chk('the phone’s chip opens a panel, and stays paired', await phone.page.evaluate(() => !document.getElementById('linkmenu').hidden && window.__wuffle.link.connected));
chk('anchored: the panel shows rotate + anchored on; re-centre and reset off (the phone IS the net)', await phone.page.evaluate(() => {
  const b = (d) => document.querySelector(`#linkmenu [data-do="${d}"]`);
  return b('rotate').classList.contains('on') && b('absolute').classList.contains('on') && b('recentre').disabled && b('reset').disabled; }));
// FROM WHERE IT IS, chosen on the phone: the net stays put, then turns as the phone has since
await phone.page.tap('#linkmenu [data-do="relative"]');
chk('the phone switches the desk to turning from where it is', await until(desk.page, () => window.__wuffleDesk.phone.anchor === 'relative', null, 5000));
const Mhold = await netM();
await tilt(0, 40, 0); await desk.page.waitForTimeout(300);
chk('… the net stays where it was (no jump)', dev(await netM(), Mhold) < 2e-3);
await tilt(90, 40, 0); await desk.page.waitForTimeout(300);
const wantRel = mat3.multiply(mat3.multiply(compass.deviceOrientationMatrix(90, 40, 0), mat3.transpose(compass.deviceOrientationMatrix(0, 40, 0))), Mhold);
chk(`… then turns as the phone has (M = R·R₀ᵀ·M₀, max |Δ| ${dev(await netM(), wantRel).toExponential(1)})`, dev(await netM(), wantRel) < 2e-3);
await phone.page.tap('#link');
chk('relative: re-centre and reset are on', await phone.page.evaluate(() => { const b = (d) => document.querySelector(`#linkmenu [data-do="${d}"]`); return !b('recentre').disabled && !b('reset').disabled; }));
await phone.page.tap('#linkmenu [data-do="reset"]');
chk('“reset the net” from the phone puts the desk’s net north-up', await until(desk.page, () => { const p = window.__wuffleDesk.project; return !p.diagram(p.activeDiagram).props.matrix; }, null, 5000));
await tilt(0, 40, 0); await desk.page.waitForTimeout(300);
chk('… and the phone’s pose then is the start: no jump', await desk.page.evaluate(() => { const p = window.__wuffleDesk.project, M = p.diagram(p.activeDiagram).props.matrix; return !M || Math.abs(M[0] - 1) + Math.abs(M[4] - 1) + Math.abs(M[8] - 1) < 1e-3; }));
await desk.page.evaluate(() => window.__wuffleDesk.phone.setMode('rotate', 'absolute'));
await phone.page.tap('#link'); await phone.page.tap('#linkmenu [data-do="cursor"]');
chk('the phone switches the desk to the cursor', await until(desk.page, () => window.__wuffleDesk.phone.mode === 'cursor', null, 5000)
  && await phone.page.evaluate(() => document.getElementById('link').textContent === 'desk · cursor' && document.getElementById('linkmenu').hidden));
// the net's own menu: Reset rotation, there and not only in the diagram's submenu
await desk.page.evaluate(() => { const p = window.__wuffleDesk.project; p.setDiagramProps(p.activeDiagram, { matrix: [0, -1, 0, 1, 0, 0, 0, 0, 1] }); });
const netBox = await desk.page.locator('.wn-stage svg').first().boundingBox();
await desk.page.mouse.click(netBox.x + netBox.width * 0.5, netBox.y + netBox.height * 0.08, { button: 'right' });
const resetItem = desk.page.locator('.gcu-menu-item, [role="menuitem"]', { hasText: 'Reset rotation' }).first();
chk('the net’s right-click menu has Reset rotation', await resetItem.isVisible().catch(() => false));
await resetItem.click().catch(() => {});
chk('… and it resets the net', await until(desk.page, () => { const p = window.__wuffleDesk.project; return !p.diagram(p.activeDiagram).props.matrix; }, null, 3000));

// Help → the manual, in a new tab (window.open caught: the test opens nothing)
await desk.page.evaluate(() => { window.__opened = []; window.open = (u, t, f) => { window.__opened.push([u, t, f]); return null; }; });
await desk.page.locator('.wmenus').getByText('Help', { exact: true }).click();
const manualItem = desk.page.locator('.gcu-menu-item, [role="menuitem"]', { hasText: 'The manual (PDF)' }).first();
chk('Help has the manual', await manualItem.isVisible().catch(() => false));
await manualItem.click().catch(() => {});
const opened = await desk.page.evaluate(() => window.__opened);
chk(`… which opens in a new tab (${JSON.stringify(opened[0] || null)})`, opened.length === 1 && opened[0][0] === 'https://gentropic.org/wuffle/wuffle-manual.pdf' && opened[0][1] === '_blank');

// stop
await desk.page.evaluate(() => window.__wuffleDesk.phone.stop());
chk('stopping makes the desk local again', await desk.page.evaluate(() => document.querySelector('.wposture').textContent === '● local' && document.querySelector('.wphone').hidden));
chk('the phone sees the desk go', await until(phone.page, () => document.getElementById('link').textContent === 'desk · looking…', null, 15000));
chk(`no page errors (desk: ${desk.errs.join(' ; ') || 'none'} · phone: ${phone.errs.join(' ; ') || 'none'})`, !desk.errs.length && !phone.errs.length);

await browser.close(); server.close();
console.log(`wuffle-pair-smoke${DEV ? ' (dev)' : ''}: ${pass} passed, ${fail} failed`);
process.exit(fail ? 1 : 0);
