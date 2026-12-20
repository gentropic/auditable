// micro bygeom — model × geometry, micro's flagship queries: select, flag (a
// painted column) or ratio (the volume fraction, a numeric column) a block model
// against a closed SOLID (@gcu/winding — generalized winding number, BVH, on a worker
// or the GPU; depth peel where it's faster), an open SURFACE (skirt closures →
// below / above / between), or a GRIDDED surface (a heightfield: bilinear footprint
// fraction, no BVH) — and assign-domains, one category column by max-fraction
// winner. Carved from index.html (phase 3).
import { Winding, buildBVH, windingBVH } from '../../../ext/winding/index.js';
import { weldVertices } from '../../../ext/geometry/index.js';
import { attrRowCountOf, hasRecords, layerTableHeader, meshVertexData, docPositionStream } from './records.js';
import { S, requestRender } from './state.js';
import { Peel } from '../../../ext/peel/index.js';
import { canScanColumnar, scanColumnar, zoneKeeper } from './colscan.js';
import { surfaceFromGrid, worldBbox4ToGridLocal } from './grid-ops.js';
import { supportOfHeader, worldHalfExtent } from '../../../ext/condenser/src/main.js';
import { gridWindowFromGTiff, windowForWorldBbox } from '../../../ext/gtiff/index.js';
import { paintRecount } from './columns.js';
import { mkLineage } from './lineage.js';
import { planCoverage, pointInFeatureXY, featureBBoxXY } from './coverage.js';
import { layerWorldBbox } from './gridtools.js';
import { markProjectDirty } from './project.js';
import { setLayerColorSel } from './color.js';
import { _attrTables } from './attrtable.js';
import { layerShown } from './layers.js';
import { applyLayerSelection, clearSelection, nextSelEpoch, selEpoch, selectionStatus } from './selection.js';
import { addPaintValue, createPaintCol, addPaintColorOptions } from './paint.js';
import { sceneOrigin, localToWorld } from './coords.js';
const $ = (s) => document.querySelector(s);

// ── select by solid (§17): a closed context mesh classifies records by
// generalized winding number (@gcu/winding: BVH + robust containment). A new
// selection SOURCE, not a subsystem — results land in the ordinary per-layer
// selection masks (flags) or in a numeric ratio column on the painted-column
// storage (fraction-inside, the tonnage-weighting half). |w| ≥ 0.5 so flipped
// solids classify the same; mesh-bbox pretests short-circuit the far field.
export async function meshSolidOf(meshL, variant = 'solid') {
  meshL._solidBVH = meshL._solidBVH || {};
  if (meshL._solidBVH[variant]) return meshL._solidBVH[variant];
  const m = await meshVariant(meshL, variant);
  if (!m) return null;
  $('#meta').textContent = `${meshL.label || meshL.name} — building BVH…`;
  await new Promise((r) => setTimeout(r));
  const bvh = buildBVH(m.vertices, m.triangles);
  meshL._solidBVH[variant] = { vertices: m.vertices, triangles: m.triangles, nodes: bvh.nodes, triIndices: bvh.triIndices, bbox: m.bbox };
  return meshL._solidBVH[variant];
}

// parse the mesh ONCE; measure its topology (boundary-edge map — closed =
// every edge shared by exactly two triangles); orient closed meshes outward
// by signed volume (the dense evaluator is w >= 0.5). Cached per layer.
export function orientBySignedVolume(V, T) {
  let mx0 = Infinity, my0 = Infinity, mz0 = Infinity, mx1 = -Infinity, my1 = -Infinity, mz1 = -Infinity;
  for (let i = 0; i < V.length; i += 3) {
    if (V[i] < mx0) mx0 = V[i]; if (V[i] > mx1) mx1 = V[i];
    if (V[i + 1] < my0) my0 = V[i + 1]; if (V[i + 1] > my1) my1 = V[i + 1];
    if (V[i + 2] < mz0) mz0 = V[i + 2]; if (V[i + 2] > mz1) mz1 = V[i + 2];
  }
  const c0 = [(mx0 + mx1) / 2, (my0 + my1) / 2, (mz0 + mz1) / 2];
  let vol = 0;
  for (let t = 0; t < T.length; t += 3) {
    const ax = V[T[t] * 3] - c0[0], ay = V[T[t] * 3 + 1] - c0[1], az = V[T[t] * 3 + 2] - c0[2];
    const bx = V[T[t + 1] * 3] - c0[0], by = V[T[t + 1] * 3 + 1] - c0[1], bz = V[T[t + 1] * 3 + 2] - c0[2];
    const cx = V[T[t + 2] * 3] - c0[0], cy = V[T[t + 2] * 3 + 1] - c0[1], cz = V[T[t + 2] * 3 + 2] - c0[2];
    vol += ax * (by * cz - bz * cy) + ay * (bz * cx - bx * cz) + az * (bx * cy - by * cx);
  }
  if (vol >= 0) return T;
  const flipped = new Uint32Array(T.length);
  for (let t = 0; t < T.length; t += 3) { flipped[t] = T[t]; flipped[t + 1] = T[t + 2]; flipped[t + 2] = T[t + 1]; }
  return flipped;
}

// (reReadMesh / meshVertexData / meshVertexHeader live in src/records.js — the
// mesh VERTEX location's provider, shared with the solid queries below)
export async function solidOrientedMesh(meshL) {
  if (meshL._solidMesh) return meshL._solidMesh;
  const md = meshL.docs && meshL.docs.meshDoc;
  if (!md || md.header.soup) return null;                  // context tier only (soup keeps no CPU triangles)
  const m0 = await meshVertexData(meshL);                  // one parse, shared with the vertex location
  // WELD first: a 3DFACE / STL / per-face OBJ soup repeats every vertex per face,
  // so without it every edge is a "boundary" and a sheet closes as a pile of
  // separate tents (the fixture topo: 144 boundary edges where the sheet has 24).
  // New arrays — the shared parse stays as the file gave it.
  const m = (() => {
    const w = weldVertices(m0.vertices, m0.triangles);     // @gcu/geometry — the same weld mesh QA runs
    return w.welded ? w : m0;                              // nothing to weld: the parse as it is
  })();
  // topology: edge → face count; a boundary edge has exactly one face
  const edges = new Map();
  const T = m.triangles;
  for (let t = 0; t < T.length; t += 3) {
    for (let e = 0; e < 3; e++) {
      const a = T[t + e], b2 = T[t + (e + 1) % 3];
      const key = a < b2 ? a * 4294967296 + b2 : b2 * 4294967296 + a;
      edges.set(key, (edges.get(key) || 0) + 1);
    }
  }
  const boundary = [];
  for (let t = 0; t < T.length; t += 3) {
    for (let e = 0; e < 3; e++) {
      const a = T[t + e], b2 = T[t + (e + 1) % 3];
      const key = a < b2 ? a * 4294967296 + b2 : b2 * 4294967296 + a;
      if (edges.get(key) === 1) boundary.push(a, b2);
    }
  }
  // closed VOLUME = watertight (zero boundary edges) OR the user forces it: an ore/oxide
  // shell clipped at the model boundary leaves an open rim yet is watertight-enough that
  // the generalized winding number still classifies inside/outside cleanly. _forceClosed
  // orients by signed volume and skips the skirt-closure (below/above) path.
  const forced = !!meshL._forceClosed;
  const closed = boundary.length === 0 || forced;
  const bb = md.header.bbox;                               // the shared parse returns arrays, not a header
  const tris = closed ? orientBySignedVolume(m.vertices, T) : T;
  meshL._solidMesh = {
    vertices: m.vertices, triangles: tris,
    bbox: [...bb.min, ...bb.max],
    closed, forced, boundaryEdges: boundary.length / 2, boundary, welded: m.welded || 0,
  };
  return meshL._solidMesh;
}

// a surface CLOSURE: a vertical PRISM — every boundary edge drops a wall straight
// down ('below') or up ('above') to a flat cap far away, so the footprint does
// NOT taper with depth (the earlier fan to a single apex shaved the outer blocks
// deep under a surface: 1417 of 1536 "below" a topo that covered them all).
// Each wall traverses its boundary edge REVERSED — the skirt is the "second
// face" of that edge, so it must run backwards to stay consistently wound with
// the sheet; the cap fans the base loop from its centroid, exact in signed area
// for any loop and only ever wrong near the cap itself, far from every record.
// Signed-volume re-orient makes w ≥ 0.5 inside; beyond the footprint is
// genuinely outside — unclassified, honestly.
export function surfaceClosure(m, dir) {
  const [bx0, by0, bz0, bx1, by1, bz1] = m.bbox;
  const reach = Math.max(bx1 - bx0, by1 - by0, bz1 - bz0, 1) * 4;
  const capZ = dir === 'below' ? bz0 - reach : bz1 + reach;
  const nv = m.vertices.length / 3;
  const V = new Float64Array(m.vertices.length * 2 + 3);
  V.set(m.vertices);
  for (let i = 0; i < nv; i++) { V[(nv + i) * 3] = m.vertices[i * 3]; V[(nv + i) * 3 + 1] = m.vertices[i * 3 + 1]; V[(nv + i) * 3 + 2] = capZ; }
  const apex = nv * 2;
  V[apex * 3] = (bx0 + bx1) / 2; V[apex * 3 + 1] = (by0 + by1) / 2; V[apex * 3 + 2] = capZ;
  const nb = m.boundary.length / 2;
  const T = new Uint32Array(m.triangles.length + nb * 9);
  T.set(m.triangles);
  let at = m.triangles.length;
  for (let e = 0; e < m.boundary.length; e += 2) {
    const a = m.boundary[e], b = m.boundary[e + 1], a2 = nv + a, b2 = nv + b;
    T[at++] = b; T[at++] = a; T[at++] = a2;                // wall (b a a2) (b a2 b2) — the edge reversed
    T[at++] = b; T[at++] = a2; T[at++] = b2;
    T[at++] = b2; T[at++] = a2; T[at++] = apex;            // cap: the base edge reversed again, to the centroid
  }
  const tris = orientBySignedVolume(V, T);
  const bbox = [bx0, by0, Math.min(bz0, capZ), bx1, by1, Math.max(bz1, capZ)];
  return { vertices: V, triangles: tris, bbox, closed: true };
}

