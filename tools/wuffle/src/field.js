// wuffle FIELD — the geological compass (phone / lead-acid shell): device orientation →
// @gcu/bearing → a live Schmidt net + a measurement log. Moved verbatim out of index.html's
// inline script (2026-11-26) so the desk workbench can grow beside it; it still runs at import,
// against index.html's static DOM.
import { compass, Stereonet, conversions, curves } from '@gcu/bearing';
import { shell } from '@gcu/leadacid';
import { declination as wmmDeclination } from '@gcu/wmm';
import { loadKept, keep, settled } from './field-store.js';
import { parsePairing, openLink, trueNorthMatrix } from './link.js';
import { splitRecord } from './io.js';

const $ = id => document.getElementById(id);
let mode = 'plane';          // 'plane' | 'line'
let cur = null;              // last computed reading
let lastR = null;            // its device frame in true-north ENU (bearing's matrix, declination applied) — what a desk gets
let link = null;             // the pairing with a desk (link.js), when this page was opened from a desk's QR
let haveOrientation = false;
const log = [];
// a measurement's number, never reused (log.length + 1 repeated a number after a delete, and photos are keyed by it)
const nextI = () => log.reduce((m, e) => Math.max(m, e.i), 0) + 1;

// keep the screen lit in the field: the shell's keepAwake, else the browser's Screen Wake Lock — which
// the browser drops whenever the page is hidden, so it is asked for again on return (and on a tap, in
// case the first ask came too early)
let wakeLock = null;
async function keepAwake() {
  if (shell.present) { shell.keepAwake(true); return; }
  if (!navigator.wakeLock || wakeLock || document.hidden) return;
  try {
    wakeLock = await navigator.wakeLock.request('screen');
    wakeLock.addEventListener('release', () => { wakeLock = null; });
  } catch { /* refused (battery saver…) — the screen dims as it always did */ }
}
keepAwake();
if (!shell.present) document.addEventListener('pointerdown', keepAwake, { passive: true });

// the Schmidt net (equal-area is the structural-geology convention; the name
// puns on Wulff but orientation data belongs on an equal-area net)
const sn = new Stereonet({ projection: 'equal-area', size: 340, classPrefix: 'sn' });
const svg = sn.element();
$('netHost').appendChild(svg);
sn.render();

// data colours from the token layer (SVG presentation attributes can't resolve var())
const tok = (n) => getComputedStyle(document.documentElement).getPropertyValue(n).trim();
const OR = { stroke: tok('--au-action'), fill: tok('--au-action') };   // measured plane — the thing you did
const BL = { stroke: tok('--au-info'), fill: tok('--au-info') };       // measured line

// SMOOTHNESS: sn.render() re-projects the whole graticule + every measured item
// each call — fine when data changes (measure/clear), far too heavy at 60 Hz.
// The moving live-preview rides a SEPARATE overlay (one <path> + one dot) that
// we update per frame WITHOUT any sn.render(). The overlay survives render()
// (bearing updates specific elements, never wipes the SVG).
const NS = 'http://www.w3.org/2000/svg';
const livePath = document.createElementNS(NS, 'path');
livePath.setAttribute('fill', 'none'); livePath.setAttribute('stroke', tok('--au-text-soft'));
livePath.setAttribute('stroke-width', '2'); livePath.setAttribute('stroke-dasharray', '5 4');
const liveDot = document.createElementNS(NS, 'circle');
liveDot.setAttribute('fill', tok('--au-text-soft')); liveDot.setAttribute('r', '0');
svg.appendChild(livePath); svg.appendChild(liveDot);

// static layer: only redrawn when the measurement set changes
function drawStatic() {
  sn.clear();
  for (const m of log) {
    if (m.mode === 'plane') sn.plane(m.d1, m.d2, OR);
    else sn.line(m.d1, m.d2, BL);
  }
  sn.render();
  svg.appendChild(livePath); svg.appendChild(liveDot);   // keep overlay on top
}

// live preview: reuse bearing's exact projection so the ghost matches how a
// measured plane will land.
function liveTrace() {
  if (!cur) { livePath.setAttribute('d', ''); liveDot.setAttribute('r', '0'); return; }
  if (mode === 'plane') {
    const pole = conversions.planeToDcos(fmt(cur.d1), cur.d2);
    let d = '';
    for (const seg of sn._projectCurve(curves.greatCircle(pole, 180))) {
      if (seg.length > 1) d += 'M' + seg.map(p => p[0].toFixed(1) + ',' + p[1].toFixed(1)).join('L');
    }
    livePath.setAttribute('d', d); liveDot.setAttribute('r', '0');
  } else {
    const p = sn.projectLine(fmt(cur.d1), cur.d2);
    liveDot.setAttribute('cx', p.x); liveDot.setAttribute('cy', p.y); liveDot.setAttribute('r', '5');
    livePath.setAttribute('d', '');
  }
}
let raf = 0;
function requestLive() { if (!raf) raf = requestAnimationFrame(() => { raf = 0; liveTrace(); }); }

