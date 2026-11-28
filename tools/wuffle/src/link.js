// wuffle LINK — a phone paired with the desk over WebRTC (Trystero). The rebuild of digikom (PeerJS, 2010s):
// the phone is the instrument, the desk the net. What the phone's orientation DOES is the desk's choice:
//   cursor  the phone's plane (or line) is a live mark on the desk's net; its measure button records it
//   rotate  the phone's attitude turns the desk's net, as if the net were in your hand
//
// Signaling goes through our own relays (thurn + taxis, ws-relay) unless the pairing says otherwise; the
// relays only introduce the two devices (their offers are encrypted with the pairing's secret), and the
// data then flows phone ⇄ desk directly. NOTHING here touches the network until a pairing starts.
//
// The wire is tiny and the desk trusts none of it: every message is parsed into numbers it checks, a matrix
// it re-orthonormalizes, a kind it knows. No HTML, no code, no names.
//   hi    { role: 'desk'|'phone', v }            both, on join (the desk's carries its mode + anchor)
//   ori   { R: [9], m: 'plane'|'line', n, a }     phone → desk, ~20 Hz: the device frame in true-north ENU
//   rec   { k: 'plane'|'line', d1, d2, n, i }      phone → desk: a measurement the phone just took
//   mode  { mode: 'cursor'|'rotate', anchor }      either way: what the orientation drives (the desk decides; the phone asks)
//                                                  anchor 'absolute': the phone flat, screen up, top north IS the unrotated
//                                                  net · 'relative': the net turns as the phone has since a hold began
//   cmd   { do: 'recentre'|'reset' }               phone → desk: hold the net here · put the net back north-up
// (action names are ≤12 bytes — Trystero's cap)

import { mat3 } from '../../../ext/bearing/index.js';

export const APP_ID = 'gcu.wuffle';
export const PAIR_VERSION = 1;
export const STRATEGIES = ['relay', 'nostr', 'torrent'];
export const STRATEGY_LABEL = { relay: 'GCU relays (thurn + taxis)', nostr: 'public Nostr relays', torrent: 'public WebTorrent trackers' };
export const MODES = ['cursor', 'rotate'];
export const ANCHORS = ['absolute', 'relative'];
export const CMDS = ['recentre', 'reset'];
const NORTHS = ['true', 'magnetic', 'none'];

