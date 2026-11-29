// The manual's sample files, written fresh for every shot (DOS line ends, as on the distribution disks):
//   JOINTS.CSV   a road cut: three joint sets and a scatter of odd joints, drawn from known Fisher distributions
//                (the same draw as test/settest.mjs's "three": seed 11)
//   CORE.CSV     three rows of a core log that carries the hole's direction in two columns of its own
//   CORELOG.CSV  a core log without them (the hole's direction then comes from a survey, or is typed)
//   SURVEY.CSV   a downhole survey for CORELOG.CSV
import fs from 'node:fs';
import path from 'node:path';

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

export function writeData(dir) {
  fs.mkdirSync(dir, { recursive: true });
  const put = (name, lines) => fs.writeFileSync(path.join(dir, name), lines.join('\r\n') + '\r\n');
  put('JOINTS.CSV', joints());
  put('CORE.CSV', ['hole,depth,alpha,beta,gamma,hole azimuth,hole dip,notes', 'DH1,10,60,320,,225,-45,a', 'DH1,50,45,220,20,225,-45,b', 'DH2,5,45,0,,0,-90,c']);
  put('CORELOG.CSV', ['hole,depth,alpha,beta,gamma,notes', 'DH1,10,60,320,,a', 'DH1,50,45,220,20,b', 'DH2,5,45,0,,c', 'DH1,60,,100,,no alpha']);
  put('SURVEY.CSV', ['Hole,Depth,Azimuth,Dip', 'DH1,0,225,-45', 'DH1,100,225,-45', 'DH2,0,0,-90']);
}
