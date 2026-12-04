// The A-Bus broker — every surface and every shell-side peer connects here.
// The shell *is* the broker (a-bus-spec §6); it lives in the shell realm.

import { createBroker } from '#abus';
import { WKS } from './state.js';

export function setupBus() {
  WKS.broker = createBroker();
  // Capability-security §4: the first real gate. Inspect.Snapshot returns the
  // whole broker topology — peers, names, subscriptions, AND the capability
  // grants — so it's privileged; until now any connected surface could read it.
  // Gate just that interface (VFS/Shell/Updates stay open — no big bang); the
  // shell grants the trusted built-in inspector surface at spawn (surfaces.js).
  WKS.broker.gate('works', { interfaces: ['Inspect'] });
  // Agent writes are gated (capability-security §4): an MCP agent (clientId
  // 'agent:*') needs a consented, scoped grant to mutate the workspace VFS.
  // Surfaces share works.VFS but aren't 'agent:' principals, so they pass
  // freely — the principal filter avoids a big-bang gate of the hot path.
  WKS.broker.gate('works', { interfaces: ['VFS'], members: ['Write', 'WriteRange', 'Truncate', 'MkDir', 'Move', 'Delete'], principals: ['agent:'] });
  // Notebook EDITS are gated the same way (numen-for-Works notebook bridge): an
  // agent needs a grant covering the notebook's folder to change cells. Reads
  // (ListCells/GetSource/GetOutput/GetDAG) and RunCell stay open. The per-folder
  // grant is interface:'*', so one consent covers both VFS writes and cell edits.
  WKS.broker.gate('works', { interfaces: ['Notebook'], members: ['SetCell', 'AddCell', 'DeleteCell'], principals: ['agent:'] });
  // Surface-contributed agent tools (works-agent-tools-spec): the relay's Mutate
  // member is gated for agents (Read is open). A declared tool's `gated` flag
  // routes it to Mutate; the same per-folder grant + consent as VFS/Notebook
  // applies (path is the relay's first arg → the broker's scope check).
  WKS.broker.gate('works', { interfaces: ['SurfaceTools'], members: ['Mutate'], principals: ['agent:'] });

  // ── The shell's own ground (2026-12-04 review) ──
  // /etc holds the workspace settings, /home/.works the shell's state, /usr its
  // built-in libraries.
  // Before this, any surface — and so any notebook cell — could write all of
  // them. Writes there are gated for EVERY caller; the shell's own peer and the
  // trusted built-ins in surfaces.js PRIVILEGED_GRANTS hold grants.
  // /lib stays writable, lockfile included: notebooks persist their own
  // install()ed modules there (pkg-spec §3.1 — /lib/npm/…, /lib/@scope/name,
  // .gcu-lock.json), and those run only inside sandboxed notebooks. What keeps /lib from being a way into
  // the SHELL is lib-trust.js: nothing under /lib is imported by the shell, or
  // assembled into a surface, unless the shell itself installed those bytes.
  const SHELL_GROUND = ['/etc', '/usr', '/home/.works'];
  WKS.broker.gate('works', { interfaces: ['VFS'], members: ['Write', 'WriteRange', 'Truncate', 'MkDir', 'Delete'], paths: SHELL_GROUND });
  WKS.broker.gate('works', { interfaces: ['VFS'], members: ['Move'], paths: SHELL_GROUND, pathArgs: [0, 1] });
  // Members that install or run code, change where code comes from, change the
  // workspace's settings or agent grants, or replace the shell itself.
  WKS.broker.gate('works', { interfaces: ['Shell'], members: [
    'RegistryAddSource', 'RegistryRemoveSource', 'RegistryInstall',
    'ProfileProvision', 'ProfileProvisionSpec', 'UnmountAt', 'InstallPackage',
  ] });
  WKS.broker.gate('works', { interfaces: ['Extension'] });
  WKS.broker.gate('works', { interfaces: ['Settings'], members: ['Set'] });
  WKS.broker.gate('works', { interfaces: ['Mcp'], members: ['Connect', 'Disconnect', 'GrantAgent', 'RevokeAgent'] });
  WKS.broker.gate('works', { interfaces: ['Updates'], members: ['SetAutoCheck', 'ApplyUpdate', 'Nuke'] });
}