// the query VARIANT for a mode: a closed mesh is its own solid; an open
// surface answers below/above through its closures. Cached per layer.
export async function meshVariant(meshL, variant) {
  const m = await solidOrientedMesh(meshL);
  if (!m) return null;
  if (variant === 'solid' || m.closed) return m;           // closed meshes ignore below/above (inside covers it)
  meshL._variants = meshL._variants || {};
  if (!meshL._variants[variant]) meshL._variants[variant] = surfaceClosure(m, variant);
  return meshL._variants[variant];
}

// GPU winding is the default; a user can force the worker CPU path (slower, but it
// can't trip the GPU driver watchdog) when a device is flaky on a huge solid.
export let _windingGpu = (() => { try { return localStorage.getItem('micro.windingCpu') !== '1'; } catch { return true; } })();

export function setWindingGpu(on) {
  _windingGpu = !!on;
  try { localStorage.setItem('micro.windingCpu', on ? '0' : '1'); } catch { /* private */ }
  for (const L of S.layers) {                                // drop cached engines so the next run uses the chosen backend
    if (L._windingEngine && L._windingEngine.terminate) L._windingEngine.terminate();
    if (L._peelEngine && L._peelEngine.terminate) L._peelEngine.terminate();
    L._windingEngine = null; L._windingMeshes = null; L._peelEngine = null; L._peelMeshes = null;
  }
  $('#meta').textContent = `winding: ${on ? 'GPU' : 'CPU (worker)'} for the next solid query`;
}

// the cached @gcu/winding engine per mesh layer: a Web Worker when the environment
// allows (WebGPU inside it when present, unless CPU is forced), silent main-thread
// CPU fallback otherwise (file:// blocks blob workers)
export async function meshWinding(meshL, variant = 'solid', lat = null) {
  const m = lat ? lat.m : await meshVariant(meshL, variant);
  if (!m) return null;
  if (!meshL._windingEngine) {
    let W = null;
    // a sub-blocked model's box list spreads over several workers (hardwareConcurrency − 1, at most 8;
    // __boxWorkers: a smoke's override — 1 = the one-worker reference)
    const hc = (typeof navigator !== 'undefined' && navigator.hardwareConcurrency) || 4;
    const boxWorkers = window.__boxWorkers || Math.max(1, Math.min(8, hc - 1));
    try { W = await Winding.create({ worker: true, gpu: _windingGpu, boxWorkers }); }
    catch { W = await Winding.create({}); }
    meshL._windingEngine = W;
    meshL._windingMeshes = new Set();
  }
  const name = lat ? lat.name : variant;
  if (!meshL._windingMeshes.has(name)) {
    // a LATTICE-frame copy (rotated model) is already small numbers about block 0 — no frame
    meshL._windingEngine.setMesh(m.vertices, m.triangles, lat ? { name } : { frame: S.frame, name });
    meshL._windingMeshes.add(name);
  }
  return meshL._windingEngine;
}

// the cached @gcu/peel engine per mesh layer — the fast depth-peel path for a clean
// closed solid on a regular grid (one ray per column, exact along z). Honors the same
// GPU/CPU toggle as winding; silent CPU fallback if the worker/GPU can't start.
export async function meshPeel(meshL, lat = null) {
  const m = lat ? lat.m : await meshVariant(meshL, 'solid');
  if (!m) return null;
  if (!meshL._peelEngine) {
    let P = null;
    try { P = await Peel.create({ worker: true, gpu: _windingGpu }); }
    catch { P = await Peel.create({}); }
    meshL._peelEngine = P; meshL._peelMeshes = new Set();
  }
  const name = lat ? lat.name : 'solid';
  if (!meshL._peelMeshes.has(name)) {
    meshL._peelEngine.setMesh(m.vertices, m.triangles, lat ? { name } : { frame: S.frame, name });
    meshL._peelMeshes.add(name);
  }
  return meshL._peelEngine;
}

// ── ROTATED lattices: rotate the SOLID, not the model. A rotated block model is an
// axis-aligned lattice in its own frame q = Rᵀ·(p − c0), c0 = block 0's centroid
// (grid/basis.js — the basis the renderer draws with), so the mesh variant is carried
// into that frame once and the axis-aligned dense engine runs there unchanged: the
// probes it lays inside each lattice cell ARE the probes of the rotated block. A
// surface closure is built in WORLD first (its skirt walls are world-vertical) and
// only then rotated. Cached per (mesh variant, basis); the name carries a generation
// so an engine never serves a stale copy after the source mesh is rebuilt.
let _latticeSeq = 0;
export function latticeFrameOf(grid) {
  const R = grid.rotD || (grid.rot ? Array.from(grid.rot) : [1, 0, 0, 0, 1, 0, 0, 0, 1]);   // identity: a model frame for an axis-aligned lattice
  const o = sceneOrigin(), g0 = grid.originLocal;          // hot path: the translation inline (coords.js)
  // frame-local first, then minus block 0: small numbers meet small numbers
  const toQ = (x, y, z) => {
    const ex = (x - o[0]) - g0[0], ey = (y - o[1]) - g0[1], ez = (z - o[2]) - g0[2];
    return [R[0] * ex + R[1] * ey + R[2] * ez, R[3] * ex + R[4] * ey + R[5] * ez, R[6] * ex + R[7] * ey + R[8] * ez];
  };
  return { R, toQ, key: R.map((v) => v.toPrecision(15)).join(',') + '@' + g0.map((v, a) => (v + o[a]).toPrecision(15)).join(',') };
}
export function latticeMesh(meshL, m, variant, lf) {
  const key = `${variant}|${lf.key}`;
  meshL._latticeMesh = meshL._latticeMesh || new Map();
  const held = meshL._latticeMesh.get(key);
  if (held && held.src === m) return held;
  const V = m.vertices, Q = new Float32Array(V.length);
  let q0 = Infinity, q1 = Infinity, q2 = Infinity, q3 = -Infinity, q4 = -Infinity, q5 = -Infinity;
  for (let i = 0; i < V.length; i += 3) {
    const q = lf.toQ(V[i], V[i + 1], V[i + 2]);
    Q[i] = q[0]; Q[i + 1] = q[1]; Q[i + 2] = q[2];
    if (q[0] < q0) q0 = q[0]; if (q[0] > q3) q3 = q[0];
    if (q[1] < q1) q1 = q[1]; if (q[1] > q4) q4 = q[1];
    if (q[2] < q2) q2 = q[2]; if (q[2] > q5) q5 = q[2];
  }
  // a rotation keeps orientation (det +1), so the signed-volume orientation carries over
  const out = { src: m, name: `${variant}@lattice${++_latticeSeq}`, m: { vertices: Q, triangles: m.triangles, bbox: [q0, q1, q2, q3, q4, q5], closed: m.closed } };
  meshL._latticeMesh.set(key, out);
  return out;
}

// dense clipped-lattice evaluation for GRID layers: the block model's lattice
// clipped to the solid's bbox (the pretest, expressed as lattice clipping —
// cells outside are 0 by definition), handed whole to winding's evaluator
// (worker + per-layer progress), then one cheap position pass maps records
// onto the lattice. Returns null when the layer has no regular grid.
// remaining-time estimate for a long winding sweep — linear extrapolation from
// elapsed × (1−f)/f; blank until there's enough progress to be meaningful.
export function etaStr(t0, frac) {
  if (!(frac > 0.03)) return '';
  const rem = ((performance.now() - t0) / 1000) * (1 - frac) / frac;
  if (!Number.isFinite(rem) || rem < 0.5) return '';
  return rem >= 90 ? ` · ~${Math.round(rem / 60)} min left` : ` · ~${Math.max(1, Math.round(rem))}s left`;
}

export let _sbActive = null;   // { W, meshL, reject } while a dense run is up

// ── the block SUPPORT a by-geometry query reads (condenser grid/support.js): the
// frame (R, rotated), the fine pitch, whether blocks carry their own size (dimQ), and
// the size columns' names (a columnar positions scan reads them). null = no blocks.
export function bySupportOf(L) {
  const doc = L && L.docs && L.docs.blockDoc, h = doc && doc.header;
  const sup = h ? supportOfHeader(h) : null;
  if (!sup) return null;
  const dc = sup.sub && h.dimCols ? h.dimCols : null;
  return { sup, sub: sup.sub, rotated: sup.frame.rotated, R: sup.frame.R, pitch: sup.lattice.pitch.map((p) => Math.abs(+p) || 1),
    sizes: dc && h.columns ? [h.columns[dc.x], h.columns[dc.y], h.columns[dc.z]] : null };
}
// one block's half extents in its LATTICE frame, from a positions chunk's dimQ (a
// sub-blocked model: size in fine steps × pitch / 2) — written into out. A chunk
// without sizes can't describe a sub-block's box: refuse rather than guess one cell.
export function chunkHalves(bs, ch, i, out) {
  if (!bs.sub) { out[0] = bs.pitch[0] / 2; out[1] = bs.pitch[1] / 2; out[2] = bs.pitch[2] / 2; return out; }
  const q = ch.dimQ;
  if (!q) throw new Error('the block sizes did not come with the positions — a sub-blocked block has no box without them');
  out[0] = (q[3 * i] || 1) * bs.pitch[0] / 2; out[1] = (q[3 * i + 1] || 1) * bs.pitch[1] / 2; out[2] = (q[3 * i + 2] || 1) * bs.pitch[2] / 2;
  return out;
}

