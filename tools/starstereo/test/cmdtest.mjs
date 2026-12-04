#!/usr/bin/env node
// STAR30's command language, through scripts: `STAR30 data /RUN script /BATCH`, on a native build (as
// identity.mjs makes it), checking what each script prints and writes.
//   node tools/starstereo/test/cmdtest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { writeData } from '../docs/manual/data.mjs';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'cmdtest');
fs.rmSync(work, { recursive: true, force: true });
fs.mkdirSync(work, { recursive: true });
const dirs = ['core', 'dos'].map((d) => path.join(root, d));
const sources = dirs.flatMap((d) => fs.readdirSync(d).filter((f) => f.endsWith('.c') && f !== 'more.c').map((f) => path.join(d, f)));
const exe = path.join(work, process.platform === 'win32' ? 'star30.exe' : 'star30');
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', ...dirs.map((d) => '-I' + d), '-o', exe, ...sources], { stdio: 'inherit' });
writeData(work);

let fails = 0, n = 0;
const run = (data, script, name = 'T.SCR') => {
  fs.writeFileSync(path.join(work, name), script.trim().split('\n').map((l) => l.trim()).join('\r\n') + '\r\n');
  return execFileSync(exe, [...(data ? [data] : []), '/RUN', name, '/BATCH'], { cwd: work, encoding: 'latin1' }).replace(/\r\n/g, '\n');
};
const check = (what, ok, out) => { n++; console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}`); if (!ok) { fails++; if (out !== undefined) console.log(out.split('\n').map((l) => '        | ' + l).join('\n')); } };
const R = Math.PI / 180;
const pole = (dd, dip) => { const t = (dd + 180) * R, p = (90 - dip) * R; return [Math.sin(t) * Math.cos(p), Math.cos(t) * Math.cos(p), -Math.sin(p)]; };
const ang = (a, b) => Math.acos(Math.abs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2])) / R;

// rows typed in, listed, deleted; prefixes as STAR19 reads them
let o = run(null, `
  add 045/30 120/60 l 30->090
  list
  d 1
  n wulff
  list`);
check('add: two planes and a line', /3 added: 2 planes, 1 lines/.test(o), o);
check('list prints them', /1  plane\s+45\/30/.test(o) && /3  line\s+90\/30/.test(o), o);
check('"d 1" is del (row 1 gone); "n" is net, not new', /row 1 deleted/.test(o) && /1 planes, 1 lines/.test(o), o);

// the calculator
o = run(null, `
  angle 045/30 120/60
  angle 30->045 60->200
  meet 045/30 120/60
  apparent 090/40 045
  rake 090/40 30
  points 0,0,0 100,0,0 0,100,-50
  angle 045/30`);
const want = ang(pole(45, 30), pole(120, 60));
const line = (pl, tr) => [Math.sin(tr * R) * Math.cos(pl * R), Math.cos(tr * R) * Math.cos(pl * R), -Math.sin(pl * R)];
const wantL = ang(line(30, 45), line(60, 200));
check(`angle between two planes: ${want.toFixed(2)}`, o.includes(`angle: ${want.toFixed(2)}`), o);
check(`angle between two lines (arrows): ${wantL.toFixed(2)}`, o.includes(`angle: ${wantL.toFixed(2)}`), o);
check('meet, apparent, rake, points: each answers', o.split('\n').filter((l) => l.trim()).length >= 6, o);
check('too few inputs: says what it needs', /angle needs 2/.test(o), o);

// sets, then a report; select by an expression
o = run('JOINTS.CSV', `
  sets auto
  select set = 1
  report`);
check('sets auto: BIC chooses 3', /3\*/.test(o) && /set\s+n\s+plane/.test(o), o);
check('select by the set column', /\d+ of 195 selected/.test(o), o);
check('report: the tensor and Fisher', /orientation tensor/.test(o) && /Fisher/.test(o), o);
o = run('JOINTS.CSV', 'sets auto\ncompare set 1 2\ncompare set 1');
check('compare set 1 2: told apart at 1%', /same mean direction\?[\s\S]*different at 1%/.test(o), o);
check('compare with a value missing: explained', /compare COLUMN A B/.test(o), o);
fs.writeFileSync(path.join(work, 'SCAN.CSV'), 'dipdir,dip,set,distance\r\n' +
  [0, 2, 4, 6, 8].map((d) => `090,90,1,${d}.0`).join('\r\n') + '\r\n' + [1, 5, 9, 13].map((d) => `030,90,2,${d}.0`).join('\r\n') + '\r\n');
o = run('SCAN.CSV', 'spacing set distance 0->090\nspacing set distance');
check('spacing on a scanline: 2.00 normal for both sets, 4.00 apparent for the slanted one', /\n 1 .*2\.00\s+2\.00/.test(o) && /\n 2 .*4\.00\s+2\.00/.test(o), o);
check('spacing without its line: explained', /spacing SETCOL DISTCOL LINE/.test(o), o);
o = run('JOINTS.CSV', 'kent\nbingham\nfold');
check("kent and bingham draw their cones; fold gives its axis's cone", /Kent's mean .*95% cone/.test(o) && /Bingham's 95% cones: S1/.test(o) && /axis's 95% cone .* deg \(Bingham\)/.test(o), o);
o = run('JOINTS.CSV', 'sets kmeans 3\nsets em 9\nsets frob');
check('sets kmeans 3; sets em 9 refused; sets frob explained', /3 sets by k-means/.test(o) && /N from 1 to 6/.test(o) && /sets auto \| sets em N/.test(o), o);

// rotations, weights, the core, the blind zone
o = run('JOINTS.CSV', `
  rotate untilt 090/30
  rotate axis 30->045 60
  rotate north -21.5
  rotate sideways
  weights terzaghi 90->000 10
  weights none
  blind 000/60 15`);
check('rotate untilt, axis, north: new rows each time', (o.match(/rows into a new layer/g) || []).length === 3, o);
check('rotate with no way given: explained', /rotate axis LINE ANGLE \| untilt/.test(o), o);
check('weights terzaghi, then none', /Terzaghi weights/.test(o) && /unweighted/.test(o), o);
check('blind zone: a count', /blind zone .* planes plot in it/.test(o), o);
fs.writeFileSync(path.join(work, 'SITE.SSD'), '; StarStereo 93 document\r\n[StarStereo]\r\nversion=1\r\n\r\n[data 1]\r\ntype,dip_dir_or_trend,dip_or_plunge,label\r\nplane,45,30,a\r\n');
o = run('JOINTS.CSV', 'open SITE.SSD\nlist');
check('a .SSD given to the DOS edition: refused, saying what it is (the data shown kept)', /SITE\.SSD is a StarStereo 93 document/.test(o) && /195 planes|195 rows|\b195\b/.test(o), o);
o = run('JOINTS.CSV', 'rotate untilt 090/30\nrotate north 12\nreport\nreport save HIST.TXT');
{ const h = fs.existsSync(path.join(work, 'HIST.TXT')) ? fs.readFileSync(path.join(work, 'HIST.TXT'), 'latin1') : '(none)';
  check("a rotated layer's history in the report: every step", /[Mm]ade from its source: untilted by 090\/30; declination \+12/.test(h), h + o); }
o = run('JOINTS.CSV', 'contour modified\nreport\nreport save CONT.TXT');
{ const h = fs.existsSync(path.join(work, 'CONT.TXT')) ? fs.readFileSync(path.join(work, 'CONT.TXT'), 'latin1') : '(none)';
  check('a contoured net in the report: its method named, Kamb and Vollmer cited', /contoured by modified Kamb/.test(h) && /Kamb, W\.B\. 1959/.test(h) && /Vollmer, F\.W\. 1995/.test(h), h + o); }
o = run('CORELOG.CSV', 'core\ncore 225/45\nlist');
check('core with no direction: asks for one', /the hole's direction\?/.test(o), o);
check('core 225/45: planes made', /planes, 0 lines/.test(o) && !/alpha, beta/.test(o.split('\n').pop()), o);
o = run('CORELOG.CSV', 'core SURVEY.CSV top\nreport');
check('core from a survey, beta from the top', /orientation tensor/.test(o) || /planes/.test(o), o);

// pictures, files, scripts in scripts, quit, nonsense
o = run('JOINTS.CSV', `
  contour kamb
  pcx OUT.PCX
  eps OUT.EPS
  save SAVED.CSV
  frobnicate
  run INNER.SCR
  quit
  report`);
fs.writeFileSync(path.join(work, 'INNER.SCR'), 'net wulff\r\n');
o = run('JOINTS.CSV', fs.readFileSync(path.join(work, 'T.SCR'), 'latin1').replace(/\r/g, ''));
check('pcx, eps, save: the files are there', ['OUT.PCX', 'OUT.EPS', 'SAVED.CSV'].every((f) => fs.existsSync(path.join(work, f)) && fs.statSync(path.join(work, f)).size > 100), o);
check('an unknown command: says so', /frobnicate\? -- help lists the commands/.test(o), o);
check('quit ends the script (no report after it)', !/orientation tensor/.test(o), o);
// the words: quotes, comments, the version line
fs.copyFileSync(path.join(work, 'JOINTS.CSV'), path.join(work, 'Road Cut 3.csv'));
o = run(null, `
  open "Road Cut 3.csv"      # a name with spaces and capitals
  add 045/30 # the rest is a remark: 120/60
  list`);
check('"quoted names" keep spaces and case', /Road Cut 3\.csv: 196 planes/.test(o), o);
check('# ends the line: one plane added, not two', /1 added/.test(o), o);
fs.writeFileSync(path.join(work, 'STRICT.SCR'), 'gcs 1\r\nnet wulff\r\nn schmidt\r\n');
o = run(null, `
  run STRICT.SCR
  n wulff
  gcs 2`);
check('gcs 1: whole verbs only ("n" is refused there, pointed at)', /STRICT\.SCR line 3, col 1: "n" isn't a command \(whole words/.test(o) && /\n  n schmidt\n  \^/.test(o), o);
check('... and only there: the script that ran it may still abbreviate', (o.match(/isn't a command/g) || []).length === 1, o);
check('gcs 2: refused, saying which it speaks', /speaks GCS 1, not "2"/.test(o), o);
o = run(null, 'help');
check('help: the command list', /run SCRIPT/.test(o) && /any beginning of a command/i.test(o), o);

// faults: a conjugate pair of normal faults (Andersonian: N-S strike, 60 E and 60 W, down the dip) -- P vertical, T E-W,
// B N-S; a planes file has none (and says how to make them); "fa" is faults, "f" and "fo" still fold
fs.writeFileSync(path.join(work, 'FAULTS.CSV'), 'dip dir,dip,trend,plunge,sense\r\n090,60,090,60,normal\r\n270,60,270,60,N\r\n090,60,090,60,2\r\n270,60,270,60,normal\r\n');
o = run('FAULTS.CSV', 'faults');
check('faults: 4, all with a sense, on their planes', /4 faults \(planes with their slip lines\), 4 with a sense/.test(o) && /0\.0 degrees on average, 0\.0 at most/.test(o), o);
check('faults: the conjugate normal pair -- P vertical, T E-W, B N-S', /P\s+\d{3}\/90/.test(o) && /T\s+(090|270)\/00/.test(o) && /B\s+(000|180)\/00/.test(o), o);
o = run('FAULTS.CSV', 'fa');
check('"fa" is faults', /4 faults/.test(o), o);
o = run('FAULTS.CSV', 'f');
check('... and "f" is still fold', /pi girdle/.test(o) && !/faults/.test(o), o);
// drawn: right dihedra and the slip arrows reach the figure (an EPS); "slip off" takes the arrows away; "pt on" adds axes
o = run('FAULTS.CSV', `
  contour dihedra
  eps A.EPS
  slip off
  eps B.EPS
  slip on
  pt on
  eps C.EPS
  contour nonsense`);
{
  const rd = (f) => { try { return fs.readFileSync(path.join(work, f), 'latin1'); } catch { return ''; } };
  const strokes = (s) => (s.match(/ L\n| lineto\n/g) || []).length, A = rd('A.EPS'), B = rd('B.EPS'), C = rd('C.EPS');   // (a line's pieces: one lineto each, joined or not)
  check('contour dihedra: the legend says so in the figure', /Right dihedra/.test(A) && /100 % compression/.test(A), o);
  check('slip arrows drawn (4 faults, 6 strokes each: a 4-piece shaft, a 2-piece head), gone with "slip off"', strokes(A) === strokes(B) + 4 * 6, `${strokes(A)} vs ${strokes(B)} strokes`);
  check('"pt on": the P squares and T rings added', /rectfill/.test(C) && (C.match(/arc stroke/g) || []).length > (A.match(/arc stroke/g) || []).length, o);
  check('a contour method it doesn\'t know: says which it does', /contour kamb \| modified \| kernel \| 1% \| kalsbeek \| dihedra \| off/.test(o), o);
}

// the exponential contours and the levels typed: modified Kamb, the kernel (its kappa in the legend), levels of your
// own, filled bands -- all in the figure's legend and its strokes and fills
o = run('JOINTS.CSV', `
  contour modified
  eps M1.EPS
  contour kernel
  eps K1.EPS
  contour levels 1 3 5 7
  contour modified
  eps M2.EPS
  contour filled on
  eps M3.EPS
  contour levels 3 2 5 7
  contour levels default
  contour filled off
  eps M4.EPS`);
{
  const rd = (f) => { try { return fs.readFileSync(path.join(work, f), 'latin1'); } catch { return ''; } };
  const M1 = rd('M1.EPS'), K1 = rd('K1.EPS'), M2 = rd('M2.EPS'), M3 = rd('M3.EPS'), M4 = rd('M4.EPS');
  const fills = (s) => (s.match(/closepath fill|closepath\n/g) || []).length;   // (a polygon: its own fill, or a piece of a band filled once)
  check('contour modified: drawn, its legend "Modified Kamb (Vollmer)" at 2 4 6 8 sigma', /Modified Kamb \\\(Vollmer\\\)/.test(M1) && /\(8 sigma\)/.test(M1) && / L\n| lineto\n/.test(M1), M1.slice(0, 300));
  check('contour kernel: its kappa in the legend (cross-validated: 68 for the road cut), 1 2 4 8 times uniform', /Kernel density, kappa 68/.test(K1) && /\(8 x uniform\)/.test(K1), (K1.match(/\(Kernel[^)]*\)/) || [''])[0]);
  check('contour levels 1 3 5 7: the legend at those', /\(1 sigma\)/.test(M2) && /\(7 sigma\)/.test(M2) && !/\(8 sigma\)/.test(M2), (M2.match(/\(\d+ sigma\)/g) || []).join(' '));
  check('contour filled on: the bands filled (polygons), the lines over them', fills(M3) > 100 && fills(M2) === 0, `${fills(M3)} fills`);
  check('levels not rising: refused, saying so; "default" and "filled off": back as they were', /each above the one before/.test(o) && /\(8 sigma\)/.test(M4) && fills(M4) === 0, o);
}
// the stress inversion: faults made from a known stress (s1 vertical, s3 E-W: normal faulting) -- the regime, s3 E-W;
// "str" is stress, "st" still stats; 3 faults refused; a refit count out of range said so
{
  const { makeFaults, toCsv } = await import(new URL('./faultgen.mjs', import.meta.url).href);
  fs.writeFileSync(path.join(work, 'NORMAL.CSV'), toCsv(makeFaults({ s1: [0, 90], s3: [90, 0], phi: 0.5, n: 40, err: 3, seed: 7 }).rows));
}
o = run('NORMAL.CSV', 'str 100');
check('stress: normal faulting, s3 E-W, phi near 0.5, 100 refits', /Stress from 40 faults/.test(o) && /normal faulting \(s1 the nearest vertical\)/.test(o) &&
  /s3\s+(08\d|09\d|27\d|26\d)\/0\d/.test(o) && /phi = \(s2 - s3\)\/\(s1 - s3\) = 0\.[45]\d/.test(o) && /\(100 refits\)/.test(o) && o.split('\n').every((l) => l.length <= 72), o);
// tendency: needs a stress held; magnitudes for the slip tendency; contoured into the figure; its most below the
// greatest any plane can reach, (s1 - s3) / (2 sqrt(s1 s3)) = 0.474 for 100 and 40
o = run('NORMAL.CSV', 'tendency');
check('tendency: no stress held yet, said so', /No stress held/.test(o), o);
o = run('NORMAL.CSV', `
  stress 0
  tendency 100 40
  tendency slip
  eps TEND.EPS
  tendency 40 100`);
{
  const m = o.match(/slip tendency tau\/sn \(Morris et al\. 1996\): mean 0\.(\d\d), most 0\.(\d\d)/), eps = fs.readFileSync(path.join(work, 'TEND.EPS'), 'latin1');
  check('tendency: the report, its most below 0.474 (and near it, for faults)', m && +m[2] <= 47 && +m[2] >= 40 && /the 10 likeliest to slip:/.test(o) && o.split('\n').every((l) => l.length <= 72), o);
  check('tendency slip: contoured in the figure, with its legend', /Slip tendency/.test(eps));
  check('tendency 40 100 (s1 below s3): refused, saying what it takes', /tendency S1 S3 \[PF\]: s1 above s3/.test(o), o);
}
// the Mohr diagram: in the net's place, in the figure too; without a stress said so; "mohr off" brings the net back
o = run('NORMAL.CSV', `
  mohr on
  stress 0
  tendency 100 40 20
  eps MOHR.EPS
  mohr off
  eps NET.EPS`);
{
  const M = fs.readFileSync(path.join(work, 'MOHR.EPS'), 'latin1'), N = fs.readFileSync(path.join(work, 'NET.EPS'), 'latin1');
  check('mohr on, no stress yet: said so', /no stress held/.test(o), o);
  check('the Mohr diagram in the figure: its title, the axes, the friction line', /Mohr: s1 80, s3 20 \\\(effective\\\), phi 0\.\d\d/.test(M) && /normal stress/.test(M) && /friction 0\.6/.test(M) && !/\(N\) show/.test(M), M.slice(0, 300));
  check('"mohr off": the net again', !/normal stress/.test(N) && /\(N\) show/.test(N));
}
o = run('NORMAL.CSV', 'stress optimise');
{
  const m = o.match(/s3\s+(\d{3})\/(\d\d)/), mis = o.match(/(\d+\.\d) degrees on average/);
  check('stress optimise: the rotational optimisation -- s3 E-W, a smaller misfit than Michael\'s', /rotational optimisation, Delvaux & Sperner 2003/.test(o) &&
    m && Math.min(Math.abs(+m[1] - 90), Math.abs(+m[1] - 270)) <= 2 && +m[2] <= 2 && mis && +mis[1] < 2.3, o);
}
// phases: two stresses mixed (normal faulting and thrusting); the column "phase" saved with the data; "phases 9" refused
{
  const { makeFaults, toCsv } = await import(new URL('./faultgen.mjs', import.meta.url).href);
  const A = makeFaults({ s1: [0, 90], s3: [90, 0], phi: 0.5, n: 40, err: 3, seed: 21 }).rows, B = makeFaults({ s1: [160, 5], s3: [70, 85], phi: 0.3, n: 30, err: 3, seed: 22 }).rows;
  fs.writeFileSync(path.join(work, 'MIX2.CSV'), toCsv([...A, ...B]));
}
o = run('MIX2.CSV', `
  phases
  save PH.CSV
  phases 9`);
{
  const saved = fs.readFileSync(path.join(work, 'PH.CSV'), 'latin1').trim().split(/\r?\n/), hd = saved[0].split(','), pc = hd.indexOf('phase');
  const ph = saved.slice(1).map((l) => l.split(',')[pc]), first = ph.slice(0, 40), rest = ph.slice(40);
  check('phases: 2 stresses among 70 faults -- one normal, one thrust', /2 stresses among 70 faults/.test(o) && /\s1\s+40\s.*normal/.test(o) && /\s2\s+30\s.*thrust/.test(o), o);
  check('phases: the column "phase" saved, each population in its own', pc >= 0 && first.every((x) => x === '1') && rest.every((x) => x === '2'), ph.join(' '));
  check('"phases 9": refused, saying the range', /phases \[K\]: K stresses, 1 to 4/.test(o), o);
}
o = run('NORMAL.CSV', 'st');
check('... "st" is still stats', !/Stress from/.test(o), o);
o = run('FAULTS.CSV', 'stress 9999');
check('stress: a refit count out of range, said so', /stress \[N\]: N refits/.test(o), o);
o = run(null, `
  add 045/30 120/60
  faults`);
check('a planes file: no faults, and how to make them', /No faults here/.test(o) && /trend and plunge/.test(o), o);

// kinematic: the road cut against a slope face -- the report (in 72 columns), the mode switched without redoing it, the
// "kinematic" column saved with the data and agreeing with the counts; a mode before any analysis refused; a bad face
o = run('JOINTS.CSV', `
  kinematic planar
  kinematic 135/60 30 20 wedge
  kinematic toppling
  save KIN.CSV
  kinematic 135/95`);
{
  const saved = fs.readFileSync(path.join(work, 'KIN.CSV'), 'latin1').trim().split(/\r?\n/), hd = saved[0].split(','), kc = hd.indexOf('kinematic');
  const cells = saved.slice(1).map((l) => l.split(',')[kc] || '');
  const words = (w) => cells.filter((c) => c.split(' ').includes(w)).length;
  const m = o.match(/planar sliding\s+(\d+) of\s+(\d+) planes[\s\S]*?flexural toppling\s+(\d+) of[\s\S]*?wedge sliding\s+(\d+) of\s+(\d+) intersections[\s\S]*?on one plane only\s+(\d+)/);
  check('kinematic: a mode before any analysis refused, saying what to do', /no analysis yet: kinematic FACE first/.test(o), o);
  check('kinematic: the report -- the face, phi, the limits, the four counts', /slope face 135\/60, friction angle 30(\.0)?\n\s+lateral limits \+\/-20 for planar sliding, \+\/-30 for flexural toppling/.test(o) && !!m && m[2] === '195', o);
  check('kinematic: the report in 72 columns', o.split('\n').every((l) => l.length <= 72), o);
  check('kinematic: the column saved, its words agreeing with the counts (planar, toppling)', kc >= 0 && !!m && words('planar') === +m[1] && words('toppling') === +m[3], `${kc} ${m && m.slice(1).join(' ')} planar ${words('planar')} toppling ${words('toppling')}`);
  check('kinematic 135/95: refused, saying the form', /kinematic FACE \[PHI \[LAT \[TLAT\]\]\]/.test(o), o);
}

// rose / histogram: the road cut's strikes as a rose (both ways), its dips as a histogram -- the reports in 72 columns,
// the bins summing to what was counted; "rose off" gives the net back; a bad bin width refused
o = run('JOINTS.CSV', `
  rose
  rose dipdir 15 smooth 20 one
  histogram dip
  histogram 7
  rose 7
  rose off`);
{
  const bins = (txt) => [...txt.matchAll(/\d+-\s*\d+\s+(\d+(?:\.\d+)?)/g)].map((m) => +m[1]);
  const parts = o.split(/(?=Rose of|Histogram of)/);
  const rs = parts.find((x) => x.startsWith('Rose of the strike')), rd = parts.find((x) => x.startsWith('Rose of the dip')), hd = parts.find((x) => x.startsWith('Histogram of'));
  check('rose: strike, both ways -- each joint counted twice; Rayleigh reported', !!rs && /195 measured/.test(rs) && bins(rs).reduce((s, v) => s + v, 0) === 390 && /Rayleigh's test: Z [\d.]+, p/.test(rs), rs);
  check('rose dipdir 15 smooth 20 one: 24 bins summing to 195, the smoothed rose said', !!rd && bins(rd).length === 24 && bins(rd).reduce((s, v) => s + v, 0) === 195 && /smoothed rose: within 20 deg/.test(rd), rd);
  check('histogram dip: 9 bins summing to 195, the mean', !!hd && bins(hd).length === 9 && bins(hd).reduce((s, v) => s + v, 0) === 195 && /the mean \d+\.\d/.test(hd), hd);
  check('the reports in 72 columns', o.split('\n').every((l) => l.length <= 72), o);
  check('bins of 7: refused, both ways', (o.match(/the bins: a whole number of degrees dividing/g) || []).length === 2, o);
}

// uncertainty: the road cut with a compass +/-2, dip +/-3 -- the report in 72 columns, its lines; the same run twice the
// same (a fixed seed); a lone number refused; "uncertainty off" hides the clouds
o = run('JOINTS.CSV', `
  uncertainty 2 3 200
  uncertainty 2 3 200
  uncertainty 5
  uncertainty off`);
{
  const reps = o.split(/(?=Uncertainty from)/).filter((x) => x.startsWith('Uncertainty from')).map((x) => x.split('\n').slice(0, 12).join('\n'));
  check('uncertainty: the report (the mean, S1, alpha95, K, the drift said)', reps.length === 2 && /195 planes, each moved at random 200 times/.test(reps[0]) && /Fisher mean\s+\d{3}\/\d\d\s+95% of the draws within [\d.]+ deg/.test(reps[0]) && /alpha95\s+[\d.]+\s+moved \+\/-[\d.]+/.test(reps[0]) && /read how\nfar they move/.test(o), o);
  check('uncertainty: the same seed, the same answer', reps[0] === reps[1], reps.join('\n---\n'));
  check('uncertainty: in 72 columns; "uncertainty 5" refused', o.split('\n').every((l) => l.length <= 72) && /uncertainty AZ DIP \[DRAWS\]/.test(o), o);
}

// the report: the analyses shown, written down -- the header (program, the data's fingerprint), each account, the
// references for the methods that appear (and not the others'); an account computed before the data changed marked so;
// RTF well formed; nothing computed: refused
o = run('JOINTS.CSV', `
  report save EMPTY.TXT
  report
  kinematic 135/60
  rose
  report save R1.TXT
  report save R1.RTF
  add 045/30
  report save R2.TXT`);
{
  const t1 = fs.readFileSync(path.join(work, 'R1.TXT'), 'latin1'), r1 = fs.readFileSync(path.join(work, 'R1.RTF'), 'latin1'), t2 = fs.readFileSync(path.join(work, 'R2.TXT'), 'latin1');
  const fp = (t1.match(/fingerprint ([0-9A-F]{8})/) || [])[1];
  const e = fs.existsSync(path.join(work, 'EMPTY.TXT')) ? fs.readFileSync(path.join(work, 'EMPTY.TXT'), 'latin1') : '';
  check('report save, nothing computed yet: the statistics computed first (what report shows), and written', /Statistics\r\n-+\r\n/.test(e) && /195 rows/.test(e) && !/nothing computed yet/.test(o), o + '\n' + e.slice(0, 400));
  const o0 = run(null, 'report save NODATA.TXT', 'N.SCR');
  check('report save with no data at all: refused, and says what to do', /nothing computed yet: open data/.test(o0) && !fs.existsSync(path.join(work, 'NODATA.TXT')), o0);
  check('report: the header -- the file, the program, the data and its fingerprint, the conventions', /^Report\r\n======\r\n\r\n- JOINTS\.CSV\r\n- computed by StarStereo 3\.0 for DOS\r\n/.test(t1) && /195 rows \(195 planes, 0 lines\), fingerprint [0-9A-F]{8}/.test(t1) && /equal-area \(Schmidt\) net, lower hemisphere/.test(t1), t1.slice(0, 600));
  check('report: the three accounts, each under its heading, none marked stale', /Statistics\r\n----------\r\n\r\n(    StarStereo 3\.0\r\n    for DOS\r\n\r\n)?    JOINTS\.CSV/.test(t1) && /Kinematic analysis\r\n-+\r\n\r\n    Kinematic analysis of 195 planes/.test(t1) && /Rose diagram\r\n-+\r\n\r\n    Rose of the strike/.test(t1) && !/computed on other data/.test(t1), t1);
  check('report: the references for those methods only', /Markland, J\.T\. 1972/.test(t1) && /Woodcock, N\.H\. 1977/.test(t1) && /Zar, J\.H\. 1999/.test(t1) && !/Michael, A\.J\./.test(t1) && !/Box, G\.E\.P\./.test(t1), (t1.match(/References[\s\S]*/) || [''])[0]);
  check('report: after a row was added, the three accounts marked as computed on other data', (t2.match(/\*Computed on other data: 195 rows, fingerprint ([0-9A-F]{8}) -- not the data as it is now/g) || []).length === 3 && t2.includes(`fingerprint ${fp} -- not the data`) && /196 rows/.test(t2), t2.slice(0, 1600));
  const opens = (r1.match(/(?<!\\)\{/g) || []).length, closes = (r1.match(/(?<!\\)\}/g) || []).length;
  check('report .RTF: an RTF document, its braces balanced, the same accounts', r1.startsWith('{\\rtf1\\ansi') && opens === closes && /\\keepn Kinematic analysis\\par/.test(r1) && /\\f2\\fs18[^\n]*Kinematic analysis of 195 planes/.test(r1) && /Markland/.test(r1), `${opens} { vs ${closes} }`);
}

// fills for grey and black-and-white figures: a hatched or outlined rose / histogram exports no filled area at all (only
// lines), a solid one does; the words refused where they don't belong
o = run('JOINTS.CSV', `
  rose solid
  eps RS.EPS
  rose hatched
  eps RH.EPS
  rose outline smooth 15
  eps RO.EPS
  histogram dip hatched
  eps HH.EPS
  histogram dip outline
  eps HO.EPS
  rose sparkly`);
{
  const eps = (f) => fs.readFileSync(path.join(work, f), 'latin1');
  const fills = (t) => (t.match(/closepath fill|closepath\n|rectfill/g) || []).length;
  const panel = fills(eps('RO.EPS'));                     // (the panel's own keys: the same in every figure)
  check('rose solid: the petals filled', fills(eps('RS.EPS')) >= panel + 36, `${fills(eps('RS.EPS'))} fills vs ${panel}`);
  check('rose hatched and outline: no petal filled -- lines only (grey, black and white, a pen plotter)', fills(eps('RH.EPS')) === panel && eps('RH.EPS').length > eps('RO.EPS').length * 1.5, `${fills(eps('RH.EPS'))} vs ${panel}`);
  check('histogram hatched and outline: no bar filled', fills(eps('HH.EPS')) === fills(eps('HO.EPS')) && eps('HH.EPS').length > eps('HO.EPS').length, `${fills(eps('HH.EPS'))} ${fills(eps('HO.EPS'))}`);
  check('"rose sparkly": refused, naming the forms', /rose \[strike\|dipdir\|trend\]/.test(o), o);
}

// results as things (RESULT.H): two slopes kept side by side, the newer drawn; "results" lists them; the same slope again
// is the same result redone, not a third; notes on one go into the report under it; a result removed is gone
o = run('JOINTS.CSV', `
  kinematic 135/60
  kinematic 200/70 wedge
  kinematic 135/60
  rose
  results
  result 1 notes the face of the east wall, measured 3 June
  result 2 hide
  result 3 remove
  results
  report save RES.TXT
  result 9 show`);
{
  const lists = o.split(/(?=^ 1  )/m).filter((x) => /^ 1  /.test(x)).map((x) => x.split('\n').filter((l) => /^\s?\d+  /.test(l)));
  const rep = fs.readFileSync(path.join(work, 'RES.TXT'), 'latin1');
  check('results: two slopes and a rose -- the same slope again redone, not a third', lists.length >= 1 && lists[0].length === 3 && /Slope 135\/60\s+shown/.test(lists[0][0]) && /Slope 200\/70\s+hidden/.test(lists[0][1]) && /Rose: strike\s+shown/.test(lists[0][2]), lists.join('\n'));
  check('result N notes / hide / remove: the notes marked, the rose gone', lists.length >= 2 && lists[1].length === 2 && /Slope 135\/60.*\[notes\]/.test(lists[1][0]) && /Slope 200\/70\s+hidden/.test(lists[1][1]), lists.join('\n'));
  check('the report: the notes under their result', /\*\*Notes:\*\* the face of the east wall, measured 3 June/.test(rep) && (rep.match(/Kinematic analysis\r\n-+/g) || []).length === 2, rep.slice(0, 2000));
  check('result 9: refused, saying the form', /result N show\|hide\|remove\|report on\|off\|notes TEXT/.test(o), o);
}

// wmf: the net as a Windows metafile (placeable, its header's numbers right); an RTF report with its figures in it --
// the net after the heading, the rose after its account -- the text report without; no ~FIGn.WMF left behind
{
  o = run('JOINTS.CSV', 'contour kamb\nwmf NET.WMF\nkinematic 135/60\nrose strike\nwmf ROSE.WMF figure 2\nreport save FIG.RTF\nreport save FIG.TXT');
  const w = fs.readFileSync(path.join(work, 'NET.WMF'));
  let sum = 0; for (let k = 0; k < 10; k++) sum ^= w.readUInt16LE(2 * k);
  const words = w.readUInt32LE(22 + 6), body = (w.length - 22) / 2;
  check('wmf FILE: a placeable metafile (key, 5600 x 3920 at 720 to the inch, its checksum), its size and the end record right',
    w.readUInt32LE(0) === 0x9AC6CDD7 && w.readInt16LE(10) === 5600 && w.readInt16LE(12) === 3920 && w.readUInt16LE(14) === 720 && w.readUInt16LE(20) === sum
    && w.readUInt16LE(22) === 1 && w.readUInt16LE(24) === 9 && words === body && w.readUInt32LE(w.length - 6) === 3 && w.readUInt16LE(w.length - 2) === 0
    && /Rose: strike is in ROSE\.WMF/.test(o), `${w.length} bytes, header says ${words} words of ${body}; ${o.slice(-300)}`);
  const r = fs.readFileSync(path.join(work, 'FIG.RTF'), 'latin1'), t = fs.readFileSync(path.join(work, 'FIG.TXT'), 'latin1');
  const picts = r.match(/\{\\pict\\wmetafile8/g) || [];
  check('report save FILE.RTF: the figures in it (the net before the accounts, the rose after its own), the text report none, no ~FIG files left',
    picts.length === 2 && r.indexOf('Figure 1: the net') < r.indexOf('Kinematic analysis') && r.indexOf('Figure 2: Rose: strike') > r.indexOf('Rose diagram')
    && !/FIG\d|\.WMF/.test(t) && !fs.readdirSync(work).some((f) => /^~FIG/i.test(f)), `${picts.length} pictures`);
}

// rtf IN [OUT]: the text report (Markdown) made into RTF -- by the command, and by STAR30 /RTF (no screen, no data)
{
  o = run(null, 'rtf RES.TXT RES.RTF\nrtf NOPE.TXT');
  const r = fs.existsSync(path.join(work, 'RES.RTF')) ? fs.readFileSync(path.join(work, 'RES.RTF'), 'latin1') : '';
  check('rtf IN OUT: the saved report as RTF, said so; a file not there refused', /made RES\.RTF from RES\.TXT/.test(o) && /can't read NOPE\.TXT/.test(o)
    && r.startsWith('{\\rtf1') && /\\keepn Kinematic analysis\\par/.test(r) && /\\b Notes:\\b0  the face of the east wall/.test(r), o);
  const said = execFileSync(exe, ['/RTF', 'RES.TXT'], { cwd: work, encoding: 'latin1' });
  let failed = '';
  try { execFileSync(exe, ['/RTF', 'NOPE.TXT'], { cwd: work, encoding: 'latin1' }); } catch (e) { failed = `exit ${e.status}: ${e.stdout}`; }
  check('STAR30 /RTF IN: IN with .RTF, said so, exit 0; a file not there: exit 1, said why',
    /made RES\.RTF from RES\.TXT/.test(said) && /exit 1: STAR30: can't read NOPE\.TXT/.test(failed), said + failed);
}

// a result left out of the report: not in it, its references with it, the report saying how many were left out; the
// listing marks it; back in, it's there again
o = run('JOINTS.CSV', `
  kinematic 135/60
  rose
  result 1 report off
  results
  report save OUT1.TXT
  result 1 report on
  report save OUT2.TXT`);
{
  const r1 = fs.readFileSync(path.join(work, 'OUT1.TXT'), 'latin1'), r2 = fs.readFileSync(path.join(work, 'OUT2.TXT'), 'latin1');
  check('result N report off: listed as left out', /Slope 135\/60.*\[not in the report\]/.test(o), o);
  check('left out: not in the report, nor its references; the report says one was left out',
    !/Kinematic analysis/.test(r1) && !/Markland/.test(r1) && /Rose diagram/.test(r1) && /\(1 result left out of this report\.\)/.test(r1), r1.slice(0, 1500));
  check('report on: back in, the slope before the rose (as made)', /Kinematic analysis[\s\S]*Rose diagram/.test(r2) && !/left out/.test(r2), r2.slice(0, 1500));
}

// the figures, numbered -- the net, then each chart, then the Mohr diagram -- and each exported by its number, drawn
// for the file alone; a number that isn't one, refused
o = run('JOINTS.CSV', `
  rose strike
  histogram dip
  figures
  eps F1.EPS figure 1
  eps F2.EPS figure 2
  pdf F3.PDF figure 3
  eps FX.EPS figure 9
  eps PLAIN.EPS`);
{
  const rd = (f) => fs.existsSync(path.join(work, f)) ? fs.readFileSync(path.join(work, f), 'latin1') : '';
  const f1 = rd('F1.EPS'), f2 = rd('F2.EPS'), f3 = rd('F3.PDF'), plain = rd('PLAIN.EPS');
  check('figures: the net, the rose, the histogram, numbered', /^ 1  the net\n 2  Rose: strike\s*(\(shown\))?\n 3  Histogram: dip/m.test(o), o);
  check('figure 1: the net alone, though a chart is in its place', f1.length > 0 && /lower hemisphere/.test(f1) && !/Rose: strike|Histogram: dip/.test(f1), f1.slice(0, 300));
  check('figure 2: the rose (not the histogram shown)', /Rose: strike/.test(f2) && !/Histogram: dip/.test(f2), f2.slice(0, 300));
  check('figure 3 as PDF: the histogram', f3.startsWith('%PDF') && f3.length > 1000, f3.slice(0, 100));
  check('figure 9: refused, saying how to number them', /no figure 9: "figures" numbers them/.test(o), o);
  check('eps FILE alone: the figure shown, as before (the histogram, the last chart)', /Histogram: dip/.test(plain), plain.slice(0, 300));
}

// a Brazilian (or European) spreadsheet's CSV -- Excel's "CSV UTF-8": a byte-order mark, ';' between fields, ',' as the
// decimal mark, a degree sign after a value -- reads as the same readings written the usual way: the same statistics
{
  const rows = [[120, 35.5, 'J1'], [125.25, 40, 'J2'], [118, 33.75, 'J3'], [300.5, 62, 'J4'], [305, 58.25, 'J5'], [298, 61, 'J6']];
  fs.writeFileSync(path.join(work, 'PLAIN.CSV'), 'dip direction,dip,label\r\n' + rows.map((r) => r.join(',')).join('\r\n') + '\r\n');
  fs.writeFileSync(path.join(work, 'BR.CSV'), Buffer.concat([Buffer.from([0xEF, 0xBB, 0xBF]), Buffer.from(
    '# exported from the field sheet, comment lines skipped whole\r\ndireção do mergulho;mergulho °;rótulo\r\n# a remark between rows\r\n' + rows.map((r) => `${String(r[0]).replace('.', ',')}°;${String(r[1]).replace('.', ',')};${r[2]}`).join('\r\n') + '\r\n', 'utf8')]));
  const stats = (f) => run(f, 'report').split('\n').filter((l) => !/CSV|^\s*$/.test(l)).join('\n');
  const a = stats('PLAIN.CSV'), b = stats('BR.CSV');
  // a plain CSV whose label has a ';' in quotes: still a ',' file (the separator is chosen outside the quotes)
  fs.writeFileSync(path.join(work, 'QUOTED.CSV'), 'dip direction,dip,label\r\n' + rows.map((r, k) => `${r[0]},${r[1]},${k ? r[2] : '"J1; north end"'}`).join('\r\n') + '\r\n');
  check('a plain CSV with "J1; north end" in quotes: read with commas, the label whole, the same statistics',
    stats('QUOTED.CSV') === a && /J1; north end/.test(run('QUOTED.CSV', 'list')), run('QUOTED.CSV', 'list').slice(0, 400));
  // ... and written back for one: "save FILE excel" -- ';' between fields, decimal commas, a label with a ';' quoted;
  // read again, the same statistics
  run('PLAIN.CSV', 'save EU.CSV excel');
  const eu = fs.readFileSync(path.join(work, 'EU.CSV'), 'latin1');
  check('save FILE excel: ";" between fields, decimal commas in the numbers, no "." left in them',
    /^type;dip_dir_or_trend;dip_or_plunge;label/.test(eu) && /^plane;125,25;40;J2/m.test(eu) && /^plane;118;33,75;J3/m.test(eu) && !/\d\.\d/.test(eu), eu);
  check('... and read back: the same statistics', stats('EU.CSV') === a, stats('EU.CSV').slice(0, 400));
  check('a pt-BR CSV (BOM, a comment right after it, ";", decimal commas, degree signs): 6 planes, the statistics of the same data written plainly',
    /6 planes, 0 lines/.test(run('BR.CSV', 'report')) && a.length > 200 && a === b, `plain:\n${a.slice(0, 500)}\n\npt-BR:\n${b.slice(0, 500)}`);
}

// another file opened: the results were the last one's, and go
o = run('JOINTS.CSV', `
  kinematic 135/60
  open FOLD.CSV
  results`);
check('open another file: the results go with the old one', /no results yet/.test(o), o.slice(-300));

console.log(fails ? `${fails} of ${n} FAILED` : `all ${n} passed`);
process.exit(fails ? 1 : 0);
