#!/usr/bin/env node
// The layer tree (core/doc.c groups; STAR93's list): groups hold layers and groups; a group's layers stay together in
// the drawing order (the tree reads as the net is drawn); the tri-state of a group's check; stepping inside a group,
// never out of it; empty groups cleared away; the .SSD round trip; and an unknown section's keys skipped (a wuffle
// section's projection= must not turn the net).
//   node tools/starstereo/test/treetest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'treetest');
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'treetest.exe' : 'treetest');
const core = path.join(root, 'core');
const srcs = fs.readdirSync(core).filter((f) => f.endsWith('.c') && f !== 'cmdline.c' && f !== 'command.c').map((f) => path.join(core, f));
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'treetest.c'), ...srcs], { stdio: 'inherit' });

let fails = 0;
const check = (what, ok, detail) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}${ok || !detail ? '' : '\n' + String(detail).split('\n').map((l) => '        | ' + l).join('\n')}`); if (!ok) fails++; };
const run = (script) => execFileSync(exe, { input: script.trim().split('\n').map((l) => l.trim()).join('\n') + '\n', encoding: 'utf8', cwd: work }).replace(/\r\n/g, '\n');
const trees = (o) => [...o.matchAll(/tree\n([\s\S]*?)end\n/g)].map((m) => m[1].replace(/\n$/, ''));
const stacks = (o) => [...o.matchAll(/^stack (.*)$/gm)].map((m) => m[1]);
// the tree, its layers only, top first, must be the stack read from the top: what the net draws last is on top
const agrees = (tree, stack) => {
  const fromTree = tree.split('\n').filter((l) => !/\[G\]/.test(l)).map((l) => l.trim().replace(/ -$/, ''));
  const fromStack = stack.split(' | ').map((x) => x.split('@')[0]).reverse();
  return fromTree.join(' ') === fromStack.join(' ');
};

// five datasets, A at the bottom; B and D into a group "faults" -- they come together under it, where D was
let o = run(`
  new A
  new B
  new C
  new D
  new E
  group D faults
  into B faults
  tree
  stack`);
let [t] = trees(o), [s] = stacks(o);
check('a group: its layers together under it, where its topmost was', t === 'E\n[G] faults (2)\n  D\n  B\nC\nA', t);
check('... and the drawing order is the tree\'s', agrees(t, s) && /B@faults \| D@faults/.test(s), s);

// nested: a group inside "faults"; tri-state; hide one layer; a group shut
o = run(`
  new A
  new B
  new C
  new D
  new E
  group D faults
  into B faults
  group B normal
  hide B
  tree
  state faults
  state normal
  show faults 1
  state faults
  shut faults
  tree`);
[t] = trees(o);
check('nested: a group in a group, one level deeper', /\[G\] faults \(1\)\n  D\n  \[G\] normal \(0\)\n    B -/.test(t), t);
check('tri-state: some shown (1), none (0); "show all" makes it all (2)', /state 1\nstate 0\nstate 2/.test(o), o);
check('a shut group: its insides not listed', trees(o)[1] === 'E\n[G] faults (2) +\nC\nA', trees(o)[1]);

// stepping: inside the group only; a group steps as a block, past its siblings
o = run(`
  new A
  new B
  new C
  new D
  new E
  group D faults
  into B faults
  step layer B up
  step layer B up
  step layer D down
  step group faults up
  step group faults up
  step layer E down
  tree
  stack`);
[t] = trees(o); [s] = stacks(o);
// B up: moved (over D); B up again: stayed (top of its group, never out); D down: stayed (bottom of it); the group up:
// moved (past E); up again: stayed (the top); E down: moved (past C)
check('steps: inside a group only; a group as a block; each end stays', (o.match(/^step \w+$/gm) || []).join(' ') === 'step moved step stayed step stayed step moved step stayed step moved', o);
check('... the tree after: faults at the top, B over D inside it, E stepped down past C', t === '[G] faults (2)\n  B\n  D\nC\nE\nA', t);
check('... and the drawing order still the tree\'s', agrees(t, s), `${t}\n${s}`);

// ungroup; removing a group's last layer clears the group away
o = run(`
  new A
  new B
  new C
  group B g1
  group C g2
  ungroup g1
  remove C
  tree
  stack`);
[t] = trees(o);
check('ungroup: its layers up to the parent; a group with no layer left goes', t === 'B\nA', t);

// the .SSD: save a nested tree, load it back; then an unknown section with a projection= in it
o = run(`
  new A
  new B
  new C
  new D
  group D outer
  into C outer
  group C inner
  shut inner
  hide A
  save T1.SSD
  tree
  stack
  load T1.SSD
  tree
  stack
  proj`);
const T = trees(o), S = stacks(o);
check('.SSD: the tree saved and read back the same (nesting, shut, hidden)', T.length === 2 && T[0] === T[1] && S[0] === S[1], `${T[0]}\n---\n${T[1]}\n${S.join('\n')}`);
const ssd = fs.readFileSync(path.join(work, 'T1.SSD'), 'utf8').replace(/\r\n/g, '\n');   // (CRLF: a DOS/Windows text file)
check('.SSD: [group N] sections (name, parent, open), and group= on the datasets', /\[group 1\]\nname=outer\nparent=0\nopen=1/.test(ssd) && /\[group 2\]\nname=inner\nparent=1\nopen=0/.test(ssd) && /group=2/.test(ssd), ssd);
const odd = ssd.replace('[group 1]', '[wuffle diagram 1]\nkind=rose\nprojection=wulff\nname=not a group\n\n[group 1]');
fs.writeFileSync(path.join(work, 'T2.SSD'), odd);
o = run(`
  load T2.SSD
  tree
  proj`);
check('an unknown section (wuffle\'s) skipped whole: its projection= ignored, the groups as they were', /proj schmidt/.test(o) && trees(o)[0] === T[0], o);

// split by a column: the new layers in a group of their own, named for it, where the source was (here inside "field");
// the source hidden
fs.writeFileSync(path.join(work, 'S.CSV'), 'dipdir,dip,set\r\n045,30,1\r\n050,35,1\r\n120,60,2\r\n125,62,2\r\n300,20,3\r\n');
o = run(`
  csv S.CSV
  group S.CSV field
  split set
  tree
  stack`);
[t] = trees(o); [s] = stacks(o);
check('split by a column: its layers in a new group, inside the source\'s, the source hidden', t === '[G] field (1)\n  [G] S.CSV by set (2)\n    S.CSV set=3\n    S.CSV set=2\n    S.CSV set=1\n  S.CSV -', t);
check('... and the drawing order the tree\'s', agrees(t, s), `${t}\n${s}`);

// the stress held (FAULT.H): saved in the .SSD's [stress] -- its axes, phi, the magnitudes, what's contoured -- and read
// back the same; a document without one clears it
{
  const { makeFaults, toCsv } = await import(new URL('./faultgen.mjs', import.meta.url).href);
  fs.writeFileSync(path.join(work, 'F.CSV'), toCsv(makeFaults({ s1: [30, 70], s3: [250, 15], phi: 0.35, n: 60, err: 3, seed: 2 }).rows));
}
o = run(`
  csv F.CSV
  invert
  mags 120 45 20
  tend 1
  held
  save T3.SSD
  load T3.SSD
  held
  load T1.SSD
  held`);
const H = [...o.matchAll(/^held (.*)$/gm)].map((m) => m[1]);
check('the stress held: saved and read back (axes to 0.01 deg, phi, magnitudes, the tendency contours)', H.length === 3 && H[0] === H[1] && /mags 1 120\.000 45\.000 20\.000 tend 1/.test(H[1]), H.join('\n'));
check('... and a document without one clears it', H[2] === 'none', H[2]);
check('.SSD: the [stress] section', /\[stress\]\r?\nfrom=60 faults \(Michael 1984\)\r?\ns1=[\d.]+\/[\d.]+/.test(fs.readFileSync(path.join(work, 'T3.SSD'), 'latin1')));

// the kinematic analysis (KIN.H): saved in the .SSD's [kinematic] -- the slope, what's drawn, which dataset -- and
// redone on opening, on that dataset even when another is active; nothing changed by the redoing; a document without
// one clears it
{
  const pl = [];
  let st = 7;
  const rnd = () => { st = (st * 1103515245 + 12345) & 0x7fffffff; return st / 0x7fffffff; };
  for (let i = 0; i < 90; i++) pl.push(`${(rnd() * 360).toFixed(1)},${(Math.acos(rnd()) * 180 / Math.PI).toFixed(1)}`);
  fs.writeFileSync(path.join(work, 'K.CSV'), 'dip dir,dip\r\n' + pl.join('\r\n') + '\r\n');
}
o = run(`
  csv K.CSV
  csv F.CSV
  activate K.CSV
  kin 135/60 30 20 2
  kinheld
  activate F.CSV
  save T4.SSD
  load T4.SSD
  kinheld
  load T1.SSD
  kinheld`);
{
  const K = [...o.matchAll(/^kinheld (.*)$/gm)].map((m) => m[1]);
  const strip = (x) => (x || '').replace(/ changed \d$/, '');
  check('kinematic analysis held: saved, redone on opening on its own dataset (not the active one), the same counts', K.length === 3 && strip(K[0]) === strip(K[1]) && /show 2 planes 90 .* of K\.CSV/.test(K[1]), K.join('\n'));
  check('... the redoing changes nothing (the document not marked changed)', / changed 0$/.test(K[1] || ''), K[1]);
  check('... and a document without one clears it', K[2] === 'none', K[2]);
  { const t = fs.readFileSync(path.join(work, 'T4.SSD'), 'latin1'); check('.SSD: the slope as a [result N] -- its kind, dataset, settings, mode; its fingerprint', /\[result \d+\]\r?\nkind=kinematic\r?\ntitle=Kinematic analysis\r?\nname=Slope 135\/60\r?\nshown=1\r?\nfingerprint=[0-9A-F]{8}\r?\nrows=90\r?\ndataset=1\r?\nface=135(\.00)?\/60(\.00)?\r?\nfriction=30(\.00)?\r?\nlateral=20(\.00)?\r?\nno lateral limits=0\r?\nmode=wedge/.test(t), (t.match(/\[result[^[]*/g) || ['(none)']).join('')); }
}

// the chart (ROSE.H): a rose, then a histogram, saved in the .SSD's [chart] -- shown, its settings, its dataset -- and
// redone on opening on that dataset; a document without one shows the net
o = run(`
  csv K.CSV
  csv F.CSV
  activate K.CSV
  rose 1 15 20
  chart
  save T5.SSD
  activate F.CSV
  load T5.SSD
  chart
  hist 0 10
  chart
  save T6.SSD
  load T1.SSD
  chart
  load T6.SSD
  chart`);
{
  const C = [...o.matchAll(/^chart (.*)$/gm)].map((m) => m[1]);
  check('a rose saved and redone on opening, on its own dataset', C.length === 5 && C[0] === C[1] && /^1 what 1 width 15\.0 smooth 20\.0 n 90 .* of K\.CSV$/.test(C[0]), C.join('\n'));
  check('a histogram likewise; a document without a chart shows the net', /^2 what 0 width 10\.0/.test(C[2]) && C[3] === 'none' && C[4] === C[2], C.join('\n'));
  { const t = fs.readFileSync(path.join(work, 'T5.SSD'), 'latin1'); check('.SSD: the rose as a [result N] -- of, bins, the fill', /\[result \d+\]\r?\nkind=rose\r?\ntitle=Rose diagram\r?\nname=Rose: dip direction\r?\nshown=1\r?\n[\s\S]*?of=dip direction\r?\nbins=15(\.00)?\r?\nfrom=0(\.00)?\r?\nboth ways=1\r?\nequal area=1\r?\nweighted=0\r?\nsmoothed=20(\.00)?\r?\nfill=solid/.test(t), (t.match(/\[result[^[]*/g) || ['(none)']).join('')); }
}

// the readings' error (UNC.H): saved in [uncertainty], redone on opening on its dataset -- the same seed, the same cones
o = run(`
  csv K.CSV
  csv F.CSV
  activate K.CSV
  unc 3 2 150 2
  uncheld
  save T7.SSD
  activate F.CSV
  load T7.SSD
  uncheld
  load T1.SSD
  uncheld`);
{
  const U = [...o.matchAll(/^uncheld (.*)$/gm)].map((m) => m[1]);
  check('uncertainty saved and redone on opening, on its own dataset, the same answer', U.length === 3 && U[0] === U[1] && /^3\.00 2\.00 150 clouds 2 n 90 .* of K\.CSV$/.test(U[0]) && U[2] === 'none', U.join('\n'));
  { const t = fs.readFileSync(path.join(work, 'T7.SSD'), 'latin1'); check('.SSD: the uncertainty as a [result N]', /\[result \d+\]\r?\nkind=uncertainty\r?\n[\s\S]*?azimuth error=3(\.00)?\r?\ndip error=2(\.00)?\r?\ndraws=150\r?\nclouds=2/.test(t), (t.match(/\[result[^[]*/g) || ['(none)']).join('')); }
}

// results follow their datasets: notes saved and read back; a layer removed takes its results with it, the others kept
// (their dataset renumbered); a new document clears them
o = run(`
  csv K.CSV
  csv F.CSV
  activate K.CSV
  kin 135/60 30 20 1
  rnote 1 east wall
  activate F.CSV
  kin 200/70 30 20 2
  reslist
  save T8.SSD
  load T8.SSD
  reslist
  remove K.CSV
  reslist
  load T1.SSD
  reslist`);
{
  const L = o.split(/^reslist$/m).slice(1).map((x) => x.trim());
  const R = [...o.matchAll(/^res (.*)$/gm)].map((m) => m[1]);
  check('results saved and read back: two slopes on two datasets, the notes kept', R.length >= 4 && R[0] === R[2] && R[1] === R[3] && /Slope 135\/60 of K\.CSV notes east wall/.test(R[0]) && /Slope 200\/70 of F\.CSV/.test(R[1]), R.join('\n'));
  check('a layer removed: its results go, the other\'s kept (on the right dataset)', R.length >= 5 && /Slope 200\/70 of F\.CSV/.test(R[4]) && !R.slice(4).some((r) => /K\.CSV/.test(r)), R.join('\n'));
  check('another document: no results', /^count 0$/m.test(o), o.slice(-200));
}

// the report's order is the tree's: each layer's results in turn, whatever order they were made in; a layer moved up
// moves its results up; one left out isn't there
o = run(`
  csv K.CSV
  csv F.CSV
  activate F.CSV
  kin 200/70 30 20 1
  activate K.CSV
  kin 135/60 30 20 1
  tree
  order
  step layer K.CSV up
  tree
  order
  omit 1 1
  order`);
{
  const O = [...o.matchAll(/^order(.*)$/gm)].map((m) => m[1].trim());
  const T = o.split(/^tree$/m).slice(1).map((x) => x.split('\n').slice(0, 3).join(' / '));
  const firstK = (T[0] || '').indexOf('K.CSV') < (T[0] || '').indexOf('F.CSV');
  check('the report in the tree\'s order: the first layer\'s result first, though made second',
    O.length === 3 && (firstK ? /^\| Slope 135\/60 of K\.CSV \| Slope 200\/70 of F\.CSV$/.test(O[0]) : /^\| Slope 200\/70 of F\.CSV \| Slope 135\/60 of K\.CSV$/.test(O[0])), O.join('\n') + '\n' + T.join('\n'));
  check('a layer moved: its results move with it in the report', O.length === 3 && O[1] !== O[0] && O[1].replace(/^\| /, '').split(' | ').sort().join() === O[0].replace(/^\| /, '').split(' | ').sort().join(), O.join('\n') + '\n' + T.join('\n'));
  check('left out: not in the report\'s order', O.length === 3 && !/Slope 200\/70/.test(O[2]) && /Slope 135\/60 of K\.CSV/.test(O[2]), O.join('\n'));
}

console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