function fmt(n) { return (Math.round(n) % 360 + 360) % 360; }
function setMode(m) {
  mode = m;
  $('mPlane').classList.toggle('on', m === 'plane');
  $('mLine').classList.toggle('on', m === 'line');
  $('l1').textContent = m === 'plane' ? 'dip dir' : 'trend';
  $('l2').textContent = m === 'plane' ? 'dip' : 'plunge';
  requestLive();
}
$('mPlane').onclick = () => setMode('plane');
$('mLine').onclick = () => setMode('line');

// one reading → the live dial. Fed by the fused stream inside the shell, by the
// deviceorientation events otherwise (or if the stream can't open).
let source = 'event';           // 'fused' once shell.orientation delivers
let lastPublish = null;         // { name, bytes, signed } — the smoke verifies the .sig against bytes
let accuracy = null;            // Android compass accuracy: 3 high · 2 med · 1 low · 0 unreliable
function onOrient(e) {
  if (e.alpha == null) return;
  haveOrientation = true;
  if (source !== 'fused' && !browserCompass) { browserCompass = true; browserStatus(); }
  // the measure button held down: the dial — and a paired desk — keep the reading taken at the press, so
  // lifting the phone off the rock doesn't move it (digikom's needle lock)
  if (held) { sendFrame(held.R, held.mode); return; }
  const opt = { declination: decl == null ? 0 : decl };
  const [d1, d2] = mode === 'plane'
    ? compass.planeFromDeviceOrientation(e.alpha, e.beta, e.gamma, opt)
    : compass.lineFromDeviceOrientation(e.alpha, e.beta, e.gamma, opt);
  cur = { d1, d2 };
  lastR = trueNorthMatrix(compass.deviceOrientationMatrix(e.alpha, e.beta, e.gamma), opt.declination);
  sendFrame(lastR, mode);
  $('v1').innerHTML = fmt(d1) + '<small>°</small>';
  $('v2').innerHTML = Math.round(d2) + '<small>°</small>';
  $('lvl').style.width = Math.min(100, (d2 / 90) * 100) + '%';
  requestLive();
}
// absolute frame carries a compass-referenced alpha (Android); fall back.
let haveAbsolute = false;        // a north-referenced stream is flowing → plain events are ignored
let firstPlainAt = 0;            // when the first plain (maybe north-less) event came
let browserCompass = false;      // a browser orientation reading has arrived (outside the shell)
window.addEventListener('deviceorientationabsolute', (e) => {
  if (source === 'fused' || e.alpha == null) return;
  haveAbsolute = true;
  if (northless) { northless = false; browserStatus(); }
  onOrient(e);
});
window.addEventListener('deviceorientation', (e) => {
  // (this returned on haveOrientation, which the first plain event itself set: where plain events were
  // the only stream, the dial froze on its first reading)
  if (source === 'fused' || haveAbsolute || e.alpha == null) return;
  // iOS: alpha is relative to wherever the phone pointed at load, but webkitCompassHeading is the magnetic
  // heading (clockwise from north); the north-referenced alpha is its counterclockwise twin
  if (typeof e.webkitCompassHeading === 'number' && e.webkitCompassHeading >= 0) {
    if (northless) { northless = false; browserStatus(); }
    onOrient({ alpha: (360 - e.webkitCompassHeading) % 360, beta: e.beta, gamma: e.gamma });
    return;
  }
  // a plain event whose alpha isn't referenced to north: azimuths would be relative to wherever the phone
  // pointed when the page opened. Chrome sends these beside its absolute stream, and sometimes first, so
  // the verdict waits a second for an absolute one before saying so (once) and marking what it measures.
  if (e.absolute === false && !northless) {
    if (!firstPlainAt) firstPlainAt = performance.now();
    else if (performance.now() - firstPlainAt > 1000) {
      northless = true; browserStatus();
      msg("this browser's compass has no north — dips and plunges are good, azimuths are not; measurements are marked north = none", true);
    }
  }
  onOrient(e);
});

