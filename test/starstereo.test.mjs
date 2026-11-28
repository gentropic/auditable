// STARSTER (tools/starstereo) — the 1993 engine against the 2026 one. The C core (fixed point + CORDIC, no
// floating point) is compiled natively with clang and run on the same datasets as @gcu/bearing (what wuffle
// draws with): directions, both projections, the attitudes back, the orientation tensor, its eigenvalues
// and axes, Woodcock's K, the mean, and the Kamb / 1% counts on bearing's own grid. Skipped without clang.
import { describe, it, before } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { conversions, equalArea, equalAngle, statistics, densityGrid } from '../ext/bearing/index.js';
import { TOCHER } from '../tools/wuffle/src/samples.js';

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const dir = path.join(root, 'tools/starstereo');
const exe = path.join(dir, 'build', process.platform === 'win32' ? 'harness.exe' : 'harness');
const hasClang = spawnSync('clang', ['--version']).status === 0;
const Q30 = 2 ** 30, Q16 = 2 ** 16, D = Math.PI / 180;

// datasets, deterministic: a small LCG so the same numbers every run
function rng(seed) { let s = seed >>> 0; return () => ((s = (Math.imul(s, 1664525) + 1013904223) >>> 0) / 2 ** 32); }
function fisherish(n, tr, pl, spread, seed) {          // scatter round an axis, as attitudes (lines)
  const r = rng(seed), out = [];
  for (let i = 0; i < n; i++) out.push([(tr + (r() - 0.5) * spread * 2 / Math.max(0.2, Math.cos(pl * D)) + 360) % 360, Math.max(0, Math.min(90, pl + (r() - 0.5) * spread))]);
  return out;
}
function girdle(n, seed) {                              // poles along the great circle of a fold, a little scatter
  const r = rng(seed), out = [];
  for (let i = 0; i < n; i++) { const t = r() * 180; const dd = (40 + (t < 90 ? 0 : 180)) % 360; out.push([(dd + (r() - 0.5) * 8 + 360) % 360, Math.max(0, Math.min(89.9, Math.abs(90 - t) + (r() - 0.5) * 6))]); }
  return out;
}
function uniformish(n, seed) { const r = rng(seed), out = []; for (let i = 0; i < n; i++) out.push([r() * 360, Math.asin(r()) / D]); return out; }
const tocher = TOCHER.split('\n').filter((l) => /^\d/.test(l)).map((l) => l.split(',').map(Number));
// both engines read the same numbers: STARSTER reads text with three decimals, so the attitudes are rounded so
const r3 = (pairs) => pairs.map(([a, b]) => [Math.round(a * 1000) / 1000, Math.round(b * 1000) / 1000]);
const SETS = [
  ['Tocher (1979), 200 planes', 'P', tocher],
  ['a tight cluster, 500 lines', 'L', r3(fisherish(500, 130, 40, 12, 7))],
  ['a fold girdle, 800 poles', 'P', r3(girdle(800, 11))],
  ['near-uniform, 2000 lines', 'L', r3(uniformish(2000, 3))],
  ['a field season, 20 000 lines', 'L', r3(fisherish(20000, 300, 65, 25, 19))],
];
const G = 40;

const run = (kind, pairs) => JSON.parse(execFileSync(exe, ['data', kind, String(G)], { input: pairs.map(([a, b]) => `${a.toFixed(3)} ${b.toFixed(3)}`).join('\n'), maxBuffer: 1 << 28 }).toString());
const v = (a) => a.map((x) => x / Q30);
const ang = (a, b, axial = true) => { const c = Math.abs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / Math.hypot(...a) / Math.hypot(...b); return Math.acos(Math.min(1, axial ? c : c)) / D; };
const azd = (a, b) => Math.abs(((a - b) % 360 + 540) % 360 - 180);

