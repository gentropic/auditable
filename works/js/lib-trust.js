// /lib trust — what the shell installed is what the shell runs.
//
// Code under /lib runs in the SHELL realm (a package's works.js at every boot,
// a service's service.js and its required libs on first use). The VFS is the
// wrong place to keep the proof of what was installed: anything that can write
// /lib can write a lockfile beside it, and on a disk-folder home any program on
// the machine can. So when the shell itself installs a package it records a
// SHA-256 of every file in it in shell meta (IndexedDB, which no A-Bus peer can
// reach), and before importing a file into the shell it checks the file
// against that record. A file that was never recorded, or that changed since,
// isn't run; the status bar says which and how to fix it (reinstall).
//
// Workspaces from before this existed: the first boot with this code trusts
// the packages the lockfile lists as they are (trust on first use), once.

import { WKS, setStatus } from './state.js';
import { metaGet, metaSet } from './meta.js';

const TRUST_KEY = 'lib.trust';          // { [libPath]: { [relPath]: sha256hex } }
let _trust = null;                       // cached copy of the meta record

async function _load() {
  if (_trust) return _trust;
  let t = null;
  try { t = await metaGet(TRUST_KEY); } catch { /* no meta yet */ }
  _trust = (t && typeof t === 'object') ? t : null;
  return _trust;
}
async function _save() { await metaSet(TRUST_KEY, _trust).catch(() => {}); }

export async function sha256Hex(data) {
  const bytes = typeof data === 'string' ? new TextEncoder().encode(data)
    : data instanceof Uint8Array ? data : new Uint8Array(data);
  const d = await crypto.subtle.digest('SHA-256', bytes);
  return [...new Uint8Array(d)].map((b) => b.toString(16).padStart(2, '0')).join('');
}

async function _walk(vfs, dir, base, out) {
  let names;
  try { names = await vfs.readdir(dir); } catch { return out; }
  for (const n of names) {
    const p = dir + '/' + n;
    let st = null;
    try { st = await vfs.stat(p); } catch { continue; }
    if (st && (st.type === 'directory' || st.isDirectory?.())) await _walk(vfs, p, base, out);
    else out.push(p.slice(base.length + 1));
  }
  return out;
}

// Record every file of the package at `libPath` as trusted (the shell just
// installed it). Replaces any earlier record for that package.
export async function trustPackage(libPath, vfs = WKS.vfs) {
  await _load();
  if (!_trust) _trust = {};
  const files = {};
  for (const rel of await _walk(vfs, libPath, libPath, [])) {
    try { files[rel] = await sha256Hex(await vfs.readFile(libPath + '/' + rel)); } catch { /* unreadable: not trusted */ }
  }
  _trust[libPath] = files;
  await _save();
}

// Does the shell hold a trust record for this package?
export async function isTrusted(libPath) {
  await _load();
  return !!(_trust && _trust[libPath]);
}

// Is the package on disk still exactly what the shell recorded? (Every recorded
// file present and unchanged.) False with no record.
export async function verifyPackage(libPath, vfs = WKS.vfs) {
  await _load();
  const rec = _trust && _trust[libPath];
  if (!rec) return false;
  for (const [rel, want] of Object.entries(rec)) {
    try { if ((await sha256Hex(await vfs.readFile(libPath + '/' + rel))) !== want) return false; }
    catch { return false; }
  }
  return true;
}

// Forget a package (uninstall).
export async function untrustPackage(libPath) {
  await _load();
  if (!_trust || !_trust[libPath]) return;
  delete _trust[libPath];
  await _save();
}

// Read a file that is about to run in the shell realm. Returns its text when it
// matches what the shell installed; otherwise null, with a console warning and
// a status line. (`libPath` is the package dir, `rel` the file within it.)
export async function readTrusted(libPath, rel, vfs = WKS.vfs) {
  const src = await vfs.readFile(libPath + '/' + rel, 'utf8');
  await _load();
  const want = _trust && _trust[libPath] && _trust[libPath][rel];
  const got = await sha256Hex(src);
  if (want && want === got) return src;
  const why = want ? 'has changed since it was installed' : 'was not installed by Works';
  console.warn(`[works] not running ${libPath}/${rel}: it ${why}. Reinstall the package to run it.`);
  setStatus(`Not running ${libPath.replace(/^\/lib\//, '')}: ${rel} ${why} — reinstall it`);
  return null;
}

// First boot with /lib trust: adopt the packages the lockfile lists, as they
// are. Runs once (the meta record's existence marks it done).
export async function migrateLibTrust(vfs = WKS.vfs) {
  if (await _load()) return 0;
  _trust = {};
  let lock = null;
  try { lock = JSON.parse(await vfs.readFile('/lib/.gcu-lock.json', 'utf8')); } catch { /* none */ }
  let n = 0;
  for (const name of Object.keys((lock && lock.modules) || {})) {
    const libPath = /^@[\w.-]+\/[\w.-]+$/.test(name) ? '/lib/' + name : '/lib/local/' + name;
    try { if (!(await vfs.exists(libPath))) continue; } catch { continue; }
    await trustPackage(libPath, vfs);
    n++;
  }
  await _save();
  if (n) console.info(`[works] /lib trust: adopted ${n} installed package(s) on first boot`);
  return n;
}