// iOS asks before it sends any orientation, and only from a tap
if (!shell.present && typeof DeviceOrientationEvent !== 'undefined' && typeof DeviceOrientationEvent.requestPermission === 'function') {
  const b = $('compassOn');
  b.hidden = false;
  b.onclick = async () => {
    try {
      const r = await DeviceOrientationEvent.requestPermission();
      if (r === 'granted') { b.hidden = true; msg('compass allowed · tilt the phone'); }
      else msg('compass not allowed — Settings › Safari › Motion & Orientation Access, then reload', true);
    } catch (e) { msg('compass: ' + (e.message || e), true); }
  };
}

// v2: inside the shell, read the FUSED rotation vector through the sensor
// plugin instead of the event — same math downstream, but we get the compass
// accuracy the event hides, so the field geologist knows when to figure-8.
const ACC_LABEL = ['unreliable', 'low', 'medium', 'high'];
function setAccuracy(acc) {
  accuracy = acc;
  const label = ACC_LABEL[acc] || 'no contact';
  $('brandsub').textContent = 'compass · fused · ' + label;
  if (acc <= 1) msg('compass ' + label + ' — wave the phone in a figure-8 to calibrate', true);
  else if (acc === 2) msg('compass medium — a figure-8 would sharpen it');
  else msg('compass calibrated · lay the phone on a surface to measure');
}
async function startFused() {
  if (!shell.present) return;
  try {
    const o = await shell.orientation({ rateHz: 30 });
    o.on((r) => { source = 'fused'; onOrient(r); });
    o.onAccuracy(setAccuracy);
    o.onClose(() => { source = 'event'; resumeNeeded.fused = true; if (!document.hidden) startFused(); });   // shell closed it (pause) → reopen now if visible, else on resume
  } catch (e) {
    source = 'event';
    msg('fused compass unavailable (' + (e.message || e) + ') — using device orientation events');
  }
}
startFused();
// outside the shell: the brand line says which compass and which north
function browserStatus() {
  if (shell.present) return;
  if (!browserCompass) { $('brandsub').textContent = 'stereonet · manual'; return; }
  $('brandsub').textContent = 'compass · browser · ' + (northless ? 'no north' : decl == null ? 'magnetic N' : 'true N');
  if (!northless) msg('compass on · lay the phone on a surface to measure');
}

// v3: position. Inside the shell, a gnss fix stream stamps every measurement
// with lat/lon (+ accuracy) — the first open asks for the location permission.
let lastFix = null;
// true north: the WMM declination at the fix (east positive; true = magnetic + decl).
// null until a fix arrives → readings stay magnetic and the label says so.
let decl = null;
let northless = false;             // the only orientation is a plain, non-absolute event: no north at all
let declAt = null;                 // the fix the declination was computed at (recomputed after ~0.1° of travel)
function updateDeclination(f) {
  declAt = f;
  decl = wmmDeclination(f.lat, f.lon, new Date(), (f.alt || 0) / 1000);
  // WMM2025 is valid to 2030.0; past it the declination is an extrapolation, and the strip says so
  $('north').textContent = 'true N · decl ' + (decl >= 0 ? '+' : '') + decl.toFixed(1) + '°' + (new Date() >= new Date('2030-01-01') ? ' · model past 2030' : '');
}
function onFix(f) {
  const first = !lastFix;
  lastFix = f;
  // (this compared the fix with itself — lastFix was already f — so the declination never moved on)
  if (!declAt || Math.abs(f.lat - declAt.lat) > 0.1 || Math.abs(f.lon - declAt.lon) > 0.1) { const had = decl != null; updateDeclination(f); if (!had) browserStatus(); }
  $('pos').textContent = '±' + (f.acc == null ? '?' : Math.round(f.acc)) + ' m';
  if (first) msg('position ' + f.lat.toFixed(5) + ', ' + f.lon.toFixed(5) + ' (±' + (f.acc == null ? '?' : Math.round(f.acc)) + ' m)');
}
// outside the shell: the browser's own location — on a phone only (a desktop's ?field is a check of the
// page, and a location prompt there would be noise). Asked once at start; the browser remembers.
let browserGeo = false;
function startBrowserLocation() {
  if (browserGeo || !navigator.geolocation || !matchMedia('(pointer: coarse)').matches) return;
  browserGeo = true;
  navigator.geolocation.watchPosition(
    (p) => onFix({ lat: p.coords.latitude, lon: p.coords.longitude, acc: p.coords.accuracy, alt: p.coords.altitude }),
    (err) => {
      if (err.code === 1) { $('pos').textContent = ''; msg('location denied — measurements will not carry a position, and stay magnetic', true); }
      else if (!lastFix) $('pos').textContent = 'no position yet';    // a timeout: the watch keeps trying
    },
    { enableHighAccuracy: true, maximumAge: 5000, timeout: 60000 });
}
async function startGnss() {
  if (!shell.present) { startBrowserLocation(); return; }
  try {
    const g = await shell.gnss.location({ minMs: 2000 });
    g.on('fix', onFix);
    g.onClose(() => { resumeNeeded.gnss = true; if (!document.hidden) startGnss(); });
  } catch (e) {
    lastFix = null;
    $('pos').textContent = e.permission && e.permission.canRequest === false ? '' : 'no position';
    if (e.permission) msg('location ' + (e.permission.canRequest ? 'denied — measurements will not carry a position' : 'not available in this build'));
  }
}
startGnss();

