// Faults made from a known stress, for the fault tests and the manual: each plane slips along the greatest shear the
// stress puts on it (Wallace 1951, Bott 1959), its sense written as a geologist would (normal/reverse by the slip's
// vertical part, dextral/sinistral when it's mostly along the strike), and a measurement error added.
//   import { makeFaults } from './faultgen.mjs';  makeFaults({ s1: [tr, pl], s3: [tr, pl], phi, n, err, seed })
// phi = (s2 - s3)/(s1 - s3). Compression positive; s1 the most compressive. Returns rows { dd, dip, tr, pl, sense }
// and the stress itself (principal axes as unit vectors, east-north-up).
const D = Math.PI / 180;
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const norm = (v) => { const l = Math.hypot(...v); return v.map((x) => x / l); };
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const line = (tr, pl) => [Math.cos(pl * D) * Math.sin(tr * D), Math.cos(pl * D) * Math.cos(tr * D), -Math.sin(pl * D)];
const toLine = (v) => { if (v[2] > 0) v = v.map((x) => -x); return [((Math.atan2(v[0], v[1]) / D) + 360) % 360, Math.asin(Math.min(1, -v[2])) / D]; };

export function makeFaults({ s1 = [0, 90], s3 = [90, 0], phi = 0.5, n = 40, err = 0, seed = 1, minShear = 0.35 } = {}) {
  let st = seed | 0;
  const rnd = () => { st = (st + 0x6D2B79F5) | 0; let t = Math.imul(st ^ (st >>> 15), 1 | st); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
  const e1 = norm(line(...s1)), e3a = norm(line(...s3));
  const e3 = norm(e3a.map((x, k) => x - e1[k] * dot(e1, e3a))), e2 = cross(e3, e1);
  const lam = [1, phi, 0];                                         // s1 s2 s3, compression positive
  const S = (v) => [0, 1, 2].map((k) => lam[0] * e1[k] * dot(e1, v) + lam[1] * e2[k] * dot(e2, v) + lam[2] * e3[k] * dot(e3, v));
  const rows = [];
  while (rows.length < n) {
    // a plane at random (its upward normal), kept when the stress shears it enough to slip
    const z = rnd(), a = rnd() * 2 * Math.PI, up = [Math.sqrt(1 - z * z) * Math.cos(a), Math.sqrt(1 - z * z) * Math.sin(a), z];
    if (up[2] < 0.05) continue;                                    // (not a vertical plane: its dip direction would be shaky)
    const t = S(up), sn = dot(t, up), tau = t.map((x, k) => x - sn * up[k]), ts = Math.hypot(...tau);
    if (ts < minShear * 0.5) continue;
    // the hanging wall (above the plane, on the up side) moves against the shear the footwall puts on it: with
    // compression positive, the traction on the hanging wall's face (normal -up) is -S(up); its shear part drives it
    let slip = norm(tau.map((x) => -x));
    // a measurement error: the line turned within the plane and out of it
    if (err) {
      const b = cross(up, slip), da = (rnd() * 2 - 1) * err * D, db = (rnd() * 2 - 1) * err * D;
      slip = norm(slip.map((x, k) => x + b[k] * da + up[k] * db));
    }
    const pole = up.map((x) => -x), dd = ((Math.atan2(-pole[0], -pole[1]) / D) + 360) % 360, dip = Math.acos(up[2]) / D;
    const strike = norm([-up[1], up[0], 0]), along = dot(strike, slip), downish = -slip[2];
    const sense = Math.abs(along) > Math.hypot(slip[0], slip[1], slip[2]) * 0.8 ? (along < 0 ? 'dextral' : 'sinistral') : downish > 0 ? 'normal' : 'reverse';
    const [tr, pl] = toLine(slip);
    rows.push({ dd: +dd.toFixed(1), dip: +dip.toFixed(1), tr: +tr.toFixed(1), pl: +pl.toFixed(1), sense });
  }
  return { rows, axes: { s1: e1, s2: e2, s3: e3 }, phi };
}
export const toCsv = (rows) => 'dip dir,dip,trend,plunge,sense\r\n' + rows.map((r) => `${r.dd},${r.dip},${r.tr},${r.pl},${r.sense}`).join('\r\n') + '\r\n';

if (process.argv[1] && process.argv[1].endsWith('faultgen.mjs')) {   // node faultgen.mjs OUT.CSV [s1tr s1pl s3tr s3pl phi n err seed]
  const [, , out, a, b, c, d, phi, n, err, seed] = process.argv;
  const { rows } = makeFaults({ s1: [+(a ?? 0), +(b ?? 90)], s3: [+(c ?? 90), +(d ?? 0)], phi: +(phi ?? 0.5), n: +(n ?? 40), err: +(err ?? 0), seed: +(seed ?? 1) });
  (await import('node:fs')).writeFileSync(out, toCsv(rows));
}