// SUB-BLOCKED models — no lattice of whole blocks to sweep (each block its own size),
// so each block is probed in ITS OWN box: the same res³ cell-centred probes the dense
// sweep lays in a lattice cell, scaled to the block (dimQ × pitch), in the MODEL's
// frame — its lattice frame about block 0 (rotated or not: the mesh is carried there,
// as for a rotated dense sweep), so probes and mesh are small numbers whatever the
// scene's frame is (another model far away sets that one). @gcu/winding's box
// list on its worker. One pass over the blocks the mesh's bbox can touch (the
// pushdown); every other block is 0. → per-RECORD values; lookup(x, y, z, rec).
async function evalSolidPerBlock(meshL, L, bs, { mode, resolution, onProgress, variant }) {
  const doc = L.docs.blockDoc, grid = doc.grid;
  const mw = await meshVariant(meshL, variant);
  if (!mw) return null;
  const lf = latticeFrameOf(grid);
  const lat = latticeMesh(meshL, mw, variant, lf);
  const eng = await meshWinding(meshL, variant, lat);
  if (!eng) return null;
  const meshName = lat.name;
  const R = bs.R, P = bs.pitch;
  const qm = bs.sup.sizeQMax || [255, 255, 255];
  const hm = worldHalfExtent(R, qm[0] * P[0] / 2, qm[1] * P[1] / 2, qm[2] * P[2] / 2);
  const mb = mw.bbox;
  const worldBbox = [mb[0] - hm[0], mb[1] - hm[1], mb[2] - hm[2], mb[3] + hm[0], mb[4] + hm[1], mb[5] + hm[2]];
  const n = attrRowCountOf(L);
  const flag = mode === 'flag';
  const values = flag ? new Uint8Array(n) : new Float32Array(n);
  const res = flag ? [1, 1, 1] : resolution;
  const run = { W: eng, meshL, reject: null };
  const cancelled = new Promise((_, rej) => { run.reject = rej; });
  cancelled.catch(() => {});
  _sbActive = run;
  const t0 = performance.now(), tag = eng.hasWorker ? (eng.boxWorkers > 1 ? `${eng.boxWorkers} workers` : 'worker') : 'CPU';
  const h = [0, 0, 0], wh = [0, 0, 0];
  let done = 0, probed = 0;
  try {
    for await (const ch of layerPositions(L, worldBbox)) {
      // the blocks whose world box reaches the mesh's bbox: their centres in the probe frame + their halves
      const cen = new Float64Array(3 * ch.count), hal = new Float32Array(3 * ch.count), rec = new Uint32Array(ch.count);
      let k = 0;
      for (let i = 0; i < ch.count; i++) {
        const x = ch.x[i], y = ch.y[i], z = ch.z[i];
        chunkHalves(bs, ch, i, h);
        worldHalfExtent(R, h[0], h[1], h[2], wh);
        if (x + wh[0] < mb[0] || x - wh[0] > mb[3] || y + wh[1] < mb[1] || y - wh[1] > mb[4] || z + wh[2] < mb[2] || z - wh[2] > mb[5]) continue;
        const r = ch.recs ? ch.recs[i] : ch.base + i;
        if (r >= n) continue;
        const q = lf.toQ(x, y, z); cen[3 * k] = q[0]; cen[3 * k + 1] = q[1]; cen[3 * k + 2] = q[2];
        hal[3 * k] = h[0]; hal[3 * k + 1] = h[1]; hal[3 * k + 2] = h[2];
        rec[k++] = r;
      }
      if (k) {
        const out = await Promise.race([
          eng.evaluateBoxes({ centres: cen.subarray(0, 3 * k), halves: hal.subarray(0, 3 * k), count: k },
            { mode: flag ? 'flag' : 'proportion', resolution: res, threshold: 0.5, mesh: meshName }),
          cancelled,
        ]);
        const v = flag ? out.flags : out.proportions;
        for (let j = 0; j < k; j++) values[rec[j]] = v[j];
        probed += k;
      }
      done += ch.count;
      const f = n ? Math.min(1, done / n) : 1;
      if (onProgress) onProgress(f);
      $('#meta').textContent = `winding, per block: ${done.toLocaleString()} blocks read · ${probed.toLocaleString()} probed${etaStr(t0, f)} (${tag})`;
    }
  } finally { if (_sbActive === run) _sbActive = null; }
  return {
    engine: `per-block:${eng.hasWorker ? 'worker' : 'cpu'}`,
    bbox: worldBbox,
    rotated: bs.rotated,
    perRecord: true,
    probed,
    lookup(x, y, z, rec) {
      if (rec == null) throw new Error('a sub-blocked answer is per record — lookup needs the record');
      return rec < values.length ? values[rec] : 0;
    },
  };
}

export async function evalSolidOnGrid(meshL, L, { mode, resolution = [3, 3, 3], onProgress, variant = 'solid', method = 'winding' } = {}) {
  const doc = L.docs.blockDoc;
  const grid = doc && (doc.grid || (doc.header && doc.header.grid));
  if (!grid || !grid.size || !grid.count) return null;
  // a sub-blocked model (axis-aligned or rotated): each block probed in its own box —
  // the fine lattice's cell at the centroid is NOT the block (its fraction was the
  // fine cell's, and the lattice clipped to a large solid could run to billions of cells).
  // Peel casts one ray per lattice column, which a box list has none of: winding answers.
  const bs = bySupportOf(L);
  if (bs && bs.sub) return evalSolidPerBlock(meshL, L, bs, { mode, resolution, onProgress, variant });
  const rotated = !!grid.rot;
  // a VERTICAL PRISM (an extruded z-range polygon, src/extrude.js tags it) on an axis-aligned lattice
  // factorises exactly: fraction = the plan area of the block's column inside the polygon (the cell
  // clipped to it) × the block's z overlap with [z0, z1]. No winding, no sampling — exact at the edges.
  if (meshL._prism && !rotated && variant === 'solid') return prismOnGrid(meshL._prism, grid, mode);
  let usePeel = method === 'peel';
  if (usePeel && rotated) {
    // peel's OPEN-surface answer is "below along its ray"; in the lattice frame the ray
    // runs along W, which is not world-down on a tilted lattice — winding (through the
    // world-vertical skirt closure) answers that one. A closed solid peels fine.
    const sm = await solidOrientedMesh(meshL);
    if (!sm || !sm.closed) usePeel = false;
  }
  const mw = await meshVariant(meshL, usePeel ? 'solid' : variant);   // peel handles closed/open via surfaceType, no skirt closures
  if (!mw) return null;
  const lf = rotated ? latticeFrameOf(grid) : null;
  const lat = rotated ? latticeMesh(meshL, mw, usePeel ? 'peel' : variant, lf) : null;
  const m = lat ? lat.m : mw;                              // the mesh in the frame the lattice is axis-aligned in
  const eng = usePeel ? await meshPeel(meshL, lat) : await meshWinding(meshL, variant, lat);
  if (!eng) return null;
  const evalFrame = rotated ? undefined : S.frame;
  const meshName = lat ? lat.name : (usePeel ? 'solid' : variant);
  const [dx, dy, dz] = grid.size;
  const [nx, ny, nz] = grid.count;
  const corner = rotated
    ? [-dx / 2, -dy / 2, -dz / 2]                          // lattice frame: block 0's centroid IS the origin
    : localToWorld([grid.originLocal[0] - dx / 2, grid.originLocal[1] - dy / 2, grid.originLocal[2] - dz / 2]);   // world MIN corner (originLocal = block-0 CENTER, frame-local)
  // the world bbox handed back as the sweep's spatial pushdown: a rotated block reaches
  // past its centroid by its half-diagonal's world extent, so pad by that. An axis-aligned block
  // reaches past by its half-size: unpadded, a block whose CENTROID lies just outside the solid's
  // bbox while the block itself overlaps it was skipped (Parquet row groups, the positions filter)
  // and lost its partial fraction
  const R = rotated ? lf.R : [1, 0, 0, 0, 1, 0, 0, 0, 1];
  const h = [0, 1, 2].map((a) => Math.abs(R[a]) * dx / 2 + Math.abs(R[3 + a]) * dy / 2 + Math.abs(R[6 + a]) * dz / 2);
  const worldBbox = [mw.bbox[0] - h[0], mw.bbox[1] - h[1], mw.bbox[2] - h[2], mw.bbox[3] + h[0], mw.bbox[4] + h[1], mw.bbox[5] + h[2]];
  const [bx0, by0, bz0, bx1, by1, bz1] = m.bbox;
  const clip = (lo, hi, c, d, n) => [
    Math.max(0, Math.min(n - 1, Math.floor((lo - c) / d))),
    Math.max(0, Math.min(n - 1, Math.ceil((hi - c) / d) - 1)),
  ];
  const [i0, i1] = clip(bx0, bx1, corner[0], dx, nx);
  const [j0, j1] = clip(by0, by1, corner[1], dy, ny);
  // peel casts rays along Z: the ray must START outside the solid, so it needs the FULL
  // Z span (winding clips all 3 axes as a bbox pretest; peel would otherwise start the ray
  // inside the solid and mis-pair crossings). XY clip still limits which columns get a ray.
  // (Caveat: a solid extending past the model's Z floor/ceiling can't be peeled — use winding.)
  const [k0, k1] = usePeel ? [0, nz - 1] : clip(bz0, bz1, corner[2], dz, nz);
  const cnx = i1 - i0 + 1, cny = j1 - j0 + 1, cnz = k1 - k0 + 1;
  if (cnx < 1 || cny < 1 || cnz < 1) return { lookup: () => 0 };   // solid entirely off-model
  const bm = {
    origin: [corner[0] + i0 * dx, corner[1] + j0 * dy, corner[2] + k0 * dz],
    size: grid.size,
    count: [cnx, cny, cnz],
  };
  // flag = centroid membership (ONE sample/block) — winding needs no res³ grid and peel
  // is exact along its axis, so a flag is 27× cheaper than a sampled proportion. Running
  // winding flags at the [3,3,3] default was the DXGI_ERROR_DEVICE_HUNG on work-scale data.
  const res = mode === 'flag' ? [1, 1, 1] : resolution;
  const run = { W: eng, meshL, reject: null };
  _sbActive = run;
  const t0 = performance.now();
  const tag = eng.hasWorker ? (eng.hasGPU ? 'GPU' : 'CPU') : 'CPU';
  const prog2 = (f) => { if (onProgress) onProgress(f); $('#meta').textContent = `${usePeel ? 'peel' : 'winding'} sweep: ${Math.round(f * 100)}%${etaStr(t0, f)} (${tag})`; };
  let result;
  try {
    if (usePeel) {
      // peel: one ray per column, exact 1D interval along z. origin is block-0 CENTROID
      // (min corner + half); resolution is a 2D sub-grid on the XY plane (z stays exact).
      // surfaceType comes from the mesh's own topology — peel classifies an OPEN surface
      // natively (inside = BELOW it), no skirt closures; ABOVE is the complement.
      const bmPeel = { origin: [bm.origin[0] + dx / 2, bm.origin[1] + dy / 2, bm.origin[2] + dz / 2], size: grid.size, count: [cnx, cny, cnz] };
      const pres = mode === 'flag' ? [1, 1] : [Math.max(1, resolution[0] | 0), Math.max(1, resolution[1] | 0)];
      const stype = m.closed ? 'closed' : 'open';
      result = await Promise.race([
        eng.evaluate(bmPeel, { mode, axis: 'z', surfaceType: stype, maxPeels: 32, resolution: pres, frame: evalFrame, onProgress: prog2, mesh: meshName }),
        new Promise((_, rej) => { run.reject = rej; }),
      ]);
      if (result && result.overflow) $('#meta').textContent = `peel: ${result.overflow.toLocaleString()} column(s) exceeded maxPeels — some blocks may be wrong; switch to winding`;
      if (result && !m.closed && variant === 'above') {      // peel 'open' gives BELOW; ABOVE = complement
        const vv = mode === 'proportion' ? result.proportions : result.flags;
        if (mode === 'proportion') for (let z = 0; z < vv.length; z++) vv[z] = 1 - vv[z];
        else for (let z = 0; z < vv.length; z++) vv[z] = vv[z] ? 0 : 1;
      }
    } else {
      result = await Promise.race([
        eng.evaluate(bm, { mode, resolution: res, threshold: 0.5, frame: evalFrame, onProgress: prog2, mesh: meshName }),
        new Promise((_, rej) => { run.reject = rej; }),
      ]);
    }
  } finally { if (_sbActive === run) _sbActive = null; }
  const values = mode === 'proportion' ? result.proportions : result.flags;
  return {
    engine: (usePeel ? 'peel:' : '') + (eng.hasWorker ? (eng.hasGPU ? 'worker+gpu' : 'worker') : 'cpu'),
    bbox: worldBbox,                                       // world; the spatial-pushdown filter for the sweep
    rotated,
    lookup(x0, y0, z0) {
      let x = x0, y = y0, z = z0;
      if (lf) [x, y, z] = lf.toQ(x0, y0, z0);              // a world record → the lattice frame the sweep ran in
      const ii = Math.round((x - corner[0]) / dx - 0.5);
      const jj = Math.round((y - corner[1]) / dy - 0.5);
      const kk = Math.round((z - corner[2]) / dz - 0.5);
      if (ii < i0 || ii > i1 || jj < j0 || jj > j1 || kk < k0 || kk > k1) return 0;
      return values[(ii - i0) + (jj - j0) * cnx + (kk - k0) * cnx * cny];
    },
  };
}