// an outcrop photo per station: the viewfinder is plain getUserMedia (works on
// the desktop with a webcam too); the JPEG attaches to the LAST measurement and
// publishes beside the csv. In the shell, the camera plugin's permission is
// asked for first so the system dialog isn't nested inside the viewfinder.
const photos = new Map();           // entry.i → Blob (jpeg)
let camStream = null;
async function openCamera() {
  if (!log.length) { msg('measure first — the photo attaches to the last measurement', true); return false; }
  if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) { msg('no camera API here', true); return false; }
  if (shell.present) {
    const p = await shell.camera.permission({ request: true });
    if (!p.granted) { msg(p.canRequest ? 'camera denied' : 'no camera in this build', true); return false; }
  }
  try {
    // a field photo wants pixels: ask for a large frame (ideal, not exact — the
    // camera gives what it has; the desktop webcam gives 640×480 and that's fine)
    camStream = await navigator.mediaDevices.getUserMedia({ video: { facingMode: 'environment', width: { ideal: 2560 }, height: { ideal: 1920 } }, audio: false });
  } catch (e) { msg('camera: ' + (e.message || e), true); return false; }
  $('camv').srcObject = camStream;
  $('cam').hidden = false;
  return true;
}
function closeCamera() {
  if (camStream) { for (const t of camStream.getTracks()) t.stop(); camStream = null; }
  $('camv').srcObject = null;
  $('cam').hidden = true;
}
let lastShot = null;                // { width, height, size } of the last capture (for the smokes)
// a frame that has actually been painted: the first frames after the track
// starts are black on real sensors — wait for a few presented frames
function videoFrames(v, n = 3) {
  return new Promise((resolve) => {
    if (!('requestVideoFrameCallback' in v)) { setTimeout(resolve, 400); return; }
    let k = 0;
    const tick = () => { if (++k >= n) resolve(); else v.requestVideoFrameCallback(tick); };
    v.requestVideoFrameCallback(tick);
  });
}
async function snapPhoto() {
  const v = $('camv');
  for (let i = 0; i < 50 && !v.videoWidth; i++) await new Promise((r) => setTimeout(r, 100));
  if (!v.videoWidth) return null;
  await videoFrames(v);
  return new Promise((resolve) => {
    const c = document.createElement('canvas');
    c.width = v.videoWidth; c.height = v.videoHeight;
    c.getContext('2d').drawImage(v, 0, 0);
    c.toBlob((blob) => {
      if (!blob) { resolve(null); return; }
      const m = log[log.length - 1];
      m.photo = 'wuffle-' + String(m.i).padStart(3, '0') + '-' + m.ts.replace(/[:.]/g, '').slice(0, 17) + '.jpg';
      photos.set(m.i, blob);
      keep(log, photos);
      lastShot = { width: c.width, height: c.height, size: blob.size };
      renderLog();
      msg('photo attached to #' + m.i + ' (' + Math.round(blob.size / 1024) + ' KB)');
      resolve(blob);
    }, 'image/jpeg', 0.9);
  });
}
$('photo').onclick = () => openCamera();
$('camx').onclick = () => closeCamera();
$('snap').onclick = async () => { await snapPhoto(); closeCamera(); };

// the shell closes push streams on pause (and says so); reopen on resume
const resumeNeeded = { fused: false, gnss: false };
document.addEventListener('visibilitychange', () => {
  if (document.hidden) return;
  keepAwake();
  if (resumeNeeded.fused || source !== 'fused') { resumeNeeded.fused = false; startFused(); }
  if (resumeNeeded.gnss) { resumeNeeded.gnss = false; startGnss(); }
});