// ── the pairing: a room, its secret, how to signal. It travels in the URL FRAGMENT (#pair=…), which a browser
// never sends to a server — so the page host sees the page fetched, never the room.
const b64url = (bytes) => btoa(String.fromCharCode(...bytes)).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
const randomId = (n = 16) => b64url(crypto.getRandomValues(new Uint8Array(n)));
const ID_RE = /^[A-Za-z0-9_-]{16,64}$/;
const WSS_RE = /^wss:\/\/[^\s"'<>]{3,200}$/;

/** a fresh pairing; `relays` only for strategy 'relay' when they aren't ours (null = thurn + taxis) */
export function newPairing({ strategy = 'relay', relays = null } = {}) {
  if (!STRATEGIES.includes(strategy)) throw new Error(`a pairing signals by ${STRATEGIES.join(', ')} (not ${strategy})`);
  const p = { v: PAIR_VERSION, room: randomId(), secret: randomId(), strategy };
  if (strategy === 'relay' && relays && relays.length) p.relays = checkRelays(relays);
  return p;
}
/** ws-relay URLs: wss:// only (a phone page is https: a ws:// relay would be blocked anyway), at most 4 */
export function checkRelays(list) {
  const out = [...new Set((list || []).map((u) => String(u).trim()).filter(Boolean))];
  for (const u of out) if (!WSS_RE.test(u)) throw new Error(`“${u}” — a relay is a wss:// address`);
  if (out.length > 4) throw new Error('at most four relays');
  return out;
}
/** the link the phone opens (base: the page's own address, without its fragment) */
export function pairingUrl(base, p) {
  const o = { v: p.v, r: p.room, k: p.secret };
  if (p.strategy !== 'relay') o.s = p.strategy;
  if (p.relays) o.u = p.relays;
  const json = new TextEncoder().encode(JSON.stringify(o));
  return String(base).replace(/#.*$/, '') + '#pair=' + b64url(json);
}
/** a location.hash → the pairing it carries, or null (anything malformed is simply not a pairing) */
export function parsePairing(hash) {
  const m = String(hash || '').match(/^#?pair=([A-Za-z0-9_-]{8,2000})$/);
  if (!m) return null;
  try {
    const s = atob(m[1].replace(/-/g, '+').replace(/_/g, '/'));
    const o = JSON.parse(new TextDecoder().decode(Uint8Array.from(s, (c) => c.charCodeAt(0))));
    if (!o || o.v !== PAIR_VERSION || !ID_RE.test(o.r) || !ID_RE.test(o.k)) return null;
    const strategy = o.s == null ? 'relay' : o.s;
    if (!STRATEGIES.includes(strategy)) return null;
    const p = { v: o.v, room: o.r, secret: o.k, strategy };
    if (o.u != null) { if (strategy !== 'relay' || !Array.isArray(o.u)) return null; p.relays = checkRelays(o.u); }
    return p;
  } catch { return null; }
}

// ── orientation. The phone's frame (bearing's deviceOrientationMatrix: row-major, its columns the device's
// x / y / z axes in ENU) referred to TRUE north: the declination turns azimuths clockwise, a rotation about Up.
export function trueNorthMatrix(R, decl) {
  if (!decl) return R.slice();
  const d = decl * Math.PI / 180, c = Math.cos(d), s = Math.sin(d);
  return mat3.multiply([c, s, 0, -s, c, 0, 0, 0, 1], R);
}
const r4 = (x) => Math.round(x * 1e4) / 1e4;
/** the phone's 'ori' message: its frame, what it measures, which north, its compass accuracy (0–3, or null) */
export function oriMessage(R, { mode = 'plane', north = 'magnetic', acc = null } = {}) {
  return { R: R.map(r4), m: mode, n: north, a: acc };
}
const finite = (x) => typeof x === 'number' && Number.isFinite(x);
/** an 'ori' as the desk takes it, or null: a real rotation (re-orthonormalized), a known mode and north */
export function parseOri(o) {
  if (!o || typeof o !== 'object' || !Array.isArray(o.R) || o.R.length !== 9 || !o.R.every((x) => finite(x) && Math.abs(x) <= 1.01)) return null;
  // judged as it ARRIVED: orthonormalize rebuilds the third row from the first two, so it would quietly turn
  // a mirror (or any garbage with two sane rows) into a rotation. The wire rounds to 1e-4; allow a little more.
  const M = o.R, row = (i) => [M[3 * i], M[3 * i + 1], M[3 * i + 2]], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  for (let i = 0; i < 3; i++) for (let j = i; j < 3; j++) if (Math.abs(dot(row(i), row(j)) - (i === j ? 1 : 0)) > 0.02) return null;
  const det = M[0] * (M[4] * M[8] - M[5] * M[7]) - M[1] * (M[3] * M[8] - M[5] * M[6]) + M[2] * (M[3] * M[7] - M[4] * M[6]);
  if (!(det > 0.9)) return null;                                     // a reflection is not an orientation
  const R = mat3.orthonormalize(M);
  return { R, mode: o.m === 'line' ? 'line' : 'plane', north: NORTHS.includes(o.n) ? o.n : 'none',
    acc: Number.isInteger(o.a) && o.a >= 0 && o.a <= 3 ? o.a : null };
}
/** the plane (its pole, lower hemisphere) and the line (the phone's long axis) an orientation measures */
export function attitudeVectors(R) {
  const down = (v) => (v[2] > 0 ? v.map((x) => -x) : v);            // axial: the net shows the lower hemisphere
  return { pole: down([R[2], R[5], R[8]]), line: down([R[1], R[4], R[7]]) };
}

// ── a measurement the phone took → the console line that records it on the desk
export function recMessage(e) {
  return { k: e.mode === 'line' ? 'line' : 'plane', d1: e.d1, d2: e.d2, n: e.north, i: e.i };
}
export function parseRec(o) {
  if (!o || typeof o !== 'object' || (o.k !== 'plane' && o.k !== 'line')) return null;
  if (!finite(o.d1) || !finite(o.d2) || o.d1 < 0 || o.d1 > 360 || o.d2 < 0 || o.d2 > 90) return null;
  return { kind: o.k, d1: o.d1 % 360, d2: o.d2, north: NORTHS.includes(o.n) ? o.n : 'none', i: Number.isInteger(o.i) && o.i > 0 && o.i < 1e7 ? o.i : null };
}
const pad3 = (x) => String(Math.round(x * 10) / 10).padStart(3, '0');
/** the console's own command for a recorded measurement — shown as typed, undoable, replayable */
export function recCommand(r) {
  const label = `phone${r.i ? ' ' + r.i : ''} · ${r.north === 'true' ? 'true N' : r.north === 'magnetic' ? 'magnetic N' : 'no north'}`;
  return r.kind === 'plane'
    ? `add p ${pad3(r.d1)}/${Math.round(r.d2 * 10) / 10} --to "phone planes" --label "${label}"`
    : `add l ${pad3(r.d1)}/${Math.round(r.d2 * 10) / 10} --to "phone lines" --label "${label}"`;
}

// ── the connection. `join` resolves a strategy's joinRoom (the default imports the vendored Trystero — the
// first time a pairing starts, never before). Returns the link; handlers fire with parsed messages only.
// The DESK keeps one phone: the latest to say hello (a phone that reloads is a new peer and simply takes over).
export async function openLink(p, { role, join = loadJoin, onPeer = () => {}, onLeave = () => {}, onOri = () => {}, onRec = () => {}, onMode = () => {}, onCmd = () => {}, mode = 'cursor', anchor = 'absolute' } = {}) {
  if (role !== 'desk' && role !== 'phone') throw new Error('a link is the desk or the phone');
  const joinRoom = await join(p.strategy);
  const cfg = { appId: APP_ID, password: p.secret };
  if (p.strategy === 'relay') cfg.relayConfig = { urls: p.relays || (await loadRelays()) };
  const room = joinRoom(cfg, p.room);
  const act = (name) => room.makeAction(name);
  const hi = act('hi'), ori = act('ori'), rec = act('rec'), md = act('mode'), cmd = act('cmd');
  let other = null, curMode = MODES.includes(mode) ? mode : 'cursor', curAnchor = ANCHORS.includes(anchor) ? anchor : 'absolute';
  const want = role === 'desk' ? 'phone' : 'desk';
  const sayHi = (peerId) => hi.send({ role, v: PAIR_VERSION, ...(role === 'desk' ? { mode: curMode, anchor: curAnchor } : {}) }, { target: peerId });
  room.onPeerJoin(({ peerId }) => sayHi(peerId));
  hi.onMessage((d, { peerId }) => {
    if (!d || d.role !== want || d.v !== PAIR_VERSION) return;
    const was = other; other = peerId;
    if (role === 'phone' && MODES.includes(d.mode)) { curMode = d.mode; if (ANCHORS.includes(d.anchor)) curAnchor = d.anchor; onMode(curMode, curAnchor); }
    if (was !== peerId) onPeer(peerId);
  });
  room.onPeerLeave(({ peerId }) => { if (peerId === other) { other = null; onLeave(peerId); } });
  if (role === 'desk') {
    ori.onMessage((d, { peerId }) => { if (peerId !== other) return; const o = parseOri(d); if (o) onOri(o); });
    rec.onMessage((d, { peerId }) => { if (peerId !== other) return; const r = parseRec(d); if (r) onRec(r); });
    cmd.onMessage((d, { peerId }) => { if (peerId === other && d && CMDS.includes(d.do)) onCmd(d.do); });
  }
  // the mode, either way: the desk's word is final (it answers a phone's ask with its own setMode)
  md.onMessage((d, { peerId }) => {
    if (peerId !== other || !d || !MODES.includes(d.mode)) return;
    curMode = d.mode; if (ANCHORS.includes(d.anchor)) curAnchor = d.anchor;
    onMode(curMode, curAnchor);
  });
  const to = () => (other ? { target: other } : null);
  return {
    get connected() { return !!other; },
    get mode() { return curMode; },
    get anchor() { return curAnchor; },
    sendOri: (R, opts) => { const t = to(); if (t) ori.send(oriMessage(R, opts), t); },
    sendRec: (e) => { const t = to(); if (t) rec.send(recMessage(e), t); return !!t; },
    setMode: (m, a = curAnchor) => {
      if (!MODES.includes(m)) return; curMode = m; if (ANCHORS.includes(a)) curAnchor = a;
      const t = to(); if (t) md.send({ mode: curMode, anchor: curAnchor }, t);
    },
    command: (c) => { const t = to(); if (t && role === 'phone' && CMDS.includes(c)) { cmd.send({ do: c }, t); return true; } return false; },
    close: () => { try { room.leave(); } catch { /* gone */ } other = null; },
  };
}
async function loadJoin(strategy) {
  const t = await import('../../../ext/trystero/index.js');
  return { relay: t.joinRelayRoom, nostr: t.joinNostrRoom, torrent: t.joinTorrentRoom }[strategy];
}
async function loadRelays() { return [...(await import('../../../ext/trystero/index.js')).GCU_RELAYS]; }