// the vertical-prism answer on a regular lattice (see evalSolidOnGrid). prism: { features, z0, z1 }.
// flag mode: the block's centroid (in plan, and z0 ≤ z ≤ z1) — as winding's flag; proportion: exact.
export function prismOnGrid(prism, grid, mode) {
  const [dx, dy, dz] = grid.size, [nx, ny, nz] = grid.count;
  const o = sceneOrigin();                                 // hot path: the translation inline (coords.js)
  const corner = [grid.originLocal[0] - dx / 2 + o[0], grid.originLocal[1] - dy / 2 + o[1], grid.originLocal[2] - dz / 2 + o[2]];
  let bx0 = Infinity, by0 = Infinity, bx1 = -Infinity, by1 = -Infinity;
  for (const f of prism.features) { const b = featureBBoxXY(f); bx0 = Math.min(bx0, b[0]); by0 = Math.min(by0, b[1]); bx1 = Math.max(bx1, b[2]); by1 = Math.max(by1, b[3]); }
  const { z0, z1 } = prism;
  const span = (lo, hi, c, d, n) => [Math.max(0, Math.floor((lo - c) / d)), Math.min(n - 1, Math.ceil((hi - c) / d) - 1)];
  const [i0, i1] = span(bx0, bx1, corner[0], dx, nx), [j0, j1] = span(by0, by1, corner[1], dy, ny), [k0, k1] = span(z0, z1, corner[2], dz, nz);
  const worldBbox = [bx0 - dx / 2, by0 - dy / 2, z0 - dz / 2, bx1 + dx / 2, by1 + dy / 2, z1 + dz / 2];
  if (i1 < i0 || j1 < j0 || k1 < k0) return { engine: 'prism:exact', bbox: worldBbox, rotated: false, lookup: () => 0 };
  const cnx = i1 - i0 + 1, cny = j1 - j0 + 1;
  const ox = corner[0] + (i0 + 0.5) * dx, oy = corner[1] + (j0 + 0.5) * dy;
  let plan;
  if (mode === 'flag') {
    plan = new Float32Array(cnx * cny);
    for (let j = 0; j < cny; j++) for (let i = 0; i < cnx; i++) { const x = ox + i * dx, y = oy + j * dy; if (prism.features.some((f) => pointInFeatureXY(f, x, y))) plan[i + j * cnx] = 1; }
  } else plan = planCoverage(prism.features, { ox, oy, dx, dy, nx: cnx, ny: cny });
  const zf = new Float32Array(k1 - k0 + 1);
  for (let k = k0; k <= k1; k++) {
    const a = corner[2] + k * dz, b = a + dz;
    zf[k - k0] = mode === 'flag' ? (a + dz / 2 >= z0 && a + dz / 2 <= z1 ? 1 : 0) : Math.max(0, Math.min(z1, b) - Math.max(z0, a)) / dz;
  }
  return {
    engine: 'prism:exact', bbox: worldBbox, rotated: false,
    lookup(x, y, z) {
      const ii = Math.round((x - corner[0]) / dx - 0.5), jj = Math.round((y - corner[1]) / dy - 0.5), kk = Math.round((z - corner[2]) / dz - 0.5);
      if (ii < i0 || ii > i1 || jj < j0 || jj > j1 || kk < k0 || kk > k1) return 0;
      return plan[(ii - i0) + (jj - j0) * cnx] * zf[kk - k0];
    },
  };
}

export function sbCancelActive() {
  const run = _sbActive;
  if (!run) return;
  if (run.reject) run.reject(new Error('cancelled'));
  if (run.W && run.W.hasWorker) { run.W.terminate(); run.meshL._windingEngine = null; run.meshL._peelEngine = null; run.meshL._windingMeshes = null; run.meshL._peelMeshes = null; }
  _sbActive = null;
  nextSelEpoch(); _ratioEpoch++;
}

// which query variant answers a mode: solids by containment, surfaces by
// their closures ('between' runs below-of-A AND above-of-B)
export const SB_VARIANT = { inside: 'solid', outside: 'solid', below: 'below', above: 'above' };

export function solidHit(SA) {
  const [bx0, by0, bz0, bx1, by1, bz1] = SA.bbox;
  return (x, y, z) =>
    x >= bx0 && x <= bx1 && y >= by0 && y <= by1 && z >= bz0 && z <= bz1
    && Math.abs(windingBVH(x, y, z, SA.vertices, SA.triangles, SA.nodes, SA.triIndices)) >= 0.5;
}

// stream world positions for an element layer — dh resolves O(1), providers
// re-stream (the cold-recipe spine the volume gestures already walk)
// world 3D bbox [minX,minY,minZ,maxX,maxY,maxZ] intersects a row group's footer
// X/Y/Z stats? (no stats → keep). The spatial-pushdown test for the eval sweep.
export let _pqPosSkipped = 0;

export function pqGroupBboxIntersects(rg, coordNames, bb) {
  const [xN, yN, zN] = coordNames;
  const rx = rg.columns[xN], ry = rg.columns[yN], rz = rg.columns[zN];
  if (!rx || !ry || !rz || typeof rx.min !== 'number') return true;
  return !(Number(rx.max) < bb[0] || Number(rx.min) > bb[3]
        || Number(ry.max) < bb[1] || Number(ry.min) > bb[4]
        || Number(rz.max) < bb[2] || Number(rz.min) > bb[5]);
}

// bbox: a SPATIAL PUSHDOWN — only for a question about what's INSIDE something.
// "Outside a solid" is every block the solid's bbox doesn't touch too, so those
// callers pass null (passing the bbox silently dropped every far-away row group
// from an outside selection / flag / fraction on Parquet models).
const POS_CHUNK = 1 << 20;