// intake (share's inbound twin): a CSV shared or opened into wuffle — a
// published log, or anything with the same columns — reloads into the log.
function loadCsv(text, name) {
  const lines = text.split(/\r?\n/).filter((l) => l.trim());
  if (!lines.length) throw new Error('empty');
  const head = splitRecord(lines[0].toLowerCase(), ',');   // quoted fields kept whole (a "wet, mossy" note)
  const col = (k) => head.findIndex((h) => h.trim() === k);
  const iType = col('type'), iD1 = col('dip_dir_or_trend'), iD2 = col('dip_or_plunge'), iS = col('strike'), iTs = col('timestamp');
  const iLat = col('lat'), iLon = col('lon'), iAcc = col('acc_m');
  if (iType < 0 || iD1 < 0 || iD2 < 0) throw new Error('not a wuffle log (needs type, dip_dir_or_trend, dip_or_plunge)');
  let n = 0;
  for (const line of lines.slice(1)) {
    const f = splitRecord(line, ',');
    const m = f[iType].trim() === 'line' ? 'line' : 'plane';
    const d1 = +f[iD1], d2 = +f[iD2];
    if (!Number.isFinite(d1) || !Number.isFinite(d2)) continue;
    const s = iS >= 0 && f[iS] !== undefined && f[iS].trim() !== '' ? +f[iS] : (m === 'plane' ? (fmt(d1) + 270) % 360 : null);
    const e = { i: nextI(), mode: m, d1: fmt(d1), d2: Math.round(d2), strike: s, ts: (iTs >= 0 && f[iTs]) || new Date().toISOString() };
    if (iLat >= 0 && iLon >= 0 && f[iLat] !== '' && Number.isFinite(+f[iLat])) { e.lat = +f[iLat]; e.lon = +f[iLon]; e.acc = iAcc >= 0 && f[iAcc] !== '' ? +f[iAcc] : null; }
    // what north the reading was referred to travels with it: dropped, a true-north row republished as
    // "magnetic" with no declination (a log without the column keeps the old default, magnetic)
    const iN = col('north'), iDe = col('declination_deg'), iPh = col('photo');
    if (iN >= 0 && f[iN] && f[iN].trim()) e.north = f[iN].trim();
    if (iDe >= 0 && f[iDe] !== undefined && f[iDe].trim() !== '' && Number.isFinite(+f[iDe])) e.decl = +f[iDe];
    if (iPh >= 0 && f[iPh] && f[iPh].trim()) e.photo = f[iPh].trim();   // the name only: the picture itself stayed in Pictures
    log.push(e);
    n++;
  }
  renderLog(); updateCount(); drawStatic(); keep(log, photos);
  msg('loaded ' + n + ' measurement' + (n === 1 ? '' : 's') + ' from ' + name);
}
async function startIntake() {
  if (!shell.present) return;
  try {
    // the shim reopens this stream itself when the shell pauses (SPEC §4.5) —
    // a shared file is never lost to the pause that delivers it
    await shell.intake(async (item) => {
      try {
        if (item.kind === 'file') loadCsv(new TextDecoder().decode(await item.source.arrayBuffer()), item.name);
        else if (item.kind === 'text') loadCsv(item.text, 'shared text');
        else if (item.kind === 'error') msg(item.error + ' (' + item.name + ')', true);
      } catch (e) { msg('could not load ' + (item.name || 'the shared item') + ': ' + (e.message || e), true); }
    });
  } catch { /* no intake plugin in this build */ }
}
startIntake();

function updateCount() {
  $('count').textContent = log.length + ' measurement' + (log.length === 1 ? '' : 's');
}
// rebuild the log list from the array (newest first); each row deletes on tap-×
function renderLog() {
  const list = $('list'); list.innerHTML = '';
  for (let k = log.length - 1; k >= 0; k--) {
    const m = log[k];
    const li = document.createElement('li');
    const label = m.mode === 'plane'
      ? `<b>${String(m.d1).padStart(3, '0')}/${String(m.d2).padStart(2, '0')}</b><span>plane · strike ${String(m.strike).padStart(3, '0')}</span>`
      : `<b>${String(m.d1).padStart(3, '0')}→${String(m.d2).padStart(2, '0')}</b><span>line</span>`;
    li.innerHTML = label + (m.photo ? '<span class="pic" title="' + m.photo + '">📷</span>' : '') + '<button class="del" aria-label="delete measurement">×</button>';
    li.querySelector('.del').onclick = () => {
      log.splice(k, 1); renderLog(); updateCount(); drawStatic(); keep(log, photos);
      if (navigator.vibrate) navigator.vibrate(10);
    };
    list.appendChild(li);
  }
}