describe('STARSTER against bearing', { skip: !hasClang && 'no clang on this machine' }, () => {
  before(() => {
    fs.mkdirSync(path.dirname(exe), { recursive: true });
    execFileSync('clang', ['-std=c89', '-pedantic', '-Wall', '-Wextra', '-Werror', '-Wno-long-long', '-O2', '-o', exe,
      path.join(dir, 'test/harness.c'), path.join(dir, 'core/stereo.c'), path.join(dir, 'core/fixmath.c')]);
  });

  it('CORDIC: sine and cosine round the circle, atan2 back, sqrt, log2', (t) => {
    const c = JSON.parse(execFileSync(exe, ['cordic']).toString());
    let e = 0, ea = 0;
    for (const [a, co, si, at] of c.rot) {
      const r = a / Q16 * D;
      e = Math.max(e, Math.abs(co / Q30 - Math.cos(r)), Math.abs(si / Q30 - Math.sin(r)));
      ea = Math.max(ea, azd(at / Q16, a / Q16));
    }
    let es = 0; for (const [x, s] of c.sqrt) es = Math.max(es, Math.abs(s / Q30 - Math.sqrt(x / Q30)));
    let el = 0; for (const [x, l] of c.log2) el = Math.max(el, Math.abs(l / Q16 - Math.log2(x / Q30)));
    t.diagnostic(`sin/cos max error ${e.toExponential(1)} · atan2 ${ea.toExponential(1)}° · sqrt ${es.toExponential(1)} · log2 ${el.toExponential(1)}`);
    assert.ok(e < 2e-8, `sin/cos ${e}`); assert.ok(ea < 1e-4, `atan2 ${ea}`); assert.ok(es < 2e-9, `sqrt ${es}`); assert.ok(el < 1e-4, `log2 ${el}`);
  });

  for (const [name, kind, pairs] of SETS) {
    it(name, (t) => {
      const s = run(kind, pairs);
      assert.equal(s.n, pairs.length);
      const bd = pairs.map(([a, b]) => (kind === 'P' ? conversions.planeToDcos(a, b) : conversions.lineToDcos(a, b)));
      // directions
      let ed = 0; s.d.forEach((d, i) => { ed = Math.max(ed, ...v(d).map((x, k) => Math.abs(x - bd[i][k]))); });
      // projections, in net units (the primitive = 1): bearing's equal-area has it at sqrt 2
      let ep = 0, ew = 0;
      s.ea.forEach((p, i) => { const q = equalArea.project(bd[i]); ep = Math.max(ep, Math.abs(p[0] / Q30 - q[0] / Math.SQRT2), Math.abs(p[1] / Q30 - q[1] / Math.SQRT2)); });
      s.wulff.forEach((p, i) => { const q = equalAngle.project(bd[i]); ew = Math.max(ew, Math.abs(p[0] / Q30 - q[0]), Math.abs(p[1] / Q30 - q[1])); });
      // attitudes back
      let eb = 0; s.back.forEach(([a, b], i) => { eb = Math.max(eb, (pairs[i][1] < 89.99 && pairs[i][1] > 0.01 ? azd(a / Q16, pairs[i][0]) * Math.sin(pairs[i][1] * D) : 0), Math.abs(b / Q16 - pairs[i][1])); });
      // the tensor and its eigen-things
      const P = statistics.principalAxes(bd), T = statistics.orientationTensor(bd);
      const eT = Math.max(...[T[0], T[1], T[2], T[4], T[5], T[8]].map((x, k) => Math.abs(x - s.T[k] / Q30)));
      const eval_ = Math.max(...P.eigenvalues.map((x, k) => Math.abs(x - s.val[k] / Q30)));
      const sep = (k) => Math.min(...P.eigenvalues.filter((_, j) => j !== k).map((x) => Math.abs(x - P.eigenvalues[k])));
      const evec = [0, 1, 2].map((k) => (sep(k) > 0.02 ? ang(v(s[`v${k + 1}`]), P.eigenvectors[k]) : null));
      // Woodcock K, the mean
      const K = s.Kinf ? Infinity : s.K / Q16;
      const eK = Number.isFinite(P.K) && Number.isFinite(K) ? Math.abs(K - P.K) / Math.max(1, Math.abs(P.K)) : (K === P.K || (!Number.isFinite(P.K) && !Number.isFinite(K)) ? 0 : 1);
      const low = bd.map((d) => (d[2] > 0 ? d.map((x) => -x) : d)), m = [0, 1, 2].map((k) => low.reduce((a, d) => a + d[k], 0) / low.length);
      const rbar = Math.hypot(...m), em = ang(v(s.mean), m), er = Math.abs(s.rbar / Q30 - rbar);
      // the counts on bearing's own grid: Kamb on the equal-area net, 1% on the equal-angle one
      const kg = densityGrid(bd, { method: 'kamb', gridSize: G, projection: 'equal-area', field: false }).grid;
      const n = pairs.length, A = 9 / (n + 9), E = n * A, sd = Math.sqrt(n * A * (1 - A));
      const pg = densityGrid(bd, { method: 'percent', areaPercent: 1, gridSize: G, projection: 'equal-angle', field: false }).grid;
      const cmp = (mine, theirs, toCount) => {
        let nodes = 0, same = 0, worst = 0, mask = 0;
        for (let k = 0; k < G * G; k++) {
          const off = Number.isNaN(theirs[k]);
          if (off || mine[k] < 0) { if (off !== (mine[k] < 0)) mask++; continue; }
          nodes++; const c = Math.round(toCount(theirs[k]));
          if (c === mine[k]) same++; worst = Math.max(worst, Math.abs(c - mine[k]));
        }
        return { nodes, same, worst, mask };
      };
      const kc = cmp(s.kamb, kg, (x) => x * sd + E), pc = cmp(s.pct, pg, (x) => x * n / 100);
      t.diagnostic(`${name}: directions ${ed.toExponential(1)} · Schmidt ${ep.toExponential(1)} · Wulff ${ew.toExponential(1)} (net radii) · back ${eb.toExponential(1)}°`);
      t.diagnostic(`  tensor ${eT.toExponential(1)} · eigenvalues ${eval_.toExponential(1)} · axes ${evec.map((x) => (x == null ? '—' : x.toFixed(4) + '°')).join(' ')} · K ${K === Infinity ? '∞' : K.toFixed(3)} (bearing ${P.K.toFixed(3)}) · mean ${em.toFixed(4)}°, R̄ ${er.toExponential(1)} · shape ${['uniform', 'cluster', 'girdle'][s.shape]}`);
      t.diagnostic(`  Kamb counts ${kc.same}/${kc.nodes} nodes identical (worst ±${kc.worst}, mask ${kc.mask}) · 1% counts ${pc.same}/${pc.nodes} (worst ±${pc.worst}, mask ${pc.mask})`);
      assert.ok(ed < 3e-7, `directions ${ed}`);                 // half an LSB of a Q16.16 angle is 1.3e-7 rad
      assert.ok(ep < 1e-6 && ew < 1e-6, `projections ${ep} ${ew}`);
      assert.ok(eb < 2e-3, `attitudes back ${eb}`);
      assert.ok(eT < 1e-7, `tensor ${eT}`);
      assert.ok(eval_ < 1e-6, `eigenvalues ${eval_}`);
      for (const x of evec) if (x != null) assert.ok(x < 0.01, `an axis ${x}°`);
      assert.ok(eK < 1e-3, `Woodcock K ${K} vs ${P.K}`);
      assert.ok(em < 0.01 && er < 1e-6, `mean ${em} ${er}`);
      assert.equal(kc.mask + pc.mask, 0, 'the same nodes on the net');
      assert.ok(kc.worst <= 1 && kc.same >= kc.nodes * 0.99, `Kamb ${JSON.stringify(kc)}`);
      assert.ok(pc.worst <= 1 && pc.same >= pc.nodes * 0.99, `1% ${JSON.stringify(pc)}`);
      assert.equal(s.shape, P.K >= 1 ? 1 : 2, 'cluster or girdle, as Woodcock says');
    });
  }
});