export async function* layerPositions(L, bbox = null) {
  const d = L.docs;
  const n = attrRowCountOf(L);
  // (a mesh's vertices and a drillhole set's pieces in chunks of POS_CHUNK, as a block model's come:
  // the whole lot at once was 28 bytes a record of transient peak — ~450 MB for a 16 M-vertex mesh)
  if (d.meshDoc) {                                         // the `vertices` location: the records ARE positions
    const v = await meshVertexData(L);
    if (!v) return;
    for (let r0 = 0; r0 < n; r0 += POS_CHUNK) {
      const c = Math.min(POS_CHUNK, n - r0);
      const x = new Float64Array(c), y = new Float64Array(c), z = new Float64Array(c), recs = new Uint32Array(c);
      for (let i = 0; i < c; i++) { const r = r0 + i; x[i] = v.vertices[r * 3]; y[i] = v.vertices[r * 3 + 1]; z[i] = v.vertices[r * 3 + 2]; recs[i] = r; }
      yield { x, y, z, recs, base: r0, count: c };
    }
    return;
  }
  if (d.dhDoc && d.dhDoc.recordPosition) {
    for (let r0 = 0; r0 < n; r0 += POS_CHUNK) {
      const c = Math.min(POS_CHUNK, n - r0);
      const x = new Float64Array(c), y = new Float64Array(c), z = new Float64Array(c), recs = new Uint32Array(c);
      let count = 0;
      for (let r = r0; r < r0 + c; r++) {
        const pos = d.dhDoc.recordPosition(r);
        if (pos) { x[count] = pos[0]; y[count] = pos[1]; z[count] = pos[2]; recs[count] = r; count++; }
      }
      if (count) yield { x, y, z, recs, base: r0, count };
    }
    return;
  }
  if (canScanColumnar(L)) {
    // the COLUMNAR engine (src/colscan.js): the coordinates of each row group (or .dm page run) read
    // on the worker pool (or on the page where workers can't start), handed over
    // in group order with backpressure — a slow consumer (the per-point winding
    // fallback) holds a few groups, never the model. Spatial pushdown: a Morton-
    // sorted parquet has tight per-group bboxes, so a solid's bbox skips the groups
    // it can't touch (never read). Records without finite coordinates aren't
    // positions (they were read as 0,0,0 — inside or outside a solid at the origin).
    const P = d.blockDoc.parquet, hh = layerTableHeader(L), mm = hh.mapping;
    const coordNames = P ? P.coordNames : [hh.columns[mm.x], hh.columns[mm.y], hh.columns[mm.z]];
    // a sub-blocked model's positions come with each block's size in fine steps (dimQ)
    const bs = bySupportOf(L), sizes = bs && bs.sub && bs.sizes ? bs.sizes : null;
    const ac = new AbortController(), queue = [];
    let wake = null, finished = false, failure = null, skipped = 0;
    const poke = () => { if (wake) { const w = wake; wake = null; w(); } };
    scanColumnar(L, { kernel: 'positions', params: { coords: coordNames, ...(sizes ? { sizes, pitch: bs.pitch } : {}) }, exprs: [], extraCols: sizes ? [...coordNames, ...sizes] : coordNames, signal: ac.signal,
      skipGroup: (g, rg) => { const sk = !!bbox && !!P && !P.place && !pqGroupBboxIntersects(rg, P.coordNames, bbox); if (sk) skipped++; return sk; },   // footer bboxes: Parquet (a PLACED one's footer is the file's frame — not used)
      keepZone: bbox ? zoneKeeper(L, { bbox }) : null,     // a CSV's zone bboxes
      onPart: (g, part, start) => new Promise((taken) => { if (ac.signal.aborted) { taken(); return; } queue.push({ part, start, taken }); poke(); }) })
      .then(() => { finished = true; poke(); }, (e) => { failure = e; poke(); });
    try {
      for (;;) {
        if (queue.length) {
          const { part, start, taken } = queue.shift();
          const recs = new Uint32Array(part.rec.length);
          for (let i = 0; i < recs.length; i++) recs[i] = start + part.rec[i];
          yield { x: part.x, y: part.y, z: part.z, recs, base: start, count: recs.length, dimQ: part.dimQ || null };
          taken();                                         // the consumer came back for more → the next group may go
          continue;
        }
        if (failure) { if (failure.name === 'AbortError') return; throw failure; }
        if (finished) { _pqPosSkipped = skipped; try { window.__pqPosSkipped = skipped; } catch { /* headless */ } return; }
        await new Promise((r) => { wake = r; });
      }
    } finally {                                            // the consumer stopped early (superseded, cancelled) → stop the workers
      if (!finished) { ac.abort(); for (const q of queue.splice(0)) q.taken(); }
    }
  }
  const streamChunks = await docPositionStream(d);         // the ONE position-stream dispatch (records.js) — world, a rotated .dm's included
  if (!streamChunks) return;
  for await (const rc2 of streamChunks({ chunkPoints: 1 << 18 })) {
    yield { x: rc2.x, y: rc2.y, z: rc2.z, recs: rc2.recIdx || null, base: rc2.recStart || 0, count: rc2.count, dimQ: rc2.dimQ || null };
  }
}

// ── gridded surfaces (§7.1 → §17): a 2D grid IS a single-valued heightfield,
// so flag/ratio against it needs NO BVH and NO worker — a bilinear world
// sample per block, footprint-averaged, is the integral of the surface over
// the block and converges fast. O(1) per record: a 2M model in seconds. ──
// (surfaceFromGrid lives in src/grid-ops.js)
export function gridSurfaceOf(gridL) { return surfaceFromGrid(gridL.docs.gridDoc.grid); }

// XY world bbox [minX, minY, maxX, maxY] over a set of layers
export function targetsXYBbox(list) {
  let u = null;
  for (const L of list) { const b = layerWorldBbox(L); if (!b) continue; const w = [b[0], b[1], b[3], b[4]]; if (!u) u = w; else { if (w[0] < u[0]) u[0] = w[0]; if (w[1] < u[1]) u[1] = w[1]; if (w[2] > u[2]) u[2] = w[2]; if (w[3] > u[3]) u[3] = w[3]; } }
  return u;
}

// the grid used for EVALUATION: a display grid decoded from an overview is
// coarse, so decode the FULL-RES window covering the targets (only the
// overlapping tiles) — accurate flag/ratio without decoding the whole DEM
export async function residentGridForEval(gridL, bbox4) {
  const gd = gridL.docs.gridDoc;
  if (!gd || !gd.source || !gd.source.g || gd.fullRes || !bbox4) return gd.grid;
  try {
    // a ROTATED / placed grid's source is windowed in its OWN frame (the world box's corners
    // taken there); the window carries the same placement, so its samplers work in world
    const pl = gd.grid.place || null;
    const win = windowForWorldBbox(gd.source.g, 0, pl ? worldBbox4ToGridLocal(gd.grid, bbox4) : bbox4, 2);
    if (win.width <= 0 || win.height <= 0) return gd.grid;
    $('#meta').textContent = `${gridL.label || gridL.name} — reading full-res window ${win.width}×${win.height}…`;
    // the BAND is part of what is being evaluated: this is the sole eval path
    // for every by-surface query and surface-extend, and omitting it sampled
    // band 0's elevations whenever the user had picked another band
    const w = await gridWindowFromGTiff(gd.source.g, 0, win, gd.source.band || 0);
    if (pl) w.place = pl;
    return w;
  } catch (e) {
    // degrading to the DISPLAY grid changes the answer's resolution — say so
    // rather than silently serving coarse numbers (the display grid may be a
    // decimated overview on a big COG)
    if (!gd.fullRes) $('#meta').textContent = `${gridL.label || gridL.name} — full-res read failed (${e.message}); using the display grid`;
    return gd.grid;
  }
}

// fraction of a block column [z−hz, z+hz] that lies BELOW the surface, averaged
// over an rx×ry plan sub-sample of the footprint (±hx,±hy). hz=0 (points) → a
// step. NaN = footprint entirely off-grid (leave the record untouched).
export function gridFracBelow(surf, x, y, z, hx, hy, hz, rx, ry) {
  let sum = 0, n = 0;
  for (let a = 0; a < rx; a++) {
    const sx = rx === 1 ? x : x - hx + (2 * hx) * (a + 0.5) / rx;
    for (let b = 0; b < ry; b++) {
      const sy = ry === 1 ? y : y - hy + (2 * hy) * (b + 0.5) / ry;
      const zs = surf.sampleZ(sx, sy);
      if (Number.isNaN(zs)) continue;
      sum += hz > 0 ? Math.max(0, Math.min(1, (zs - (z - hz)) / (2 * hz))) : (z < zs ? 1 : 0);
      n++;
    }
  }
  return n ? sum / n : NaN;
}

// per-record classifier: { hit, frac } for below / above / between (below A ∧
// above B). frac is the proportion for the ratio column.
export function gridClassify(surfA, surfB, mode, hx, hy, hz, rx, ry) {
  return (x, y, z) => {
    const pA = gridFracBelow(surfA, x, y, z, hx, hy, hz, rx, ry);
    if (Number.isNaN(pA)) return { hit: false, frac: NaN };
    if (mode === 'below') return { hit: pA >= 0.5, frac: pA };
    if (mode === 'above') return { hit: (1 - pA) >= 0.5, frac: 1 - pA };
    const pbB = gridFracBelow(surfB, x, y, z, hx, hy, hz, rx, ry);   // between
    if (Number.isNaN(pbB)) return { hit: false, frac: NaN };
    const pAboveB = 1 - pbB;
    return { hit: pA >= 0.5 && pAboveB >= 0.5, frac: Math.max(0, pA + pAboveB - 1) };
  };
}

// a block model on a ROTATED lattice: its boxes aren't axis-aligned, so the axis-box
// footprint sampler doesn't describe them (gridClassifyRotated does; the dense solid
// engine runs in the lattice frame — see latticeMesh)
export function rotatedModel(L) {
  const bs = bySupportOf(L);
  return !!(bs && bs.rotated);
}
// the probe counts select / flag by surface use: a 2×2 plan footprint (and z analytic) on a
// block, 2×2×2 on a rotated block, a step at the centroid for points
export function gridSelectRes(L) {
  const bs = bySupportOf(L);
  if (!bs) return [1, 1, 1];
  return bs.rotated ? [2, 2, 2] : [2, 2, 1];
}
// a REGULAR block's half extents in its lattice frame (a sub-blocked block's come per
// record — chunkHalves); [0, 0, 0] without blocks (points: a step at the centroid)
export function blockHalfExtents(L) {
  const bs = bySupportOf(L);
  return bs ? bs.pitch.map((p) => p / 2) : [0, 0, 0];
}