function record(d1, d2, m, src = 'live') {
  const e = { i: nextI(), mode: m, d1: fmt(d1), d2: Math.round(d2),
    strike: m === 'plane' ? (fmt(d1) + 270) % 360 : null, ts: new Date().toISOString() };
  if (lastFix) { e.lat = +lastFix.lat.toFixed(6); e.lon = +lastFix.lon.toFixed(6); e.acc = lastFix.acc == null ? null : Math.round(lastFix.acc); }
  // what north this reading is referred to — a manual entry is whatever the user typed
  e.north = src === 'manual' ? 'as-typed' : northless && source !== 'fused' ? 'none' : (decl == null ? 'magnetic' : 'true');
  if (decl != null && src !== 'manual') e.decl = +decl.toFixed(2);
  log.push(e);
  renderLog(); updateCount(); drawStatic(); keep(log, photos);
  // paired: a reading the compass took goes to the desk as well (it stays in this log too — the phone's
  // own record, with its position, which the desk's row doesn't carry)
  const sent = src === 'live' && link && link.sendRec(e);
  return { e, sent };
}

// MEASURE. Press: the reading is held (the dial stops). Release: that held reading is recorded — not the one
// the phone shows after it has left the rock. A click with no press first (the keyboard) takes the live one.
let held = null, recordedByRelease = false;
function takeMeasurement(r) {
  if (!r) { msg('no orientation yet — tilt the phone (or type a measurement)', true); return; }
  const { sent } = record(r.cur.d1, r.cur.d2, r.mode);
  if (navigator.vibrate) navigator.vibrate(15);
  msg('measured ' + (r.mode === 'plane' ? fmt(r.cur.d1) + '/' + Math.round(r.cur.d2) : fmt(r.cur.d1) + '→' + Math.round(r.cur.d2)) + (sent ? ' · sent to the desk' : ''));
}
const unhold = () => { held = null; $('measure').classList.remove('held'); requestLive(); };
$('measure').addEventListener('pointerdown', () => {
  if (!cur) return;
  held = { cur: { ...cur }, mode, R: lastR };
  $('measure').classList.add('held');
});
$('measure').addEventListener('pointerup', () => {
  if (!held) return;
  const h = held; unhold(); recordedByRelease = true; takeMeasurement(h);
});
$('measure').addEventListener('pointercancel', unhold);
$('measure').addEventListener('pointerleave', (e) => { if (e.pointerType === 'mouse') unhold(); });   // a mouse dragged off: no measurement
$('measure').onclick = () => {
  if (recordedByRelease) { recordedByRelease = false; return; }    // the release already took it
  takeMeasurement(cur && { cur: { ...cur }, mode });
};

// manual entry (desktop analysis, or correcting a reading): "045/30" → plane,
// "310→70" or "310-70 line" → line. The tool is useful without a phone tilt.
function addManual(text) {
  const t = (text || '').trim();
  const mm = t.match(/^(\d{1,3})\s*[/→>-]\s*(\d{1,3})\s*(line|l)?$/i);
  if (!mm) { msg('type e.g. 045/30 (plane) or 310→70 line', true); return false; }
  const d1 = +mm[1], d2 = +mm[2];
  if (d2 > 90) { msg('dip/plunge must be 0–90', true); return false; }
  const kind = (mm[3] || (/[→>]/.test(t) ? 'line' : mode === 'line' ? 'line' : 'plane')).toLowerCase().startsWith('l') ? 'line' : 'plane';
  record(d1, d2, kind, 'manual');   // typed by the user — referred to whatever north they used
  msg('added ' + String(fmt(d1)).padStart(3, '0') + (kind === 'plane' ? '/' : '→') + d2);
  return true;
}
$('add').onclick = () => { if (addManual($('manual').value)) $('manual').value = ''; };
$('manual').addEventListener('keydown', (e) => { if (e.key === 'Enter' && addManual($('manual').value)) $('manual').value = ''; });

// clear asks for a second tap: it empties the log on this phone too, and there is no undo
let clearArmed = 0;
$('clear').onclick = () => {
  if (!log.length) { msg('the log is already empty'); return; }
  if (Date.now() - clearArmed > 3000) { clearArmed = Date.now(); msg('tap clear again to delete all ' + log.length + ' measurement' + (log.length === 1 ? '' : 's') + ' — publish first to keep them', true); return; }
  clearArmed = 0; log.length = 0; photos.clear(); renderLog(); updateCount(); msg('log cleared'); drawStatic(); keep(log, photos);
};

