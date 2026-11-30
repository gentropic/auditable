// The manual's sample files, written fresh for every shot (DOS line ends, as on the distribution disks):
//   JOINTS.CSV   a road cut: three joint sets and a scatter of odd joints, drawn from known Fisher distributions
//                (the same draw as test/settest.mjs's "three": seed 11)
//   CORE.CSV     three rows of a core log that carries the hole's direction in two columns of its own
//   CORELOG.CSV  a core log without them (the hole's direction then comes from a survey, or is typed)
//   SURVEY.CSV   a downhole survey for CORELOG.CSV
//   FAULTS.CSV   60 strike-slip faults from one stress (s1 020/05, s3 290/10, phi 0.4), 5 degrees of error
//                (test/faultgen.mjs: Wallace-Bott slip on planes drawn at random, seed 31)
//   TWOPHASE.CSV 45 normal faults and 30 thrusts, from two stresses, interleaved row by row
import fs from 'node:fs';
import path from 'node:path';
import { makeFaults, toCsv } from '../../test/faultgen.mjs';

const R = Math.PI / 180;
const pole = (dd, dip) => { const t = (dd + 180) * R, p = (90 - dip) * R; return [Math.sin(t) * Math.cos(p), Math.cos(t) * Math.cos(p), -Math.sin(p)]; };
const toPlane = (v) => { let [e, n, u] = v; if (u > 0) { e = -e; n = -n; u = -u; } return [((Math.atan2(e, n) / R) + 180 + 360) % 360, 90 - Math.asin(-u) / R]; };

function joints() {
  let seed = 11;
  const rnd = () => ((seed = (seed * 1103515245 + 12345) % 2147483648) / 2147483648);
  const fisher = (mu, kappa, m) => {
    const out = [];
    const a = Math.abs(mu[2]) < 0.9 ? [0, 0, 1] : [1, 0, 0];
    let u1 = [mu[1] * a[2] - mu[2] * a[1], mu[2] * a[0] - mu[0] * a[2], mu[0] * a[1] - mu[1] * a[0]];
    const l = Math.hypot(...u1); u1 = u1.map((x) => x / l);
    const u2 = [mu[1] * u1[2] - mu[2] * u1[1], mu[2] * u1[0] - mu[0] * u1[2], mu[0] * u1[1] - mu[1] * u1[0]];
    for (let i = 0; i < m; i++) {
      const u = rnd(), w = 1 + Math.log(u + (1 - u) * Math.exp(-2 * kappa)) / kappa, s = Math.sqrt(Math.max(0, 1 - w * w)), th = 2 * Math.PI * rnd();
      const v = [0, 1, 2].map((k) => w * mu[k] + s * (Math.cos(th) * u1[k] + Math.sin(th) * u2[k]));
      out.push(rnd() < 0.5 ? v : v.map((x) => -x));
    }
    return out;
  };
  const uniform = (m) => Array.from({ length: m }, () => { const z = 2 * rnd() - 1, t = 2 * Math.PI * rnd(), s = Math.sqrt(1 - z * z); return [s * Math.cos(t), s * Math.sin(t), z]; });
  const all = [...fisher(pole(130, 70), 40, 80), ...fisher(pole(220, 60), 25, 60), ...fisher(pole(10, 15), 60, 40), ...uniform(15)].map(toPlane);
  return ['dipdir,dip', ...all.map(([a, b]) => `${a.toFixed(0).padStart(3, '0')},${b.toFixed(0)}`)];
}