// a gridded surface against a ROTATED block: the heightfield is NOT rotated with the
// model (it is world z over world x,y), so the block's PROBES are rotated into world
// instead — rx×ry×rz cell-centred probes in the lattice frame, each carried by R to a
// world point and compared with the surface sampled at that point's own x,y. The
// axis-aligned path integrates z analytically down a vertical column; a tilted block
// has no vertical column, so z is probed too. 'between' is tested per probe (below A
// AND above B), exact for crossing surfaces where the column formula is conservative.
// The block's half extents (lattice frame) come per call — a sub-block's own — or
// default to size / 2.
export function gridClassifyRotated(surfA, surfB, mode, R, size, rx, ry, rz) {
  const np = rx * ry * rz, ux = new Float64Array(np), uy = new Float64Array(np), uz = new Float64Array(np);
  let p = 0;
  for (let c = 0; c < rz; c++) for (let b = 0; b < ry; b++) for (let a = 0; a < rx; a++, p++) {
    ux[p] = (2 * a + 1) / rx - 1; uy[p] = (2 * b + 1) / ry - 1; uz[p] = (2 * c + 1) / rz - 1;   // unit offsets, ×half
  }
  const d0 = size[0] / 2, d1 = size[1] / 2, d2 = size[2] / 2;
  return (x, y, z, hx = d0, hy = d1, hz = d2) => {
    let n = 0, ins = 0;
    for (let q = 0; q < np; q++) {
      const u = hx * ux[q], v = hy * uy[q], w = hz * uz[q];
      const px = x + R[0] * u + R[3] * v + R[6] * w, py = y + R[1] * u + R[4] * v + R[7] * w, pz = z + R[2] * u + R[5] * v + R[8] * w;
      const zA = surfA.sampleZ(px, py);
      if (Number.isNaN(zA)) continue;
      let hit;
      if (mode === 'between') {
        const zB = surfB.sampleZ(px, py);
        if (Number.isNaN(zB)) continue;
        hit = pz < zA && !(pz < zB);
      } else hit = mode === 'below' ? pz < zA : !(pz < zA);
      n++; if (hit) ins++;
    }
    if (!n) return { hit: false, frac: NaN };
    const frac = ins / n;
    return { hit: frac >= 0.5, frac };
  };
}

// the per-record classifier for one target layer: the rotated probe set on a rotated
// lattice, the column integral otherwise. res = [rx, ry, rz]; rz is used only on a
// rotated lattice (a z resolution of 1 there — the axis-aligned default, where z is
// analytic — becomes max(rx, ry), so the default probes a tilted block in 3D too).
// → cls(x, y, z, hx?, hy?, hz?): a SUB-BLOCKED model's blocks each give their own
// half extents (lattice frame — chunkHalves / halfAt); a regular model's default.
export function blockGridClassifier(L, surfA, surfB, mode, res) {
  const bs = bySupportOf(L);
  const need = (hx) => { if (bs && bs.sub && hx === undefined) throw new Error('a sub-blocked block has no box without its size'); };
  if (bs && bs.rotated) {
    const rz = res[2] > 1 ? res[2] : Math.max(res[0], res[1]);
    const cls = gridClassifyRotated(surfA, surfB, mode, bs.R, bs.pitch, res[0], res[1], rz);
    return bs.sub ? (x, y, z, hx, hy, hz) => { need(hx); return cls(x, y, z, hx, hy, hz); } : cls;
  }
  const [h0, h1, h2] = blockHalfExtents(L);
  if (!(bs && bs.sub)) return gridClassify(surfA, surfB, mode, h0, h1, h2, res[0], res[1]);
  return (x, y, z, hx, hy, hz) => { need(hx); return gridClassify(surfA, surfB, mode, hx, hy, hz, res[0], res[1])(x, y, z); };
}
// the classifier applied over a positions chunk: a sub-block's own box, else the layer's
export function chunkClassify(bs, cls) {
  if (!(bs && bs.sub)) return (ch, i) => cls(ch.x[i], ch.y[i], ch.z[i]);
  const h = [0, 0, 0];
  return (ch, i) => { chunkHalves(bs, ch, i, h); return cls(ch.x[i], ch.y[i], ch.z[i], h[0], h[1], h[2]); };
}

export async function selectByGridSurface(gridL, { mode = 'below', meshB = null, targets = null, combine = 'replace', onProgress = null } = {}) {
  const epoch = nextSelEpoch();
  if (combine === 'replace') clearSelection({ silent: true });
  const v = combine === 'subtract' ? 0 : 1;
  const Ls = targets || onScreenData((L) => hasRecords(L) && !L.docs.gridDoc);   // what's on screen (a hidden group hides its layers)
  const bbox4 = targetsXYBbox(Ls);
  const surfA = surfaceFromGrid(await residentGridForEval(gridL, bbox4));
  const surfB = mode === 'between' && meshB && meshB.docs.gridDoc ? surfaceFromGrid(await residentGridForEval(meshB, bbox4)) : null;
  if (mode === 'between' && !surfB) { $('#meta').textContent = 'select by surface: between needs a second grid'; return; }
  for (let li = 0; li < Ls.length; li++) {
    const L = Ls[li];
    const n = attrRowCountOf(L);
    if (!n || L.kind === 'mesh' || L.docs.gridDoc) continue;
    if (!L._selMask || L._selMask.length !== n) L._selMask = new Uint8Array(n);
    const m = L._selMask;
    const cls = chunkClassify(bySupportOf(L), blockGridClassifier(L, surfA, surfB, mode, gridSelectRes(L)));
    let done = 0;
    $('#meta').textContent = `select by surface: sampling ${L.label || L.name}…`;
    try {
      for await (const ch of layerPositions(L)) {
        if (epoch !== selEpoch()) return;
        for (let i = 0; i < ch.count; i++) {
          if (cls(ch, i).hit) { const r = ch.recs ? ch.recs[i] : ch.base + i; if (r < n) m[r] = v; }
          if ((i & 0x3FFF) === 0x3FFF) { if (onProgress) onProgress((li + (done + i) / n) / Ls.length, `sampling · ${L.label || L.name}`); await new Promise((r2) => setTimeout(r2)); if (epoch !== selEpoch()) return; }
        }
        done += ch.count;
        if (onProgress) onProgress((li + Math.min(1, done / n)) / Ls.length, `sampling · ${L.label || L.name}`);
        await new Promise((r2) => setTimeout(r2));
      }
    } catch (e) { if (e.message !== 'cancelled') $('#meta').textContent = `select by surface: ${L.name} — ${e.message}`; return; }
    applyLayerSelection(L);
  }
  if (epoch !== selEpoch()) return;
  selectionStatus(); markProjectDirty(); requestRender();
}

export async function ratioByGridSurface(gridL, L, { name, res = [2, 2, 1], mode = 'below', meshB = null, onProgress = null } = {}) {
  const doc = L.docs.blockDoc;
  const grid = doc && (doc.grid || (doc.header && doc.header.grid));
  if (!grid || !grid.size) { $('#meta').textContent = 'ratio by surface: needs a regular block model'; return null; }
  const bbox4 = targetsXYBbox([L]);
  const surfA = surfaceFromGrid(await residentGridForEval(gridL, bbox4));
  const surfB = mode === 'between' && meshB && meshB.docs.gridDoc ? surfaceFromGrid(await residentGridForEval(meshB, bbox4)) : null;
  if (mode === 'between' && !surfB) { $('#meta').textContent = 'ratio by surface: between needs a second grid'; return null; }
  const resolution = Array.isArray(res) ? res.map((v) => Math.max(1, v | 0)) : [res, res, 1];
  const epoch = ++_ratioEpoch;
  const col = createPaintCol(L, name, 'ratio'); if (!col) return null;
  const n = attrRowCountOf(L), codes = col.codes;
  const cls = chunkClassify(bySupportOf(L), blockGridClassifier(L, surfA, surfB, mode, resolution));
  let done = 0, touched = 0;
  try {
    for await (const ch of layerPositions(L)) {
      if (epoch !== _ratioEpoch) return null;
      for (let i = 0; i < ch.count; i++) {
        const { frac } = cls(ch, i);
        if (Number.isNaN(frac) || !frac) continue;
        const r = ch.recs ? ch.recs[i] : ch.base + i;
        if (r < n) { codes[r] = Math.round(255 * frac); touched++; }
      }
      done += ch.count;
      if (onProgress) onProgress(Math.min(1, done / n), 'sampling');
      $('#meta').textContent = `ratio by surface: sampling ${done.toLocaleString()} records…`;
      await new Promise((r2) => setTimeout(r2));
    }
  } catch (e) { if (e.message !== 'cancelled') $('#meta').textContent = `ratio by surface: ${e.message}`; return null; }
  paintRecount(col); L._colStats = null; addPaintColorOptions(L);
  setLayerColorSel(L, 'paint:' + col.name);
  const t2 = _attrTables.get(L.id); if (t2 && t2.invalidate) t2.invalidate();
  $('#meta').textContent = `ratio by surface: ${touched.toLocaleString()} of ${n.toLocaleString()} blocks vs “${gridL.label || gridL.name}” → ${col.name}`;
  markProjectDirty(); requestRender();
  return col;
}