$('publish').onclick = async () => {
  if (!log.length) { msg('nothing to publish', true); return; }
  const rows = ['type,dip_dir_or_trend,dip_or_plunge,strike,timestamp,lat,lon,acc_m,north,declination_deg,photo'];
  for (const m of log) rows.push(`${m.mode},${m.d1},${m.d2},${m.strike ?? ''},${m.ts},${m.lat ?? ''},${m.lon ?? ''},${m.acc ?? ''},${m.north || 'magnetic'},${m.decl ?? ''},${m.photo || ''}`);
  const csv = 'data:text/csv;charset=utf-8,' + encodeURIComponent(rows.join('\n') + '\n');
  const bytes = new TextEncoder().encode(rows.join('\n') + '\n');
  if (shell.present) {
    try {
      await shell.publish('wuffle-log.csv', bytes, { collection: 'Downloads', mime: 'text/csv' });
      // provenance by construction: sign the published bytes with the phone's
      // hardware key (attest plugin) and publish the signature beside the log.
      // An instrument built without the attest plugin simply publishes unsigned.
      let signed = null;
      try {
        const a = await shell.attest.sign(bytes);
        signed = { file: 'wuffle-log.csv', alg: a.alg, sig: a.sig, pub: a.pub, hash: a.hash, security: a.security, signedAt: new Date().toISOString() };
        await shell.publish('wuffle-log.csv.sig', new TextEncoder().encode(JSON.stringify(signed, null, 1)),
          { collection: 'Downloads', mime: 'application/json' });
      } catch (e) { /* no attest in this build, or the keystore refused — the log is still published */ }
      // the station photos go to Pictures beside the log
      let nPhotos = 0;
      for (const m of log) {
        const blob = m.photo && photos.get(m.i);
        if (!blob) continue;
        try { await shell.publish(m.photo, new Uint8Array(await blob.arrayBuffer()), { collection: 'Pictures', mime: 'image/jpeg' }); nPhotos++; }
        catch (e) { /* the log is still published */ }
      }
      lastPublish = { name: 'wuffle-log.csv', bytes, signed, photos: nPhotos };
      msg('published ' + log.length + ' → Downloads/wuffle-log.csv' + (signed ? ' + .sig (' + signed.security + ')' : ' (unsigned)') + (nPhotos ? ' + ' + nPhotos + ' photo' + (nPhotos === 1 ? '' : 's') + ' → Pictures' : ''));
    } catch (e) { msg('publish failed: ' + e, true); }
  } else {
    // desktop: a plain download (two homes, one file)
    const a = document.createElement('a'); a.href = csv; a.download = 'wuffle-log.csv'; a.click();
    for (const m of log) {                       // desktop: each photo downloads beside the csv
      const blob = m.photo && photos.get(m.i); if (!blob) continue;
      const u = URL.createObjectURL(blob); const b = document.createElement('a'); b.href = u; b.download = m.photo; b.click();
      setTimeout(() => URL.revokeObjectURL(u), 10000);
    }
    msg('downloaded wuffle-log.csv (' + log.length + ' measurements)');
  }
};

function msg(t, warn) { const m = $('msg'); m.textContent = t; m.className = warn ? 'warn' : ''; }

