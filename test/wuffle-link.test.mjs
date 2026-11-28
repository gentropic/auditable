// wuffle's phone ⇄ desk link (src/link.js): the pairing in the URL fragment, the orientation maths against
// bearing's own compass, the desk's distrust of every message, and the handshake over a pair of mock rooms
// (Trystero's 0.27 room shape: makeAction → { send, onMessage }, onPeerJoin/Leave({ peerId })).
import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { compass, conversions } from '../ext/bearing/index.js';
import { parseAdd, tokenize } from '../tools/wuffle/src/commands.js';
import { newPairing, pairingUrl, parsePairing, checkRelays, trueNorthMatrix, oriMessage, parseOri, attitudeVectors,
  recMessage, parseRec, recCommand, openLink } from '../tools/wuffle/src/link.js';

const near = (a, b, t = 1e-6) => Math.abs(a - b) <= t;
const az = (a, b, t = 1e-4) => near(((a - b) % 360 + 540) % 360 - 180, 0, t);

describe('pairing', () => {
  it('round-trips through the fragment, and defaults to our relays', () => {
    const p = newPairing();
    assert.equal(p.strategy, 'relay'); assert.equal(p.relays, undefined);
    const url = pairingUrl('https://gentropic.org/wuffle/?x=1#old', p);
    assert.match(url, /^https:\/\/gentropic\.org\/wuffle\/\?x=1#pair=[A-Za-z0-9_-]+$/);
    assert.deepEqual(parsePairing(new URL(url).hash), p);
  });
  it('carries another strategy, or your own relays', () => {
    const n = newPairing({ strategy: 'nostr' });
    assert.equal(parsePairing(pairingUrl('https://x/', n).split('#')[1]).strategy, 'nostr');
    const r = newPairing({ relays: ['wss://my.relay/ws', 'wss://my.relay/ws'] });
    assert.deepEqual(r.relays, ['wss://my.relay/ws']);
    assert.deepEqual(parsePairing(pairingUrl('https://x/', r).split('#')[1]).relays, ['wss://my.relay/ws']);
  });
  it('anything malformed is simply not a pairing', () => {
    for (const h of ['', '#', '#pair=', '#pair=!!!', '#pair=' + btoa('{"v":1}'), '#other=abc', '#pair=' + btoa('not json')]) assert.equal(parsePairing(h), null, h);
    const bad = (o) => '#pair=' + btoa(JSON.stringify(o)).replace(/=+$/, '');
    const ok = { v: 1, r: 'a'.repeat(22), k: 'b'.repeat(22) };
    assert.ok(parsePairing(bad(ok)));
    assert.equal(parsePairing(bad({ ...ok, v: 2 })), null);
    assert.equal(parsePairing(bad({ ...ok, r: 'short' })), null);
    assert.equal(parsePairing(bad({ ...ok, s: 'firebase' })), null);
    assert.equal(parsePairing(bad({ ...ok, s: 'nostr', u: ['wss://a/b'] })), null);    // relays only go with ws-relay
    assert.throws(() => parsePairing(bad({ ...ok, u: ['ws://insecure/x'] })) ?? (() => { throw new Error('null'); })());
  });
  it('relays must be wss://, at most four', () => {
    assert.throws(() => checkRelays(['http://a/b']), /wss/);
    assert.throws(() => checkRelays(['wss://a/1', 'wss://a/2', 'wss://a/3', 'wss://a/4', 'wss://a/5']), /four/);
    assert.throws(() => newPairing({ strategy: 'mqtt' }), /signals by/);
  });
});

describe('orientation', () => {
  const samples = [[0, 0, 0], [30, 40, -20], [200, 75, 10], [310, -30, 60], [123, 5, 85]];
  it('true north = bearing’s own declination, for the plane and the line', () => {
    for (const [a, b, g] of samples) for (const decl of [0, -21.3, 14]) {
      const R = trueNorthMatrix(compass.deviceOrientationMatrix(a, b, g), decl);
      const { pole, line } = attitudeVectors(R);
      const [dd, dip] = conversions.dcosToPlane(pole), [want, wantDip] = compass.planeFromDeviceOrientation(a, b, g, { declination: decl });
      assert.ok(near(dip, wantDip, 1e-6), `dip ${dip} vs ${wantDip}`); if (dip > 1e-3) assert.ok(az(dd, want), `dd ${dd} vs ${want} (${a},${b},${g} decl ${decl})`);
      const [tr, pl] = conversions.dcosToLine(line), [wt, wp] = compass.lineFromDeviceOrientation(a, b, g, { declination: decl });
      assert.ok(near(pl, Math.abs(wp), 1e-6), `plunge ${pl} vs ${wp}`);
      if (wp >= 0 && pl < 89.9) assert.ok(az(tr, wt), `trend ${tr} vs ${wt}`);
    }
  });
  it('the desk re-orthonormalizes what it gets and refuses what is not a rotation', () => {
    const R = trueNorthMatrix(compass.deviceOrientationMatrix(30, 40, -20), 5);
    const o = parseOri(oriMessage(R, { mode: 'line', north: 'true', acc: 3 }));
    assert.equal(o.mode, 'line'); assert.equal(o.north, 'true'); assert.equal(o.acc, 3);
    for (let i = 0; i < 9; i++) assert.ok(near(o.R[i], R[i], 1e-3));
    assert.equal(parseOri(null), null);
    assert.equal(parseOri({ R: [1, 0, 0] }), null);
    assert.equal(parseOri({ R: [1, 0, 0, 0, 1, 0, 0, 0, NaN] }), null);
    assert.equal(parseOri({ R: [5, 0, 0, 0, 1, 0, 0, 0, 1] }), null);
    assert.equal(parseOri({ R: [1, 0, 0, 0, 1, 0, 0, 0, -1] }), null);                   // a mirror
    assert.equal(parseOri({ R: ['1', 0, 0, 0, 1, 0, 0, 0, 1] }), null);
    const odd = parseOri({ R: [1, 0, 0, 0, 1, 0, 0, 0, 1], m: '<img>', n: 'west', a: 9 });
    assert.equal(odd.mode, 'plane'); assert.equal(odd.north, 'none'); assert.equal(odd.acc, null);
  });
  it('flat on a table, the plane is horizontal and the line points where the phone’s top does', () => {
    const { pole, line } = attitudeVectors(compass.deviceOrientationMatrix(0, 0, 0));
    assert.ok(near(conversions.dcosToPlane(pole)[1], 0, 1e-9));
    assert.deepEqual(conversions.dcosToLine(line).map((x) => Math.round(x) + 0), [0, 0]);
  });
});

describe('a recorded measurement', () => {
  it('becomes the console’s own add line, which add reads back', () => {
    const r = parseRec(recMessage({ mode: 'plane', d1: 130, d2: 45, north: 'true', i: 7 }));
    const line = recCommand(r);
    assert.equal(line, 'add p 130/45 --to "phone planes" --label "phone 7 · true N"');
    const { kind, items, flags } = parseAdd(tokenize(line).slice(1));
    assert.equal(kind, 'planes'); assert.deepEqual(items[0].plane, [130, 45]); assert.equal(flags.to, 'phone planes');
    const l = recCommand(parseRec(recMessage({ mode: 'line', d1: 5, d2: 12.5, north: 'magnetic', i: 1 })));
    assert.equal(l, 'add l 005/12.5 --to "phone lines" --label "phone 1 · magnetic N"');
    assert.deepEqual(parseAdd(tokenize(l).slice(1)).items[0].line, [5, 12.5]);
  });
  it('is refused when it is not one', () => {
    for (const o of [null, {}, { k: 'fault', d1: 1, d2: 2 }, { k: 'plane', d1: -1, d2: 2 }, { k: 'plane', d1: 1, d2: 91 }, { k: 'line', d1: '1', d2: 2 }]) assert.equal(parseRec(o), null);
    assert.equal(parseRec({ k: 'plane', d1: 1, d2: 2, i: 'x"; drop' }).i, null);
  });
});

// two mock rooms wired to each other, Trystero-0.27-shaped
function mockNetwork() {
  const peers = new Map();                                     // peerId → room internals
  let seq = 0;
  const join = () => () => {
    const id = 'p' + (++seq), actions = new Map(), joinH = [], leaveH = [];
    const me = { id, actions, joinH, leaveH };
    const deliver = (name, data, from) => { const a = actions.get(name); if (a) for (const h of a.h) h(structuredClone(data), { peerId: from }); };
    me.deliver = deliver;
    // a real peer-join comes after the connection is up, never inside joinRoom: by then both sides have their handlers
    const others = [...peers.values()];
    setImmediate(() => { for (const o of others) { if (!peers.has(o.id) || !peers.has(id)) continue; o.joinH.forEach((h) => h({ peerId: id })); joinH.forEach((h) => h({ peerId: o.id })); } });
    peers.set(id, me);
    const room = {
      makeAction: (name) => { const a = { h: [] }; actions.set(name, a); return {
        send: (data, { target } = {}) => { for (const o of peers.values()) if (o.id !== id && (!target || target === o.id)) o.deliver(name, data, id); },
        onMessage: (h) => a.h.push(h) }; },
      onPeerJoin: (h) => joinH.push(h),
      onPeerLeave: (h) => leaveH.push(h),
      leave: () => { peers.delete(id); for (const o of peers.values()) o.leaveH.forEach((h) => h({ peerId: id })); },
    };
    return room;
  };
  return { join: async () => join() };
}
const tick = () => new Promise((r) => setImmediate(() => setImmediate(r)));

describe('the link', () => {
  it('pairs, streams orientation, records, and the desk tells the phone its mode', async () => {
    const net = mockNetwork(), p = newPairing({ relays: ['wss://test/relay'] });
    const seen = { ori: [], rec: [], peer: 0, mode: [] };
    const desk = await openLink(p, { role: 'desk', join: net.join, mode: 'rotate', onPeer: () => seen.peer++, onOri: (o) => seen.ori.push(o), onRec: (r) => seen.rec.push(r) });
    const phone = await openLink(p, { role: 'phone', join: net.join, onMode: (m) => seen.mode.push(m) });
    await tick();
    assert.ok(desk.connected && phone.connected); assert.equal(seen.peer, 1);
    assert.equal(phone.mode, 'rotate'); assert.deepEqual(seen.mode, ['rotate']);
    phone.sendOri(compass.deviceOrientationMatrix(10, 20, 30), { mode: 'plane', north: 'true', acc: 2 });
    assert.equal(seen.ori.length, 1); assert.equal(seen.ori[0].north, 'true');
    assert.ok(phone.sendRec({ mode: 'plane', d1: 40, d2: 30, north: 'true', i: 1 }));
    assert.deepEqual(seen.rec, [{ kind: 'plane', d1: 40, d2: 30, north: 'true', i: 1 }]);
    desk.setMode('cursor'); assert.equal(phone.mode, 'cursor');
  });
  it('the phone asks for a mode, a re-centre, a reset — and only its own desk hears', async () => {
    const net = mockNetwork(), p = newPairing(), asked = { mode: [], cmd: [] };
    const desk = await openLink(p, { role: 'desk', join: net.join, onMode: (m) => asked.mode.push(m), onCmd: (c) => asked.cmd.push(c) });
    const phone = await openLink(p, { role: 'phone', join: net.join });
    await tick();
    phone.setMode('rotate'); assert.deepEqual(asked.mode, ['rotate']);
    assert.equal(phone.anchor, 'absolute', 'anchored is the default');
    assert.equal(phone.command('recentre'), true); assert.equal(phone.command('reset'), true);
    assert.equal(phone.command('rm -rf'), false); assert.equal(desk.command('reset'), false, 'the desk asks nothing of the phone');
    assert.deepEqual(asked.cmd, ['recentre', 'reset']);
    const stranger = (await net.join())({}, p.room); stranger.makeAction('cmd').send({ do: 'reset' }); stranger.makeAction('mode').send({ mode: 'cursor' });
    assert.deepEqual(asked.cmd, ['recentre', 'reset']); assert.deepEqual(asked.mode, ['rotate']);
  });
  it('ignores a stranger, lets a reloaded phone take over, and says when the phone goes', async () => {
    const net = mockNetwork(), p = newPairing();
    let left = 0; const ori = [];
    const desk = await openLink(p, { role: 'desk', join: net.join, onLeave: () => left++, onOri: (o) => ori.push(o) });
    const phone1 = await openLink(p, { role: 'phone', join: net.join });
    await tick();
    // a third peer in the room that never says it's a phone: nothing it sends is taken
    const stranger = (await net.join())({}, p.room); stranger.makeAction('ori').send({ R: [1, 0, 0, 0, 1, 0, 0, 0, 1] });
    assert.equal(ori.length, 0);
    const phone2 = await openLink(p, { role: 'phone', join: net.join });     // the phone reloaded: a new peer
    await tick();
    phone1.sendOri([1, 0, 0, 0, 1, 0, 0, 0, 1]); assert.equal(ori.length, 0, 'the old phone is no longer the phone');
    phone2.sendOri([1, 0, 0, 0, 1, 0, 0, 0, 1]); assert.equal(ori.length, 1);
    phone1.close(); assert.equal(left, 0, 'the old one leaving is not the phone leaving');
    phone2.close(); assert.equal(left, 1); assert.equal(desk.connected, false);
  });
  it('a phone with no desk sends nothing', async () => {
    const net = mockNetwork(), phone = await openLink(newPairing(), { role: 'phone', join: net.join });
    assert.equal(phone.connected, false); assert.equal(phone.sendRec({ mode: 'plane', d1: 1, d2: 2, north: 'none', i: 1 }), false);
    assert.rejects(openLink(newPairing(), { role: 'spy', join: net.join }), /desk or the phone/);
  });
});