export async function flagByGridSurface(gridL, targets, { name, label = 'IN', mode = 'below', meshB = null, onProgress = null } = {}) {
  const bbox4 = targetsXYBbox(targets);
  const surfA = surfaceFromGrid(await residentGridForEval(gridL, bbox4));
  const surfB = mode === 'between' && meshB && meshB.docs.gridDoc ? surfaceFromGrid(await residentGridForEval(meshB, bbox4)) : null;
  if (mode === 'between' && !surfB) { $('#meta').textContent = 'flag by surface: between needs a second grid'; return 0; }
  const epoch = ++_ratioEpoch;
  let made = 0;
  for (let li = 0; li < targets.length; li++) {
    const L = targets[li];
    if (!layerTableHeader(L)) continue;
    const col = createPaintCol(L, name); if (!col) continue;
    const code = addPaintValue(L, col, label);
    const n = attrRowCountOf(L), codes = col.codes;
    const cls = chunkClassify(bySupportOf(L), blockGridClassifier(L, surfA, surfB, mode, gridSelectRes(L)));
    let done = 0, cnt = 0;
    $('#meta').textContent = `flag by surface: sampling ${L.label || L.name}…`;
    try {
      for await (const ch of layerPositions(L)) {
        if (epoch !== _ratioEpoch) return made;
        for (let i = 0; i < ch.count; i++) {
          if (cls(ch, i).hit) { const r = ch.recs ? ch.recs[i] : ch.base + i; if (r < n) { codes[r] = code; cnt++; } }
          if ((i & 0x3FFF) === 0x3FFF) { if (onProgress) onProgress((li + (done + i) / n) / targets.length, `sampling · ${L.label || L.name}`); await new Promise((r2) => setTimeout(r2)); if (epoch !== _ratioEpoch) return made; }
        }
        done += ch.count;
        if (onProgress) onProgress((li + Math.min(1, done / n)) / targets.length, `sampling · ${L.label || L.name}`);
        await new Promise((r2) => setTimeout(r2));
      }
    } catch (e) { if (e.message !== 'cancelled') $('#meta').textContent = `flag by surface: ${L.name} — ${e.message}`; return made; }
    paintRecount(col); L._colStats = null; addPaintColorOptions(L);
    const t2 = _attrTables.get(L.id); if (t2 && t2.invalidate) t2.invalidate();
    setLayerColorSel(L, 'paint:' + name);
    made++;
    $('#meta').textContent = `flag by surface: ${cnt.toLocaleString()} of ${n.toLocaleString()} → ${name} = ${label} · ${L.label || L.name}`;
  }
  markProjectDirty(); requestRender();
  return made;
}

export async function selectBySolid(meshL, { mode = 'inside', meshB = null, targets = null, combine = 'replace', onProgress = null, method = 'winding' } = {}) {
  if (meshL.docs.gridDoc) return selectByGridSurface(meshL, { mode, meshB, targets, combine, onProgress });
  const between = mode === 'between';
  const variant = between ? 'below' : (SB_VARIANT[mode] || 'solid');
  const want = mode !== 'outside';
  const epoch = nextSelEpoch();
  if (combine === 'replace') clearSelection({ silent: true });
  const v = combine === 'subtract' ? 0 : 1;
  const Ls = targets || onScreenData(hasRecords);
  let SA = null, SB = null;                                 // the sparse-path BVHs, built lazily
  for (let li = 0; li < Ls.length; li++) {
    const L = Ls[li];
    const n = attrRowCountOf(L);
    if (!n || L.kind === 'mesh') continue;
    if (!L._selMask || L._selMask.length !== n) L._selMask = new Uint8Array(n);
    const m = L._selMask;
    const prog = (f, label) => { if (onProgress) onProgress((li + f) / Ls.length, `${label} · ${L.label || L.name}`); };
    $('#meta').textContent = `select by solid: sweeping ${L.label || L.name}…`;
    try {
      // grid layers: the dense engine (worker + clipped lattice; a rotated lattice in its own frame) — centroids only
      const dense = L.docs.blockDoc ? await evalSolidOnGrid(meshL, L, { mode: 'flag', variant, method, onProgress: (f) => prog(f * (between ? 0.4 : 0.8), 'winding') }) : null;
      const denseB = dense && between ? await evalSolidOnGrid(meshB, L, { mode: 'flag', variant: 'above', method, onProgress: (f) => prog(0.4 + f * 0.4, 'winding B') }) : null;
      if (dense && (!between || denseB)) {
        let done = 0;
        for await (const ch of layerPositions(L, want || between ? dense.bbox : null)) {
          if (epoch !== selEpoch()) return;
          for (let i = 0; i < ch.count; i++) {
            const r = ch.recs ? ch.recs[i] : ch.base + i;
            const hitA = dense.lookup(ch.x[i], ch.y[i], ch.z[i], r) >= 1;
            const hit = between ? (hitA && denseB.lookup(ch.x[i], ch.y[i], ch.z[i], r) >= 1) : (hitA === want);
            if (hit && r < n) m[r] = v;
          }
          done += ch.count;
          prog(0.8 + 0.2 * Math.min(1, done / n), 'mapping');
          await new Promise((r2) => setTimeout(r2));
        }
      } else {
        if (!SA) SA = await meshSolidOf(meshL, variant);
        if (between && !SB) SB = await meshSolidOf(meshB, 'above');
        if (!SA || (between && !SB)) { $('#meta').textContent = 'select by solid: needs context-tier meshes'; return; }
        const inA = solidHit(SA);
        const inB = between ? solidHit(SB) : null;
        let done = 0;
        for await (const ch of layerPositions(L, want || between ? SA.bbox : null)) {
          if (epoch !== selEpoch()) return;
          for (let i = 0; i < ch.count; i++) {
            const hitA = inA(ch.x[i], ch.y[i], ch.z[i]);
            const hit = between ? (hitA && inB(ch.x[i], ch.y[i], ch.z[i])) : (hitA === want);
            if (hit) {
              const r = ch.recs ? ch.recs[i] : ch.base + i;
              if (r < n) m[r] = v;
            }
            if ((i & 0x3FFF) === 0x3FFF) {                 // slice the winding loop — the UI stays live
              prog(Math.min(1, (done + i) / n), 'winding');
              await new Promise((r2) => setTimeout(r2));
              if (epoch !== selEpoch()) return;
            }
          }
          done += ch.count;
          prog(Math.min(1, done / n), 'winding');
          await new Promise((r2) => setTimeout(r2));
        }
      }
    } catch (e) { if (e.message !== 'cancelled') $('#meta').textContent = `select by solid: ${L.name} — ${e.message}`; return; }
    applyLayerSelection(L);
  }
  if (epoch !== selEpoch()) return;
  selectionStatus();
  markProjectDirty(); requestRender();
}

// fraction-inside ratio column (block grids): res³ sub-samples across each
// block's exact extent → a u8 code (code/255 ≈ 0.4 % resolution, finer than
// the sampling error). Lands on the painted-column storage, kind 'ratio' —
// filter / scan / table / export see a plain numeric column.
export let _ratioEpoch = 0;

export async function ratioBySolid(meshL, L, { name, res = 3, mode = 'inside', meshB = null, onProgress = null, method = 'winding' } = {}) {
  if (meshL.docs.gridDoc) return ratioByGridSurface(meshL, L, { name, res, mode, meshB, onProgress });
  const doc = L.docs.blockDoc;
  const grid = doc && (doc.grid || (doc.header && doc.header.grid));
  if (!grid || !grid.size) { $('#meta').textContent = 'ratio by solid: needs a regular block model'; return null; }
  const resolution = Array.isArray(res) ? res.map((v) => Math.max(1, v | 0)) : [res, res, res];
  const between = mode === 'between';
  const variant = between ? 'below' : (SB_VARIANT[mode] || 'solid');
  const epoch = ++_ratioEpoch;
  $('#meta').textContent = 'ratio by solid: winding sweep…';
  let dense, denseB = null;
  try {
    dense = await evalSolidOnGrid(meshL, L, {
      mode: 'proportion', resolution, variant, method,
      onProgress: (f) => {
        if (onProgress) onProgress(f * (between ? 0.45 : 0.85), 'winding sweep');
        $('#meta').textContent = `ratio by solid: winding sweep ${Math.round(f * 100)}%…`;
      },
    });
    if (between) denseB = await evalSolidOnGrid(meshB, L, {
      mode: 'proportion', resolution, variant: 'above', method,
      onProgress: (f) => {
        if (onProgress) onProgress(0.45 + f * 0.4, 'winding sweep B');
        $('#meta').textContent = `ratio by solid: second surface ${Math.round(f * 100)}%…`;
      },
    });
  } catch (e) { if (e.message !== 'cancelled') $('#meta').textContent = `ratio by solid: ${e.message}`; return null; }
  if (!dense || (between && !denseB)) { $('#meta').textContent = 'ratio by solid: needs context-tier meshes + a regular model'; return null; }
  if (epoch !== _ratioEpoch) return null;
  const col = createPaintCol(L, name, 'ratio');
  if (!col) return null;
  const n = attrRowCountOf(L);
  const codes = col.codes;
  let done = 0, touched = 0;
  for await (const ch of layerPositions(L, mode === 'outside' ? null : dense.bbox)) {
    if (epoch !== _ratioEpoch) return null;
    for (let i = 0; i < ch.count; i++) {
      const r = ch.recs ? ch.recs[i] : ch.base + i;
      let p2 = dense.lookup(ch.x[i], ch.y[i], ch.z[i], r);
      // between = fraction below A AND above B: exact for non-crossing
      // surfaces (probe columns are monotone), conservative when they cross
      if (between) p2 = Math.max(0, p2 + denseB.lookup(ch.x[i], ch.y[i], ch.z[i], r) - 1);
      else if (mode === 'outside') p2 = 1 - p2;
      if (!p2) continue;
      if (r < n) { codes[r] = Math.round(255 * p2); touched++; }
    }
    done += ch.count;
    if (onProgress) onProgress(0.85 + 0.15 * Math.min(1, done / n), 'mapping records');
    $('#meta').textContent = `ratio by solid: mapping ${done.toLocaleString()} records…`;
    await new Promise((r2) => setTimeout(r2));
  }
  col.lineage = mkLineage('fraction', { by: 'solid', solid: meshL.name, mode, touched }, [meshL.lineage, L.lineage]);
  paintRecount(col);
  L._colStats = null;
  addPaintColorOptions(L);
  setLayerColorSel(L, 'paint:' + col.name);                // see the result land
  const t2 = _attrTables.get(L.id); if (t2 && t2.invalidate) t2.invalidate();
  $('#meta').textContent = `ratio by solid: ${touched.toLocaleString()} of ${n.toLocaleString()} blocks touch “${meshL.label || meshL.name}” → ${col.name} (${dense.engine})`;
  markProjectDirty(); requestRender();
  return col;
}