// ── PAIRED WITH A DESK (link.js). The desk's QR opens this page at #pair=…; the fragment never reaches a
// server, and it is taken off the address bar at once (kept for this tab only, so a reload re-pairs).
// Nothing connects without it.
const northNow = () => (northless && source !== 'fused' ? 'none' : decl == null ? 'magnetic' : 'true');
let lastSent = 0;
function sendFrame(R, m) {
  if (!link || !link.connected || !R) return;
  const t = performance.now(); if (t - lastSent < 50) return;           // ~20 Hz is plenty for a hand
  lastSent = t;
  link.sendOri(R, { mode: m, north: northNow(), acc: accuracy == null ? null : accuracy });
}
const DOES = { cursor: 'your reading is the cursor on its net', rotate: 'tilting the phone turns its net' };
const does = () => (link.mode === 'rotate' ? (link.anchor === 'absolute' ? 'tilting the phone turns its net — flat, screen up, top north is the net unturned' : 'tilting the phone turns its net, from where it is') : DOES[link.mode]);
function linkChip() {
  const c = $('link'); if (!link) { c.hidden = true; $('linkmenu').hidden = true; return; }
  c.hidden = false;
  c.textContent = link.connected ? `desk · ${link.mode}` : 'desk · looking…';
  c.classList.toggle('on', link.connected);
  c.title = link.connected ? `paired with a desk: ${does()}. Tap for the choices.` : 'waiting for the desk that showed the QR code. Tap for the choices.';
  // the panel the chip opens: the desk's own choices, from here
  for (const btn of $('linkmenu').querySelectorAll('button')) {
    const d = btn.dataset.do;
    btn.classList.toggle('on', d === link.mode || d === link.anchor);
    btn.disabled = d !== 'unpair' && (!link.connected
      || (d === 'recentre' && (link.mode !== 'rotate' || link.anchor !== 'relative'))
      || (d === 'reset' && link.mode === 'rotate' && link.anchor === 'absolute'));
  }
  $('linkmenu').querySelector('.linkrow').hidden = link.mode !== 'rotate';
}
async function startLink() {
  let p = parsePairing(location.hash);
  if (p) {
    try { sessionStorage.setItem('wuffle.pair', location.hash); } catch { /* private mode: no re-pair on reload */ }
    history.replaceState(null, '', location.pathname + location.search);
  } else { try { p = parsePairing(sessionStorage.getItem('wuffle.pair')); } catch { p = null; } }
  if (!p) return;
  $('link').hidden = false; $('link').textContent = 'desk · connecting…';
  try {
    link = await openLink(p, { role: 'phone',
      onPeer: () => { linkChip(); msg(`paired with the desk — ${does()}; measure sends the reading there too`); },
      onLeave: () => { linkChip(); msg('the desk closed the pairing (or went to sleep) — this page waits for it', true); },
      onMode: () => { linkChip(); if (link.connected) msg(`desk: ${does()}`); } });
    linkChip();
    if (!browserCompass && !shell.present) msg('paired page open — enable or wait for the compass; the desk sees the reading as soon as there is one');
  } catch (e) { $('link').textContent = 'desk · ' + (e.message || e); }
}
$('link').onclick = () => { if (link) { linkChip(); $('linkmenu').hidden = !$('linkmenu').hidden; } };
$('linkmenu').onclick = (e) => {
  const d = e.target.closest('button')?.dataset.do; if (!d || !link) return;
  if (d === 'unpair') {
    link.close(); link = null; $('linkmenu').hidden = true;
    try { sessionStorage.removeItem('wuffle.pair'); } catch { /* fine */ }
    linkChip(); msg('unpaired from the desk'); return;
  }
  if (d === 'cursor' || d === 'rotate') { link.setMode(d); msg(`desk: ${does()}`); }
  else if (d === 'absolute' || d === 'relative') { link.setMode(link.mode, d); msg(`desk: ${does()}`); }
  else if (link.command(d)) msg(d === 'recentre' ? 'the desk’s net holds here — turn the phone from this pose' : 'the desk’s net is back north-up');
  linkChip(); $('linkmenu').hidden = true;
};
startLink();
// a pairing link opened in a tab that already shows the compass changes only the fragment: no reload
addEventListener('hashchange', () => {
  if (!parsePairing(location.hash)) return;
  if (link) { link.close(); link = null; }
  startLink();
});

setMode('plane');
$('brandsub').textContent = shell.present ? 'compass · magnetic N' : 'stereonet · manual';
if (shell.present) msg('lead-acid ready · lay the phone on a surface to measure');
else if (!browserCompass) msg(!$('compassOn').hidden ? 'tap “enable compass” for the live compass, or type a measurement above'
  : matchMedia('(pointer: coarse)').matches ? 'waiting for the compass — tilt the phone, or type a measurement above'
  : 'desktop · type measurements above; on a phone the compass is live');
else browserStatus();

// programmatic hook — the smoke test and headless use plot through this;
// `shell` is exposed so the bench smoke can exercise the mocked native layer.
window.__wuffle = {
  plot: (d1, d2, m) => record(d1, d2, m), log, count: () => log.length, shell,
  get source() { return source; }, get accuracy() { return accuracy; }, get reading() { return cur; },
  get lastPublish() { return lastPublish; }, get fix() { return lastFix; },
  photos, openCamera, snapPhoto, closeCamera, get lastShot() { return lastShot; }, kept: settled,
  get link() { return link; }, get held() { return held; }, get frame() { return lastR; },
};

// the log kept on this phone from the last visit (field-store.js): back before anything new is measured
loadKept().then((k) => {
  if (!k || !k.log || !k.log.length || log.length) return;
  for (const e of k.log) log.push(e);
  for (const [i, blob] of k.photos || []) photos.set(i, blob);
  renderLog(); updateCount(); drawStatic();
  msg('kept from last time: ' + log.length + ' measurement' + (log.length === 1 ? '' : 's') + ' not yet cleared — publish to send them');
});
