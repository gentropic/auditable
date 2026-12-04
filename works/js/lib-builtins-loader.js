// Pre-install distribution-shipped packages into /lib at boot.
//
// works/works-all bake a "builtin packages" payload (build.js); works-core
// omits it (that's the leanness). The payload carries, for each builtin, the
// package catalog's own .gcupkg BYTES (build.js packDescriptor — the same
// packer the catalog uses) and their SRI:
//   { version: 2, packages: [ { name, version, integrity, b64 } ] }
// At boot each is installed through installGcupkg — the same code as a dropped
// or registry-installed package, so the /lib layout (a self-contained package's
// index.js → /source), the lockfile entry and the trust record are identical.
// The shell's surface scan (evaluateAllWorksScripts) and service scan
// (extension-services.js) then pick them up like any install — /lib is the
// unified package root (works-contribution-registry-spec).
//
// Residency: keyed on CONTENT (the SRI), not version — builtin version numbers
// sat still for months while their code changed. A builtin is reinstalled when
// the payload's SRI differs from what was installed, or when its files on disk
// no longer match the trust record (edited outside Works on a disk-folder
// home). A user install of the same name owns the slot and is never clobbered;
// a builtin the user uninstalled stays uninstalled.

import { parseGcupkg, installGcupkg } from '#gcupkg';
import { archive } from '#archive';
import { trustPackage, verifyPackage } from './lib-trust.js';
import { metaGet } from './meta.js';

const LOCK_PATH = '/lib/.gcu-lock.json';

// /lib/<scope>/<name> for scoped names; /lib/local/<name> for bare ones.
// Mirrors _libPathForName in src/js/gcupkg.js + extension-loader.js.
function _libPathFor(name) {
  if (/^@[\w.-]+\/[\w.-]+$/.test(name)) return '/lib/' + name;
  return '/lib/local/' + name;
}

async function _decompressEl(el) {
  const bytes = Uint8Array.from(
    atob(el.textContent.replace(/\s/g, '')), (c) => c.charCodeAt(0));
  return new Response(
    new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'))).text();
}

async function _readLock(vfs) {
  try { return JSON.parse(await vfs.readFile(LOCK_PATH, 'utf8')); }
  catch { return { version: 1, modules: {} }; }
}

const _bytesOf = (b64) => Uint8Array.from(atob(b64), (c) => c.charCodeAt(0));

// Decompress the baked builtin-packages payload (if any) and seed /lib. No-op
// when the payload tag is absent (works-core) or the VFS isn't ready.
export async function installBuiltinPackages(vfs) {
  if (!vfs) return;
  const el = document.getElementById('pkg-builtins-payload');
  if (!el) return;

  let payload;
  try { payload = JSON.parse(await _decompressEl(el)); }
  catch (e) { console.warn('[works] builtin-packages: payload decode failed:', e); return; }
  if (!payload || payload.version !== 2) { console.warn('[works] builtin-packages: unknown payload version', payload && payload.version); return; }

  const packages = payload.packages || [];
  if (packages.length === 0) return;

  let removed = [];
  try { removed = (await metaGet('builtins.removed')) || []; } catch { /* none */ }

  let wrote = 0, skipped = 0;
  const lockPatches = {};
  for (const pkg of packages) {
    if (!pkg || !pkg.name || !pkg.b64) continue;
    if (removed.includes(pkg.name)) { skipped++; continue; }
    const lock = await _readLock(vfs);
    const existing = lock.modules && lock.modules[pkg.name];
    // A user-installed package of the same name owns the slot — never clobber it.
    if (existing && existing.kind !== 'builtin') { skipped++; continue; }
    const libPath = _libPathFor(pkg.name);
    if (existing && existing.integrity === pkg.integrity && await verifyPackage(libPath, vfs)) {
      skipped++; continue;
    }
    try {
      const parsed = await parseGcupkg(_bytesOf(pkg.b64), { archive });
      // installGcupkg replaces the slot (wipe, then write) and records the
      // lockfile entry; the builtin marks are patched on below.
      await installGcupkg(parsed, { vfs, installedModules: null });
      await trustPackage(libPath, vfs);
      lockPatches[pkg.name] = { kind: 'builtin', builtin: true, integrity: pkg.integrity };
      wrote++;
    } catch (e) {
      console.warn(`[works] builtin-packages: install of ${pkg.name} failed:`, e);
    }
  }

  if (wrote > 0) {
    try {
      const lock = await _readLock(vfs);
      if (!lock.modules || typeof lock.modules !== 'object') lock.modules = {};
      for (const [name, patch] of Object.entries(lockPatches)) {
        lock.modules[name] = { ...(lock.modules[name] || { alias: name }), ...patch };
      }
      await vfs.writeFile(LOCK_PATH, JSON.stringify(lock, null, 2));
    } catch (e) { console.warn('[works] builtin-packages: lockfile write failed:', e); }
  }
  console.info(`[works] builtin packages: ${wrote} installed/updated, ${skipped} up-to-date or user-owned`);
}