// flag column: mark records inside (or outside) the solid// flag column: mark records inside (or outside) the solid with a value in a
// NEW painted column — one step instead of select-then-apply, and because it
// IS a painted column you can touch it up with the brush afterwards. Works
// on any table-backed layer (blocks, xyz points, drillholes).
export async function flagBySolid(meshL, targets, { name, label = 'IN', mode = 'inside', meshB = null, onProgress = null, method = 'winding' } = {}) {
  if (meshL.docs.gridDoc) return flagByGridSurface(meshL, targets, { name, label, mode, meshB, onProgress });
  const between = mode === 'between';
  const failed = [];                                       // targets that errored mid-loop → thrown after, not swallowed
  const variant = between ? 'below' : (SB_VARIANT[mode] || 'solid');
  const want = mode !== 'outside';
  const epoch = ++_ratioEpoch;
  let made = 0;
  let SA = null, SB = null;
  for (let li = 0; li < targets.length; li++) {
    const L = targets[li];
    if (!layerTableHeader(L)) continue;                    // painted columns need a table behind them
    const col = createPaintCol(L, name);
    if (!col) continue;                                    // name taken here — createPaintCol already said so
    const code = addPaintValue(L, col, label);
    const n = attrRowCountOf(L);
    const codes = col.codes;
    const prog = (f, lab) => { if (onProgress) onProgress((li + f) / targets.length, `${lab} · ${L.label || L.name}`); };
    let cnt = 0, done = 0;
    $('#meta').textContent = `flag by solid: sweeping ${L.label || L.name}…`;
    try {
      const dense = L.docs.blockDoc ? await evalSolidOnGrid(meshL, L, { mode: 'flag', variant, method, onProgress: (f) => prog(f * (between ? 0.4 : 0.8), 'winding') }) : null;
      const denseB = dense && between ? await evalSolidOnGrid(meshB, L, { mode: 'flag', variant: 'above', method, onProgress: (f) => prog(0.4 + f * 0.4, 'winding B') }) : null;
      if (epoch !== _ratioEpoch) return made;
      if (dense && (!between || denseB)) {
        for await (const ch of layerPositions(L, want || between ? dense.bbox : null)) {
          if (epoch !== _ratioEpoch) return made;
          for (let i = 0; i < ch.count; i++) {
            const r = ch.recs ? ch.recs[i] : ch.base + i;
            const hitA = dense.lookup(ch.x[i], ch.y[i], ch.z[i], r) >= 1;
            const hit = between ? (hitA && denseB.lookup(ch.x[i], ch.y[i], ch.z[i], r) >= 1) : (hitA === want);
            if (hit && r < n) { codes[r] = code; cnt++; }
          }
          done += ch.count;
          prog(0.8 + 0.2 * Math.min(1, done / n), 'mapping');
          await new Promise((r2) => setTimeout(r2));
        }
      } else {
        if (!SA) SA = await meshSolidOf(meshL, variant);
        if (between && !SB) SB = await meshSolidOf(meshB, 'above');
        if (!SA || (between && !SB)) { $('#meta').textContent = 'flag by solid: needs context-tier meshes'; return made; }
        const inA = solidHit(SA);
        const inB = between ? solidHit(SB) : null;
        for await (const ch of layerPositions(L, want || between ? SA.bbox : null)) {
          if (epoch !== _ratioEpoch) return made;
          for (let i = 0; i < ch.count; i++) {
            const hitA = inA(ch.x[i], ch.y[i], ch.z[i]);
            const hit = between ? (hitA && inB(ch.x[i], ch.y[i], ch.z[i])) : (hitA === want);
            if (hit) {
              const r = ch.recs ? ch.recs[i] : ch.base + i;
              if (r < n) { codes[r] = code; cnt++; }
            }
            if ((i & 0x3FFF) === 0x3FFF) {
              prog(Math.min(1, (done + i) / n), 'winding');
              await new Promise((r2) => setTimeout(r2));
              if (epoch !== _ratioEpoch) return made;
            }
          }
          done += ch.count;
          prog(Math.min(1, done / n), 'winding');
          await new Promise((r2) => setTimeout(r2));
        }
      }
    } catch (e) {
      if (e.message === 'cancelled') return made;
      // a real failure on ONE target used to `return made` — reporting the
      // targets flagged before it as success and silently skipping the rest.
      failed.push(`${L.name}: ${e.message}`); continue;
    }
    col.lineage = mkLineage('flag', { by: 'solid', solid: meshL.name, mode, label, inside: cnt }, [meshL.lineage, L.lineage]);
    paintRecount(col);
    L._colStats = null;
    addPaintColorOptions(L);
    const t2 = _attrTables.get(L.id); if (t2 && t2.invalidate) t2.invalidate();
    setLayerColorSel(L, 'paint:' + name);
    made++;
    $('#meta').textContent = `flag by solid: ${cnt.toLocaleString()} of ${n.toLocaleString()} inside → ${name} · filter with ${name} == "${label}"`;
  }
  markProjectDirty(); requestRender();
  if (failed.length) throw new Error(`flag by solid failed on ${failed.length} of ${targets.length} target${targets.length > 1 ? 's' : ''} — ${failed[0]}`);
  return made;
}

// ── ASSIGN DOMAINS (§7.2's payoff): one proportion field per solid, ONE
// categorical column — each block goes to the solid holding its largest
// fraction (ties → the earlier solid; nothing claims → unpainted). The
// vendor-file → coded-model loop in a single run; painted-column storage,
// so the result is brush-editable afterwards. ──
export async function assignDomains(solids, L, { name = 'DOMAIN', res = [2, 2, 2], onProgress = null } = {}) {
  const doc = L.docs.blockDoc;
  const grid = doc && (doc.grid || (doc.header && doc.header.grid));
  if (!grid || !grid.size) { $('#meta').textContent = 'assign domains: needs a regular block model'; return null; }
  const resolution = Array.isArray(res) ? res.map((v) => Math.max(1, v | 0)) : [res, res, res];
  const epoch = ++_ratioEpoch;
  const fields = [];
  for (let k = 0; k < solids.length; k++) {
    const meshL = solids[k];
    $('#meta').textContent = `assign domains: ${meshL.label || meshL.name}…`;
    let dense = null;
    try {
      dense = await evalSolidOnGrid(meshL, L, {
        mode: 'proportion', resolution, variant: 'solid',
        onProgress: (f) => { if (onProgress) onProgress((k + f) / (solids.length + 0.3), meshL.label || meshL.name); },
      });
    } catch (e) {
      if (e.message === 'cancelled') return null;
      // every sibling (selectBySolid / ratioBySolid / flagBySolid) reports this.
      // Swallowing it made a solid that FAILED indistinguishable from one that
      // legitimately claims nothing — a wrong domain coding with no indication.
      $('#meta').textContent = `assign domains: “${meshL.label || meshL.name}” failed — ${e.message}`;
      throw e;
    }
    if (epoch !== _ratioEpoch) return null;
    fields.push(dense);                                    // null = unreadable mesh → claims nothing
  }
  const col = createPaintCol(L, name);
  if (!col) return null;
  const codeOf = solids.map((meshL) => addPaintValue(L, col, (meshL.label || meshL.name).replace(/\.[^.]+$/, '')));
  const n = attrRowCountOf(L);
  const codes = col.codes;
  let done = 0, assigned = 0;
  const uBbox = fields.reduce((u, d2) => { if (!d2 || !d2.bbox) return u; if (!u) return [...d2.bbox]; for (let a = 0; a < 3; a++) { if (d2.bbox[a] < u[a]) u[a] = d2.bbox[a]; if (d2.bbox[a + 3] > u[a + 3]) u[a + 3] = d2.bbox[a + 3]; } return u; }, null);
  for await (const ch of layerPositions(L, uBbox)) {
    if (epoch !== _ratioEpoch) return null;
    for (let i = 0; i < ch.count; i++) {
      const r = ch.recs ? ch.recs[i] : ch.base + i;
      let best = 0, bi = -1;
      for (let k = 0; k < fields.length; k++) {
        if (!fields[k]) continue;
        const p2 = fields[k].lookup(ch.x[i], ch.y[i], ch.z[i], r);
        if (p2 > best) { best = p2; bi = k; }
      }
      if (bi < 0) continue;
      if (r < n) { codes[r] = codeOf[bi]; assigned++; }
    }
    done += ch.count;
    if (onProgress) onProgress((solids.length + 0.3 * Math.min(1, done / n)) / (solids.length + 0.3), 'assigning');
    $('#meta').textContent = `assign domains: assigning ${done.toLocaleString()}…`;
    await new Promise((r2) => setTimeout(r2));
  }
  paintRecount(col);
  L._colStats = null;
  addPaintColorOptions(L);
  setLayerColorSel(L, 'paint:' + col.name);
  const t2 = _attrTables.get(L.id); if (t2 && t2.invalidate) t2.invalidate();
  $('#meta').textContent = `assign domains: ${assigned.toLocaleString()} of ${n.toLocaleString()} claimed by ${solids.length} solids → ${name}`;
  markProjectDirty(); requestRender();
  return col;
}

// what's on screen, as DATA: a shown view stands for its model, and a model
// shown twice (itself + a view, or two views) is queried once — a flag column
// written per target would otherwise land on the same records twice
function onScreenData(keep) {
  const seen = new Set(), out = [];
  for (const L of S.layers) {
    if (!layerShown(L.id)) continue;
    const M = L.viewOf != null ? S.layers.find((x) => x.id === L.viewOf) : L;
    if (!M || seen.has(M.id) || !keep(M)) continue;
    seen.add(M.id); out.push(M);
  }
  return out;
}