// a sound generator for the newer samples (mulberry32)
function mulberry(seed) {
  return () => { seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
}
const plane = (v) => { const [a, b] = toPlane(v); return `${a.toFixed(0).padStart(3, '0')},${b.toFixed(0)}`; };

// a fold: 80 bedding planes whose poles lie in a girdle about the axis 30 -> 090 (an open, upright fold)
function fold() {
  const r = mulberry(5), g = () => Math.sqrt(-2 * Math.log(r() + 1e-12)) * Math.cos(2 * Math.PI * r());
  const ax = [Math.cos(30 * R), 0, -Math.sin(30 * R)], e1 = [0, 1, 0];
  const e2 = [ax[1] * e1[2] - ax[2] * e1[1], ax[2] * e1[0] - ax[0] * e1[2], ax[0] * e1[1] - ax[1] * e1[0]];
  const out = ['dipdir,dip'];
  for (let i = 0; i < 80; i++) {
    const t = (r() - 0.5) * 2.2, c = g() * 6 * R;
    let v = [0, 1, 2].map((k) => Math.cos(t) * e1[k] + Math.sin(t) * e2[k] + c * ax[k]);
    const l = Math.hypot(...v); v = v.map((x) => x / l);
    out.push(plane(v));
  }
  return out;
}

// a scanline along 090 (horizontal), 30 m: set 1 square to it (poles near 090, about 1.5 m apart), set 2 at about 50
// degrees to it (poles near 140, about 2 m apart square to themselves, so further apart along the line)
function scan() {
  const r = mulberry(17), out = ['dipdir,dip,set,distance'], rows = [];
  for (const [set, dd, dip, normal] of [[1, 270, 85, 1.5], [2, 320, 88, 2.0]]) {
    const along = normal / Math.abs(Math.cos(((dd + 180) % 360 - 90) * R));
    for (let x = along * r(); x < 30; x += along * (0.6 + 0.8 * r())) {             /* (about evenly: an illustration) */
      const p = pole(dd + (r() - 0.5) * 10, Math.min(90, dip + (r() - 0.5) * 8));
      rows.push([x, `${plane(p)},${set},${x.toFixed(2)}`]);
    }
  }
  return [...out, ...rows.sort((a, b) => a[0] - b[0]).map((q) => q[1])];
}

export function writeData(dir) {
  fs.mkdirSync(dir, { recursive: true });
  const put = (name, lines) => fs.writeFileSync(path.join(dir, name), lines.join('\r\n') + '\r\n');
  put('JOINTS.CSV', joints());
  put('FOLD.CSV', fold());
  put('SCAN.CSV', scan());
  put('CORE.CSV', ['hole,depth,alpha,beta,gamma,hole azimuth,hole dip,notes', 'DH1,10,60,320,,225,-45,a', 'DH1,50,45,220,20,225,-45,b', 'DH2,5,45,0,,0,-90,c']);
  put('CORELOG.CSV', ['hole,depth,alpha,beta,gamma,notes', 'DH1,10,60,320,,a', 'DH1,50,45,220,20,b', 'DH2,5,45,0,,c', 'DH1,60,,100,,no alpha']);
  put('FAULTS.CSV', toCsv(makeFaults({ s1: [20, 5], s3: [290, 10], phi: 0.4, n: 60, err: 5, seed: 31 }).rows).trim().split(/\r?\n/));
  {
    const A = makeFaults({ s1: [0, 90], s3: [45, 0], phi: 0.5, n: 45, err: 4, seed: 32 }).rows, B = makeFaults({ s1: [135, 3], s3: [45, 87], phi: 0.3, n: 30, err: 4, seed: 33 }).rows;
    const M = [];
    for (let i = 0; i < 45; i++) { M.push(A[i]); if (i < 30) M.push(B[i]); }
    put('TWOPHASE.CSV', toCsv(M).trim().split(/\r?\n/));
  }
  put('SURVEY.CSV', ['Hole,Depth,Azimuth,Dip', 'DH1,0,225,-45', 'DH1,100,225,-45', 'DH2,0,0,-90']);
  // a Brazilian field sheet as Excel saves it ("CSV UTF-8"): a byte-order mark, ';' between fields, decimal commas,
  // headers StarStereo doesn't know -- the column-mapping dialog's example
  fs.writeFileSync(path.join(dir, 'CAMPO.CSV'), Buffer.concat([Buffer.from([0xEF, 0xBB, 0xBF]), Buffer.from(['Ponto;Rumo;Inclinação;Tipo;Observação',
    'P1;120;35,5;fratura;parede leste', 'P2;125;40;fratura;', 'P3;118;33,5;fratura;preenchida', 'P4;300;62;fratura;', 'P5;305;58;fratura;',
    'P6;212;61;foliação;xisto', 'P7;208;57;foliação;xisto', 'P8;215;64;foliação;'].join('\r\n') + '\r\n', 'utf8')]));
}
