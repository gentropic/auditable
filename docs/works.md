# Auditable Works

**A single-file GCU desktop.** Auditable Works is a document-agnostic workspace shell — a tabbed layout host with a workspace filesystem, a coordination bus, and a set of iframe surfaces (notebook, terminal, docs reader, file preview, data workbench, …) that compose into something between an IDE and a workstation.

It runs at [gentropic.org/works](https://gentropic.org/works/) (the lean shell, which installs what you pick on first run) and [gentropic.org/works/full](https://gentropic.org/works/full/) (everything built in), or from a single HTML file you build: open it, get a shell. No install, no server, no dependencies.

## What Works is

Works started as "a tabbed notebook manager" (the old version is what the legacy `Works Notebook Format` was for). The current version is broader: the shell hosts **surfaces** — iframe apps that implement a small contract — and the surfaces are document-agnostic. The notebook is one surface; the terminal is another; documentation, file preview, A-Bus inspector, settings, are others. New kinds of surface (a diagram editor, a 3D viewer, a spreadsheet) are **packages**: a page, a few lines of registration, and a `package.json` — installable into any workspace.

Three commitments:

1. **The browser is the kernel; Works is the userland.** A filesystem (`@gcu/vfs`), a message bus (`@gcu/abus`), a layout manager (`@gcu/rails`), UI chrome (`@gcu/menu`, `@gcu/dialog`), a desktop shell, and apps. All running in one browser tab.
2. **The VFS is the workspace.** No separate "project files" concept beyond a directory of files marked by a `project.json`. Surfaces read and write the workspace VFS; nothing else has durable state.
3. **Single-file deployable.** Works ships as one HTML file that runs from disk (`file://`): the lean shell (~1.4 MB, fits a floppy) or a build with everything baked in. No build step required on the consumer side.

## Storage model

The workspace is a tree of files and directories — the **workspace VFS**, a [@gcu/vfs](https://www.npmjs.com/package/@gcu/vfs) instance the shell owns. The persistent part is the **storage home**: **IndexedDB** (the default; works everywhere) or a **disk folder** (File → Open folder…, Chromium's File System Access). Inside it:

| Path | Contents |
|---|---|
| `/projects` | Your projects: notebooks, data, documents |
| `/home` | Your files; `/home/.works` holds the shell's own state (layout, …) |
| `/lib` | Installed packages (surfaces, services, libraries, languages) and the modules notebooks `install()` |
| `/etc` | Workspace settings (`/etc/works.json`) |
| `/mnt/<name>` | Disk folders mounted with *File → Mount folder…* |

Plus three volatile mounts, rebuilt every boot: `/tmp` (scratch, shared across surfaces), `/sys`, and `/usr` (the shell's built-in libraries at `/usr/lib`, `load()`-able from notebooks).

### How surfaces reach files

Every surface reaches the workspace through the shell's `works.VFS` service over A-Bus — reads, writes, listings, and ranged reads and writes (`ReadRange`, `WriteRange`, `Truncate`) that move only the bytes asked for. Surfaces run in sandboxed frames with an opaque origin, so none of them opens the storage home directly; that's also what keeps a surface from touching anything the shell doesn't hand it.

### `project.json` and the project boundary

A directory containing a `project.json` is a *project*. Project-level operations (export to a standalone .html, set defaults, attach metadata) anchor on it. Without `project.json`, the directory is just a directory. Most workspaces start with a single project at `/home/<name>/`.

## Surfaces

A **surface** is an iframe app that implements the *Surface* contract (three methods + three signals) over A-Bus. The shell hosts surfaces in tabs; surfaces own no durable state — the workspace VFS is the single source of truth.

**Core surfaces** — built into every Works, the lean shell included:

| Kind | Purpose |
|---|---|
| `launcher` | "What do you want to make?" — opens on an empty workspace |
| `terminal` | The `geas` shell — pkg, ed, readline, plus everything geas ships |
| `text` | Plain-text editor for `.txt`, `.json`, code, … |
| `preview` | Read-only render for CSV, JSON, Markdown, images, PDF |
| `library` | Browse and install packages and content from registries |
| `settings` | Workspace settings, mounts, agent access, updates |
| `inspector` | A-Bus inspector — every message on the bus, live |
| `stub` | Smoke target |

**Package surfaces** — the notebook, the document editor, the docs and book readers, the Data Workbench, Strata, Plate, Patchbay, the hex viewer, Encode/Hash, the WASM-4 console. Baked into the full build; installed from the package catalog into the lean shell (first-run setup, or the Library).

**Closing and moving.** Closing a tab asks the surface first (it may say "not yet" — e.g. to let you keep unsaved changes) and saves its pending edits before the tab goes. Renaming or moving a file saves the surfaces showing it, moves it, and tells them the new path.

**When a surface fails.** A surface that doesn't finish starting within 20 s, or whose connection to the shell dies, shows a notice over its tab — *didn't start* or *stopped answering* — with **Reload** and **Close**, and its tab gets a "!" badge. Works never reloads a surface by itself.

Writing one: [works/SURFACES.md](https://github.com/gentropic/auditable/blob/main/works/SURFACES.md) — the authoring guide, with patterns, gotchas, and reference packages.

## Packages, profiles and trust

Everything beyond the core surfaces is a **package** (`.gcupkg`) in `/lib`: surfaces, shell services (e.g. the workbench's `pipeline` engine, started on first use), notebook languages (Python, Soft), libraries. Install by dropping a `.gcupkg` on the shell (it asks first), from the Library, with `pkg install` in the terminal, or by choosing a **profile** at first run (Minimal, Notebook, Geoscience, Everything). A package's dependencies come with it.

- **Only what the shell installed runs in the shell.** At install, Works records a fingerprint (SHA-256) of every file of the package in its own storage; a package's shell code (`works.js`, a service) runs only if its files still match. A package copied into `/lib` by hand, or a file changed afterwards, doesn't run until you reinstall it.
- **Downloads are checked.** A package from a registry must match the integrity hash the registry lists, or it isn't installed.
- **Updates follow content.** A package whose bytes changed in its registry shows as an update, whatever its version number says. Built-in packages refresh themselves when Works itself updates.
- **Uninstalling** removes the package's surfaces, stops its services, and forgets it entirely; a built-in package you uninstall stays uninstalled.

## Layout

[@gcu/rails](https://github.com/gentropic/auditable/tree/main/ext/rails) is the docked-tab layout engine. Its primitives:

- **Tab** — a hosted surface.
- **Stack** — a group of tabs, with a tab bar; one tab visible at a time.
- **Split** — stacks (and other splits) side by side or one above the other, to any depth, with draggable resize bars.
- **Float** — a stack in a free-floating window over the dock.

Works divides the dock into two regions:

- **The main area** — where surfaces open by default: into the group you last worked in.
- **The panel** — a full-width group along the bottom for the terminal and the A-Bus inspector. **View → Toggle panel** folds it to a strip and back (or use its ▲ button); with no panel open it opens one with a terminal.

Moving things around:

- **Drag a tab** near a group's edge to split that group on that side, to the workspace's outer rim for a group spanning the full width or height, onto a resize bar to slot a new group in between, onto another tab bar to join it, or into empty space to float it. A float's title bar drags back in the same way.
- **Right-click a tab** for Split right / Split down, Move to bottom panel (or Move to main area), Float, Close and Close others. The View menu offers the same moves for the focused tab.
- **Right-click a file or project** in the tree → **Open to the side** opens it in a new group beside the one you're in.

The layout persists to `/home/.works/layout.json` in the workspace, so it survives reloads.

## Menus and operations

Top menu bar (the `@gcu/menu` MenuBar). Items:

### File

| Item | Effect |
|---|---|
| New notebook… | Creates a new `.html` notebook under the current project, opens it in a notebook surface. |
| Import notebook… | Imports a `.html` / `.txt` notebook into the workspace (paste path, drop file, or pick). |
| New workspace… | Creates a fresh workspace (with IDB home; FSAA optional). Replaces the current one. |
| Open folder… | Opens a disk folder as the workspace's `/home` (FSAA; Chromium-only). |
| Mount folder… | Mounts a disk folder at `/mnt/<name>` (FSAA; persists the handle). |
| Open workspace file… | Imports a `.html` workspace export. |
| Save | Persists the current workspace + all open surfaces (Ctrl+S). |
| Export workspace… | Bundles the workspace into a single self-contained `.html`. |

### View

| Item | Effect |
|---|---|
| Toggle sidebar | Show/hide the file tree. |

### Tools

| Item | Effect |
|---|---|
| Terminal | Spawn a `geas` terminal surface. |
| Connect agent folder… | Connect an AI agent over a shared folder. See [Agent Access](works-agent.md). (Shown only when the numen shim + folder picker are available.) |
| Settings… | Open the workspace settings surface — incl. **Agent access** (connect a bridge, manage grants, view the audit log). |

### Debug

| Item | Effect |
|---|---|
| New stub surface | Smoke-test the surface plumbing. |
| A-Bus inspector | Live monitor of every message on the bus. |

### Help

| Item | Effect |
|---|---|
| Documentation (F1) | Open the docs surface — full Ctrl+K search across this site + every `ext/*/SPEC.md` + every `ext/*/README.md`. |
| About Auditable Works | Version, build date, Ed25519 key, links. |

## Saving and exporting

**Save** (Ctrl+S) persists the workspace VFS in place — IDB writes for the default backend, disk writes for FSAA-backed homes. Surfaces with pending edits flush via `Surface.Flush()` before the persist; surfaces with `Surface.CanClose() === false` block close until they're ready.

**Export workspace** (File → Export workspace…) produces a single self-contained `.html` — a complete copy of the workspace VFS embedded in a loader that, when opened, rehydrates into an IDB-backed workspace. The output is `file://`-openable, single-file, includes every notebook + every mounted file + every shell setting. Use case: "send this whole project to a colleague," "archive a finished workspace," "back up to a USB stick."

## A-Bus — the coordination layer

The shell hosts the A-Bus broker; every surface is a peer. Surfaces address each other (and the shell) over A-Bus method calls and signals — see [@gcu/abus/SPEC.md](https://github.com/gentropic/auditable/blob/main/ext/abus/SPEC.md). The shell exposes a `works` service at `/` with these interfaces:

- `VFS` — `Read`, `Write`, `ReadRange`, `WriteRange`, `Truncate`, `MkDir`, `Stat`, `List`, `Exists`, `Move`, `Delete`. Surfaces use this to read/write workspace files.
- `Shell` — `OpenPath`, `SpawnSurface`, `ListSurfaces`, `RunNotebook`, mounts, registry/profiles, layout management.
- `Notebook` — drive a notebook by path: `ListCells`, `GetSource`, `GetOutput`, `RunCell`, `SetCell`, `AddCell`, `DeleteCell`.
- `Inspect` — the broker topology (gated; granted to the inspector surface at spawn).
- `Mcp` — agent connection + per-agent grants + the audit log (drives the Settings panel).

The broker is also the **capability boundary**: most calls pass freely, but gated members are default-deny until a matching grant is issued.

- **Agents** need your consent, folder by folder, to write files or edit notebooks — see [Agent Access](works-agent.md).
- **Everyone** — any surface, and so any notebook cell — is refused the shell's own ground unless the shell granted it: writing `/etc`, `/usr` or `/home/.works`; installing packages or adding package sources; running a package's shell code; changing settings or agent grants; replacing Works itself. The built-in surfaces that need one of these (the terminal, the text editor, the Library, Settings, the inspector) hold a grant from the shell. Installing from a notebook goes through the shell's consent dialog.
- **Identities are the shell's.** A surface is `surface:<kind>` and an agent `agent:<name>`, assigned by the shell when it connects them; a surface can't claim to be an agent or the shell.

The A-Bus inspector surface (Debug → A-Bus inspector) shows every call, return, signal, and subscription on the bus in real time.

## Settings

The settings surface (Tools → Settings…) edits `/etc/works.json` — the workspace's persistent configuration:

```json
{
  "theme": "dark",
  "font": {
    "monospace": "ui-monospace, Space Mono, monospace",
    "sans": "ui-sans-serif, Barlow, system-ui, sans-serif"
  },
  "fonts": "bundled",   // or "system"
  "mounts": [ ... ]      // persistent /mnt/* mount handles
}
```

Settings propagate via A-Bus signals to all open surfaces — theme changes apply live without reload.

## Bundled libraries — `/usr/lib`

The shell carries a set of `@gcu/*` libraries (the lean shell: `abus`, `surface`, `vfs`, `term`, `geas`, `proc`, `readline`, `markdown`, `menu`, `qr`, `capsule`; the full builds many more) and exposes them at `/usr/lib`, so notebooks can `load()` them like any other module:

```js
const { connect } = await load('@gcu/abus');
const { VFS }     = await load('@gcu/vfs');
```

Surfaces get the same libraries as an import map at spawn: each `@gcu/<name>` a surface imports (directly or through another library) is handed to its page as a `data:` module, because a sandboxed frame can't import the shell's own module URLs. The files store each library once; each open surface holds its own copy in memory.

## Building Works

```bash
node build.js --target=works-core   # works-core.html — the lean shell (~1.4 MB): core surfaces, first-run setup
node build.js --target=works        # works.html — core + the built-in packages (~4.3 MB)
node build.js --target=works-all    # works-all.html — everything, examples included (~10 MB)
node build.js --target=packages     # packages/ — the code-package catalog the lean shell installs from
```

The notebook ships as the `@gcu/notebook` package, assembled from its module tree when a notebook opens; a release builds all four and deploys them to gentropic.org/works.

## Testing

Playwright runs in headless Chromium, not part of `npm test`:

- `test/works-smoke.mjs` — the broad regression: every surface kind, the notebook, the terminal, packages, the agent tools, realm isolation, `file://`.
- `test/works-lifecycle-smoke.mjs` — closing and moving surfaces, a disk-folder home, the trust boundary (what a notebook cell and an agent can and can't reach, `/lib` trust), liveness notices, ranged I/O over the bus.
- `test/works-layout-smoke.mjs`, `test/works-all-smoke.mjs`, `test/strata-works-smoke.mjs`.

## Status

Live and deployed with every Auditable release. In place: the shell, packages and profiles (the lean shell installs from the catalog), the notebook as a package, the Data Workbench, agent access, the trust boundary and surface lifecycle (December 2026). Not built yet: stable project ids that survive renames made outside Works, and a permission model for package services.

The legacy `works:*` postMessage bridge and the lightweight-JSON notebook format are **retired** — replaced by A-Bus and the VFS-is-the-workspace model. Old workspaces / notebooks that use the legacy formats won't open in current Works without conversion.

## What Works is NOT

- **A web app.** No server. The whole thing is one HTML file that opens from disk.
- **A general package manager.** Works installs `.gcupkg` packages (Library, drop, profiles, `pkg` in the terminal); it doesn't resolve npm trees or build from source.
- **A notebook.** The *notebook surface* is an Auditable notebook. Works is the shell around it (plus everything else).
- **A general-purpose IDE.** Works hosts surfaces; an IDE-grade editor surface (code intelligence, multi-cursor, LSP) is plausible but doesn't exist today.

## See also

- [Agent Access (numen)](works-agent.md) — connect an AI agent to the desktop, gated + consented + audited.
- [SURFACES.md](https://github.com/gentropic/auditable/blob/main/works/SURFACES.md) — how to author a new surface kind.
- [works/AGENT.md](https://github.com/gentropic/auditable/blob/main/works/AGENT.md) — *implementing* the agent integration (tools, gates, consent, multichannel).
- [@gcu/abus SPEC](https://github.com/gentropic/auditable/blob/main/ext/abus/SPEC.md) — the IPC backbone.
- [@gcu/vfs](https://github.com/gentropic/auditable/tree/main/ext/vfs) — the workspace filesystem.
- [@gcu/rails](https://github.com/gentropic/auditable/tree/main/ext/rails) — the layout engine.
