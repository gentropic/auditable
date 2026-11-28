#!/usr/bin/env node
// Bundle the vendored Trystero (core + the ws-relay, nostr and torrent strategies, pinned in package.json) into ext/trystero/index.js — one
// self-contained ESM. NOT minified: it's vendored code that opens network connections, so it stays readable.
// Its network surface, checked 2026-11-28 against 0.27.0: WebSockets only to the relay URLs it is given (nostr and
// torrent fall back to their built-in public lists when given none), and
// WebRTC STUN to Google's + Cloudflare's servers (peer.mjs defaultIceServers) unless rtcConfig overrides them.
// No fetch, no eval. First `npm install` (the deps hoist to the root node_modules), then `node ext/trystero/build.js`.
import { rollup } from 'rollup';
import resolve from '@rollup/plugin-node-resolve';
import { fileURLToPath } from 'url';
import { dirname, join } from 'path';
import { readFileSync, writeFileSync, statSync } from 'fs';

const __dirname = dirname(fileURLToPath(import.meta.url));
const ver = JSON.parse(readFileSync(join(__dirname, 'package.json'), 'utf8')).dependencies['@trystero-p2p/core'];

const bundle = await rollup({ input: join(__dirname, 'entry.mjs'), plugins: [resolve()] });
const { output } = await bundle.generate({ format: 'es' });
await bundle.close();
const out = join(__dirname, 'index.js');
writeFileSync(out, `// Trystero ${ver} (core + ws-relay, nostr, torrent; @noble/secp256k1 for nostr) — MIT, (c) Dan Motzenbecker; see ext/trystero/LICENSE. Vendored by ext/trystero/build.js; do not edit.\n` + output[0].code);
console.log(`Built ext/trystero/index.js (${(statSync(out).size / 1024).toFixed(1)} KB)`);
