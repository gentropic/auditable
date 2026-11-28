// wuffle desk — PAIR A PHONE (link.js has the wire). Tools → Pair a phone… shows a QR code; the phone that
// scans it opens wuffle's compass, already paired. Its orientation then drives the desk, the way the desk
// chooses (the chip in the top bar):
//   cursor  the phone's plane — or line, as its plane/line toggle says — is a live mark on the active net;
//           the phone's measure button records it here, through the console's own `add` (so it is shown as
//           typed, undoable, and replayable), into "phone planes" / "phone lines"
//   rotate  tilting the phone turns the active net. ANCHORED (the default): the phone flat, screen up, its top
//           north IS the unrotated net — the screen is the net seen from above. Or FROM WHERE IT IS: the net
//           turns as the phone has since the hold began (re-centre takes a new hold)
// Nothing networks until a pairing starts; the posture badge says so while one is open.

import { Dialog } from '../../../ext/dialog/index.js';
import { Menu } from '../../../ext/menu/index.js';
import { toSVG as qrSVG } from '../../../ext/qr/index.js';
import { mat3 } from '../../../ext/bearing/index.js';
import { formatPlane, formatLine } from '../../../ext/stereonet/index.js';
import * as bearing from '../../../ext/bearing/index.js';
import { STRATEGIES, STRATEGY_LABEL, newPairing, pairingUrl, checkRelays, openLink, attitudeVectors, recCommand } from './link.js';
import { circlePoints } from './measure.js';

const NS = 'http://www.w3.org/2000/svg';
const PREF = 'wuffle.pair';                    // localStorage: { strategy, relays } — this browser's choice
const DEPLOYED = 'https://gentropic.org/wuffle/';
const loadPref = () => { try { const o = JSON.parse(localStorage.getItem(PREF) || 'null'); return o && STRATEGIES.includes(o.strategy) ? o : { strategy: 'relay', relays: null }; } catch { return { strategy: 'relay', relays: null }; } };
const savePref = (o) => { try { localStorage.setItem(PREF, JSON.stringify(o)); } catch { /* not kept: fine */ } };
const ANCHOR = 'wuffle.pair.anchor';          // localStorage: 'absolute' (default) | 'relative'
const loadAnchor = () => { try { return localStorage.getItem(ANCHOR) === 'relative' ? 'relative' : 'absolute'; } catch { return 'absolute'; } };
const ANCHOR_SAYS = { absolute: 'flat, screen up, top north is the net unturned', relative: 'the net turns from where it is' };

/** the page the phone opens: this one when it is served over https (or locally, for development), else the
 *  deployed wuffle — a desk opened from a file, or a saved page, can't be reached by a phone */
export function phonePage(loc = location) {
  const here = loc.origin + loc.pathname;
  return loc.protocol === 'https:' || /^(localhost|127\.|\[::1\])/.test(loc.hostname) ? here : DEPLOYED;
}

