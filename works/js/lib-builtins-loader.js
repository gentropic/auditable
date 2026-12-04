// Pre-install distribution-shipped packages into /lib at boot.
//
// works/works-all bake a "builtin packages" payload (build.js); works-core
// omits it (that's the leanness). The payload is a gzipped JSON
// { version, packages: [ { name, version, files: { rel → content } } ] }.
// At boot we unpack each package into /lib/<pkg>/ and record it in the
// /lib lockfile with kind:'builtin', so the shell's surface scan
// (evaluateAllWorksScripts) and service scan (extension-services.js) pick
// it up exactly like a user-installed .gcupkg — /lib is the unified package
// root (works-contribution-registry-spec).
//
// Residency model: builtins self-heal/upgrade by version (write-if-absent-or-
// stale) and NEVER clobber a user install of the same name (kind !== 'builtin'
// wins). A works-core user who later installs @gcu/workbench from the registry
// gets the identical /lib shape — same code path, no special-casing.

import { WKS } from './state.js';
import { sha256Hex, trustPackage, isTrusted } from './lib-trust.js';
import { metaGet } from './meta.js';

const LOCK_PATH = '/lib/.gcu-lock.json';

// /lib/<scope>/<name> for scoped names; /lib/local/<name> for bare ones.
// Mirrors _libPathForName in src/js/gcupkg.js + extension-loader.js.
function _libPathFor(name) {
  if (/^@[\w.-]+\/[\w.-]+$/.test(name)) return '/lib/' + name;
  return '/lib/local/' + name;
}

async function _filesMatch(vfs, libPath, files) {
  for (const [rel, content] of Object.entries(files)) {
    let cur;
    try { cur = await vfs.readFile(libPath + '/' + rel, typeof content === 'string' ? 'utf8' : undefined); }
    catch { return false; }
    if (typeof content === 'string' ? cur !== content : String(cur) !== String(content)) return false;
  }
  return true;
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

// Decompress the baked builtin-packages payload (if any) and seed /lib. No-op
// when the payload tag is absent (works-core) or the VFS isn't ready.
export async function installBuiltinPackages(vfs) {
  if (!vfs) return;
  const el = document.getElementById('pkg-builtins-payload');
  if (!el) return;

  let payload;
  try { payload = JSON.parse(await _decompressEl(el)); }
  catch (e) { console.warn('[works] builtin-packages: payload decode failed:', e); return; }

  const packages = (payload && payload.packages) || [];
  if (packages.length === 0) return;

  const lock = await _readLock(vfs);
  if (!lock.modules || typeof lock.modules !== 'object') lock.modules = {};
  let wrote = 0, skipped = 0;
  // Builtins the user uninstalled stay uninstalled (uninstall-extension.js).
  let removed = [];
  try { removed = (await metaGet('builtins.removed')) || []; } catch { /* none */ }

  for (const pkg of packages) {
    if (!pkg || !pkg.name || !pkg.files) continue;
    const existing = lock.modules[pkg.name];
    if (removed.includes(pkg.name)) { skipped++; continue; }
    // A user-installed package of the same name owns the slot — never clobber it.
    if (existing && existing.kind !== 'builtin') { skipped++; continue; }
    // Keyed on CONTENT, not version: the builtin packages kept version numbers
    // that rarely moved (0.1.0 for months, @gcu/air stuck while AIR changed), so
    // a version check left existing workspaces running stale copies. The payload
    // is the shell's own, so whenever it differs from what /lib holds, it wins.
    const contentHash = await sha256Hex(JSON.stringify(pkg.files));
    const libPath = _libPathFor(pkg.name);
    // Same payload as last time AND the files on disk still are that payload:
    // nothing to do. A file changed on disk (an edit outside Works on a
    // disk-folder home, or anything from before /lib was gated) is put back.
    if (existing && existing.kind === 'builtin' && existing.contentHash === contentHash
        && await _filesMatch(vfs, libPath, pkg.files)) {
      if (!(await isTrusted(libPath))) await trustPackage(libPath, vfs);
      skipped++; continue;
    }

    try {
      // Replace, don't overlay: files an older build shipped and this one
      // doesn't must not linger (the slot is the shell's, never the user's).
      await vfs.rm(libPath, { recursive: true }).catch(() => {});
      for (const [rel, content] of Object.entries(pkg.files)) {
        const full = libPath + '/' + rel;
        const slash = full.lastIndexOf('/');
        if (slash > 0) await vfs.mkdir(full.slice(0, slash), { recursive: true }).catch(() => {});
        await vfs.writeFile(full, content);
      }
      lock.modules[pkg.name] = {
        alias:       pkg.name,
        kind:        'builtin',
        version:     pkg.version || '0.0.0',
        contentHash,
        installedAt: new Date().toISOString(),
        builtin:     true,
      };
      await trustPackage(libPath, vfs);
      wrote++;
    } catch (e) {
      console.warn(`[works] builtin-packages: install of ${pkg.name} failed:`, e);
    }
  }

  if (wrote > 0) {
    try { await vfs.writeFile(LOCK_PATH, JSON.stringify(lock, null, 2)); }
    catch (e) { console.warn('[works] builtin-packages: lockfile write failed:', e); }
  }
  console.info(`[works] builtin packages: ${wrote} installed/updated, ${skipped} up-to-date or user-owned`);
}