export function createPhone({ project: p, layout, consoleView, bar, onStatus = () => {} }) {
  let link = null, pairing = null, mode = 'cursor', anchor = loadAnchor(), ori = null, dialog = null, dialogStatus = null;
  let hold = null;                              // rotate: { id, R0, M0 } — the phone and the net when the hold began
  let writing = false;                          // the net turned by US (so a turn from elsewhere can drop the hold)
  const hooked = new WeakSet();
  const status = (s) => onStatus(s);

  // ── the chip (top bar) and the posture badge
  const chip = document.createElement('button'); chip.type = 'button'; chip.className = 'wphone'; chip.hidden = true;
  const posture = bar.querySelector('.wposture');
  const postureTitle = posture?.title || '';
  bar.insertBefore(chip, posture || null);
  chip.onclick = (e) => chipMenu(e);
  function paint() {
    chip.hidden = !link;
    if (!link) {
      if (posture) { posture.textContent = '● local'; posture.title = postureTitle; posture.classList.remove('paired'); }
      return;
    }
    const on = link.connected;
    chip.textContent = on ? `phone · ${mode}` : 'phone · waiting…';
    chip.classList.toggle('on', on);
    chip.title = on ? (mode === 'cursor' ? 'the phone’s reading is the cursor on the active net; its measure button records here' : `the phone turns the active net (${ANCHOR_SAYS[anchor]})`) + ' — click for options'
      : 'waiting for a phone to open the pairing link — click for the QR code again, or to stop';
    if (posture) {
      posture.textContent = '● paired'; posture.classList.add('paired');
      posture.title = `A phone pairing is open (${STRATEGY_LABEL[pairing.strategy]}${pairing.relays ? ': ' + pairing.relays.join(', ') : ''}). `
        + 'The relays only introduce the two devices — their offers are encrypted with the pairing’s secret — and the readings then go phone → desk directly (WebRTC, found through public STUN servers). '
        + 'Nothing else is sent; stop the pairing and this page is local again.';
    }
  }

  // ── the cursor: the phone's plane (great circle + pole) or line (a point), on the active net
  const activeView = () => { const v = layout.views.get(p.activeDiagram); return v && v.net ? v : null; };
  function pathOf(view, pts) {
    let d = '', prev = null;
    for (const v of pts) {
      const q = view.net.project(v);
      if (q.upper) { prev = null; continue; }
      const jump = prev && Math.hypot(q.x - prev.x, q.y - prev.y) > view.net.size * 0.4;
      d += `${!prev || jump ? 'M' : 'L'}${q.x.toFixed(1)},${q.y.toFixed(1)}`; prev = q;
    }
    return d;
  }
  function drawCursor(view) {
    const svg = view.stage.querySelector('svg'); if (!svg) return;
    svg.querySelector('.wphone-g')?.remove();
    if (!link || !link.connected || mode !== 'cursor' || !ori || view !== activeView()) return;
    const g = document.createElementNS(NS, 'g'); g.setAttribute('class', 'wphone-g');
    const { pole, line } = attitudeVectors(ori.R);
    const dot = (v, cls, r) => { const q = view.net.project(v); if (q.upper) return; const c = document.createElementNS(NS, 'circle'); c.setAttribute('class', cls); c.setAttribute('cx', q.x.toFixed(1)); c.setAttribute('cy', q.y.toFixed(1)); c.setAttribute('r', r); g.append(c); };
    if (ori.mode === 'plane') {
      const e = document.createElementNS(NS, 'path'); e.setAttribute('class', 'wphone-gc'); e.setAttribute('d', pathOf(view, circlePoints(pole, 90))); g.append(e);
      dot(pole, 'wphone-pole', 3);
    } else dot(line, 'wphone-line', 5);
    svg.append(g);
  }
  let raf = 0;
  function onFrame() {
    raf = 0;
    const v = activeView(); if (!v) return;
    if (!hooked.has(v)) { hooked.add(v); v.drawn.add((x) => drawCursor(x)); }
    if (mode === 'rotate') turn(v); else drawCursor(v);
    if (mode === 'cursor' && ori) {
      const { pole, line } = attitudeVectors(ori.R);
      status(`phone · ${ori.mode === 'plane' ? 'plane ' + formatPlane(bearing.conversions.dcosToPlane(pole)) : 'line ' + formatLine(bearing.conversions.dcosToLine(line))}`
        + `${ori.north === 'true' ? '' : ori.north === 'magnetic' ? ' (magnetic north)' : ' (no north)'}${ori.acc != null && ori.acc <= 1 ? ' · compass needs a figure-8' : ''}`);
    }
  }
  const later = () => { if (!raf) raf = requestAnimationFrame(onFrame); };
  // after every net redraw (a project change, a tab switch) the cursor is drawn again by its hook
  p.on((e) => {
    if (e.type === 'active-changed') { hold = null; for (const v of layout.views.values()) if (v.net) drawCursor(v); later(); }
    // the net turned by something else (a drag, R, the arrows, undo): the next phone frame holds it from there
    if (e.type === 'diagram-changed' && hold && e.id === hold.id && !writing) hold = null;
  });

  // ── rotate. Anchored: M = R — the phone's frame IS the net's (flat, screen up, top north = unturned).
  // From where it is: M = R · R0ᵀ · M0 — the net turns as the phone has turned since the hold began.
  function turn(view) {
    if (!ori) return;
    const g = p.diagram(view.id); if (!g || g.kind !== 'net') return;
    if (anchor === 'absolute') { writing = true; try { p.setDiagramProps(view.id, { matrix: [...ori.R], rotation: null }); } finally { writing = false; } return; }
    if (!hold || hold.id !== view.id) hold = { id: view.id, R0: ori.R, M0: g.props.matrix ? [...g.props.matrix] : mat3.identity() };
    const M = mat3.orthonormalize(mat3.multiply(mat3.multiply(ori.R, mat3.transpose(hold.R0)), hold.M0));
    writing = true; try { p.setDiagramProps(view.id, { matrix: M, rotation: null }); } finally { writing = false; }
  }

  // ── the pairing
  async function start() {
    stop(false);
    const pref = loadPref();
    pairing = newPairing({ strategy: pref.strategy, relays: pref.strategy === 'relay' ? pref.relays : null });
    paint(); chip.hidden = false; chip.textContent = 'phone · connecting…';
    try {
      const mine = pairing;
      const l = await openLink(pairing, { role: 'desk', mode, anchor,
        onPeer: () => { ori = null; hold = null; paint(); tell('a phone is paired'); status(`phone paired — ${mode === 'cursor' ? 'its reading is the cursor; its measure button records here' : 'it turns the active net'}`); setTimeout(() => { if (link && link.connected) dialog?.close(true); }, 900); },
        onLeave: () => { ori = null; hold = null; paint(); later(); tell('the phone left — waiting for it to come back'); status('the phone left the pairing (asleep, or closed) — it can come back on the same link'); },
        onOri: (o) => { ori = o; later(); },
        onRec: (r) => record(r),
        // the phone asks: a mode (this answers with its own, so both agree), re-centre, reset
        onMode: (m, a) => { if (m !== mode || a !== anchor) setMode(m, a); else link?.setMode(mode, anchor); },
        onCmd: (c) => { if (c === 'recentre') recentre(); else if (c === 'reset') resetNet(); } });
      if (pairing !== mine) { l.close(); return; }      // stopped (or restarted) while connecting
      link = l; paint();
    } catch (e) { const m = `couldn't open the pairing: ${e.message || e}`; tell(m); status(m); pairing = null; paint(); }
  }
  function stop(say = true) {
    if (link) link.close();
    const had = !!link; link = null; pairing = null; ori = null; hold = null; paint();
    for (const v of layout.views.values()) if (v.net) drawCursor(v);
    if (say && had) status('pairing stopped — this page is local again');
  }
  async function record(r) {
    const line = recCommand(r);
    const out = await consoleView.run(line);
    status(out.ok ? `phone → ${(out.text || '').split('\n')[0]}` : `the phone’s measurement didn’t go in: ${out.text}`);
  }
  function setMode(m, a = anchor) {
    if (m !== 'cursor' && m !== 'rotate') return;
    mode = m; hold = null;
    if (a === 'absolute' || a === 'relative') { anchor = a; try { localStorage.setItem(ANCHOR, a); } catch { /* not kept */ } }
    if (link) link.setMode(m, anchor);
    paint(); later();
    for (const v of layout.views.values()) if (v.net) drawCursor(v);
    status(m === 'cursor' ? 'phone: the cursor — its measure button records here' : anchor === 'absolute' ? 'phone: turns the active net — flat, screen up, top north is the net unturned' : 'phone: turns the active net from where it is (re-centre from the chip when your arm tires)');
  }
  const tell = (s) => { if (dialogStatus) dialogStatus.textContent = s; };
  function recentre() { if (anchor !== 'relative') return; hold = null; later(); status('re-centred: the net holds here, the phone starts again from its pose now'); }
  function resetNet() { if (!p.activeDiagram) return; p.setDiagramProps(p.activeDiagram, { matrix: null, rotation: null }); hold = null; status('the net is back north-up'); }

  // ── the dialog: the QR code, the link, how to signal
  async function show() {
    if (!link && !pairing) await start();
    if (!pairing) return;
    const url = () => pairingUrl(phonePage(), pairing);
    dialog = new Dialog({ title: 'Pair a phone', width: 420, render: (body, ctx) => {
      body.classList.add('wphone-dlg');
      const qr = document.createElement('div'); qr.className = 'wphone-qr';
      const a = document.createElement('a'); a.className = 'wphone-url'; a.target = '_blank'; a.rel = 'noopener';
      const st = document.createElement('div'); st.className = 'wphone-st';
      dialogStatus = st;
      const fill = () => {
        qr.innerHTML = qrSVG(url(), { scale: 5, margin: 3 });
        a.href = url(); a.textContent = url();
        st.textContent = link && link.connected ? 'a phone is paired' : 'waiting for a phone — scan the code, or open the link on it';
      };
      const how = document.createElement('p'); how.className = 'wphone-how';
      how.textContent = 'Scan with the phone’s camera: wuffle’s compass opens, paired with this desk. Its orientation then drives this desk — the cursor by default, or turning the net (the chip in the top bar). Same Wi-Fi is the surest; most mobile networks work too.';
      // how to signal — ours by default; the public ones need nothing set up but are run by strangers
      const sel = document.createElement('select'); sel.className = 'wphone-sel';
      for (const s of STRATEGIES) { const o = document.createElement('option'); o.value = s; o.textContent = STRATEGY_LABEL[s]; sel.append(o); }
      const pref = loadPref(); sel.value = pref.strategy;
      const relays = document.createElement('input'); relays.className = 'wphone-relays'; relays.placeholder = 'your own ws-relay: wss://… (blank: thurn + taxis)';
      relays.value = (pref.relays || []).join(' '); relays.hidden = sel.value !== 'relay';
      const err = document.createElement('div'); err.className = 'wphone-err';
      const apply = async () => {
        err.textContent = '';
        let rl = null;
        if (sel.value === 'relay' && relays.value.trim()) { try { rl = checkRelays(relays.value.split(/[\s,]+/)); } catch (e) { err.textContent = e.message; return; } }
        savePref({ strategy: sel.value, relays: rl });
        relays.hidden = sel.value !== 'relay';
        await start(); fill();
      };
      sel.onchange = apply; relays.onchange = apply;
      const det = document.createElement('details'); det.className = 'wphone-adv';
      const sum = document.createElement('summary'); sum.textContent = 'how the two find each other';
      const note = document.createElement('p');
      note.textContent = 'A relay only introduces the two devices; the pairing’s secret encrypts what it passes on, and the readings then go phone → desk directly. thurn and taxis are gentropic’s own relays. A change here makes a new code.';
      det.append(sum, sel, relays, err, note);
      const btns = document.createElement('div'); btns.className = 'wphone-btns';
      const stopB = document.createElement('button'); stopB.type = 'button'; stopB.textContent = 'Stop pairing'; stopB.onclick = () => { stop(); ctx.close(false); };
      const okB = document.createElement('button'); okB.type = 'button'; okB.className = 'primary'; okB.textContent = 'Done'; okB.onclick = () => ctx.close(true);
      btns.append(stopB, okB);
      body.append(how, qr, a, st, det, btns);
      fill();
    } });
    await dialog.show();
    dialog = null; dialogStatus = null;
  }

  async function chipMenu(e) {
    const r = chip.getBoundingClientRect();
    const a = await Menu.show([
      { label: 'The cursor', action: 'cursor', checked: mode === 'cursor', group: 'pm', title: 'the phone’s reading is a mark on the active net; its measure button records here' },
      { label: 'Turn the net', action: 'rotate', checked: mode === 'rotate', group: 'pm', title: 'tilting the phone turns the active net' },
      '---',
      { label: 'Turning, anchored: flat, screen up, top north', action: 'a:absolute', checked: anchor === 'absolute', group: 'pa', title: 'the phone lying flat, screen up, its top to the north is the net unturned — the screen is the net seen from above' },
      { label: 'Turning, from where the net is', action: 'a:relative', checked: anchor === 'relative', group: 'pa', title: 'the net turns as the phone turns, from wherever both were — re-centre takes a new start' },
      { label: 'Re-centre (hold the net here)', action: 'recentre', disabled: mode !== 'rotate' || anchor !== 'relative' || !link?.connected, title: 'the phone’s pose now is the new start — the net stays where it is' },
      { label: 'Reset the net’s rotation', action: 'reset', disabled: !p.activeDiagram || (mode === 'rotate' && anchor === 'absolute' && !!link?.connected), title: 'north up, the centre straight down' },
      '---',
      { label: 'Show the pairing code…', action: 'show' },
      { label: 'Stop pairing', action: 'stop', danger: true },
    ], { x: r.left, y: r.bottom + 2 });
    if (a === 'cursor' || a === 'rotate') setMode(a);
    else if (a === 'a:absolute' || a === 'a:relative') setMode(mode, a.slice(2));
    else if (a === 'recentre') recentre();
    else if (a === 'reset') resetNet();
    else if (a === 'show') show();
    else if (a === 'stop') stop();
  }

  return { show, start, stop, setMode,
    get mode() { return mode; }, get anchor() { return anchor; }, get connected() { return !!link?.connected; }, get pairing() { return pairing; }, get reading() { return ori; },
    get url() { return pairing ? pairingUrl(phonePage(), pairing) : null; } };
}
