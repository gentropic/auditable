#!/usr/bin/env node
// GCS 1, the language (core/gcs_*.c), through STAR30's native build: `STAR30 data /RUN script.gcs /BATCH`.
//   - the golden transcripts: each test/gcs/NAME.gcs run, its output byte for byte against test/gcs/NAME.out
//     (node test/gcstest.mjs record: write them again, after looking at the difference);
//   - every error message, pinned: read-time (nothing runs) and run-time, with the line, the column, the point;
//   - parameters, the box (a script reaches only its own folder), ? at the console, help from one source.
//   node tools/starstereo/test/gcstest.mjs [record]
import { execFileSync, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { writeData } from '../docs/manual/data.mjs';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'gcstest');
const RECORD = process.argv[2] === 'record';
fs.rmSync(work, { recursive: true, force: true });
fs.mkdirSync(work, { recursive: true });
const dirs = ['core', 'dos'].map((d) => path.join(root, d));
const sources = dirs.flatMap((d) => fs.readdirSync(d).filter((f) => f.endsWith('.c') && f !== 'more.c').map((f) => path.join(d, f)));
const exe = path.join(work, process.platform === 'win32' ? 'star30.exe' : 'star30');
execFileSync('clang', ['-std=c89', '-O2', '-Wno-deprecated-declarations', ...dirs.map((d) => '-I' + d), '-o', exe, ...sources], { stdio: 'inherit' });
writeData(work);
const G = path.join(here, 'gcs');
for (const f of fs.readdirSync(G)) if (f.endsWith('.gcs')) fs.copyFileSync(path.join(G, f), path.join(work, f.toUpperCase()));

let fails = 0, n = 0;
const check = (what, ok, out) => { n++; console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}`); if (!ok) { fails++; if (out !== undefined) console.log(String(out).split('\n').map((l) => '        | ' + l).join('\n')); } };
const star = (args, cwd = work) => { const r = spawnSync(exe, args, { cwd, encoding: 'utf8' }); return (r.stdout + r.stderr).replace(/\r\n/g, '\n'); };
const runText = (text, data = null, extra = [], name = 'T.GCS') => { fs.writeFileSync(path.join(work, name), text); return star([...(data ? [data] : []), '/RUN', name, ...extra, '/BATCH']); };

// ---- the golden transcripts ----
const GOLD = { values: null, control: null, geology: null, random: null, engine: 'JOINTS.CSV', files: null, newlayer: 'JOINTS.CSV' };
for (const [name, data] of Object.entries(GOLD)) {
  const out = star([...(data ? [data] : []), '/RUN', name.toUpperCase() + '.GCS', '/BATCH']);
  const gold = path.join(G, name + '.out');
  if (RECORD) { fs.writeFileSync(gold, out); console.log(`recorded ${name}.out`); continue; }
  const want = fs.existsSync(gold) ? fs.readFileSync(gold, 'utf8') : '(no transcript yet: node gcstest.mjs record)';
  if (out === want) check(`${name}.gcs: its transcript, byte for byte`, true);
  else {
    const a = out.split('\n'), b = want.split('\n');
    let i = 0; while (i < a.length && a[i] === b[i]) i++;
    check(`${name}.gcs: its transcript, byte for byte`, false, `first difference, line ${i + 1}:\n  got:  ${a[i]}\n  want: ${b[i]}`);
  }
}
if (RECORD) process.exit(0);

// ---- errors: when the script is read (nothing runs), then while it runs ----
const E = [
  ['a bad plane, found on reading', 'gcs 1\nprint "ran"\nx = plane"120/95"\n', /T\.GCS line 3, col 5: "120\/95" isn't a plane: dip direction\/dip, dip 0 to 90/],
  ['... and nothing ran first', 'gcs 1\nprint "ran"\nx = plane"120/95"\n', /^(?![\s\S]*\nran\n)[\s\S]*/],
  ['the point under the place', 'gcs 1\nx = 1 +\n', /T\.GCS line 2, col 8: the line ends where a value was expected\n  x = 1 \+\n         \^/],
  ['an unknown name, before running', 'gcs 1\nprint "ran"\nprint y + 1\n', /line 3, col 7: "y" has no value: nothing gives it one/],
  ['an unknown function', 'gcs 1\nprint frob(1)\n', /line 2, col 7: no function or sub is called "frob"/],
  ['a next closing a while', 'gcs 1\nwhile true\n  x = 1\nnext\n', /line 4, col 1: this next doesn't close the while opened at line 2 \(end while does\)/],
  ['a block not closed', 'gcs 1\nif true then\n  x = 1\n', /the script ends inside the if opened at line 2: end if missing/],
  ['then is required', 'gcs 1\nif 1 < 2\n  x = 1\nend if\n', /line 2, col 9: then expected here/],
  ['new_layer: a record needs its attitude', 'gcs 1\nnew_layer("x", [{label: "a"}])\n', /new_layer: item 0 has no attitude/],
  ['new_layer: a column is numbers or texts', 'gcs 1\nnew_layer("x", [{attitude: plane"1/2", n: 1}, {attitude: plane"3/4", n: "a"}])\n', /new_layer: n is numbers and texts both \(item 1's is a text\)/],
  ['new_layer: refused before a layer is made', 'gcs 1\nnew_layer("x", [plane"1/2", 5])\n', /new_layer: item 1 is a number, not a plane, a line or a record/],
  ['round: a number, a plane or a line', 'gcs 1\nprint round("a")\n', /round takes a number, a plane or a line \(or a list of them\)/],
  ['= is not ==','gcs 1\nif 1 = 1 then print 1\n', /line 2, col 6: == compares \(two, not one\): a single = gives a name a value/],
  ['== compares', 'gcs 1\nif 1 == 1 and "a" != "b" and 2 <> 3 then print "yes"\n', /^yes\n$/],
  ['a comparison alone', 'gcs 1\nx == 1\n', /line 2, col 3: == compares, and a comparison alone does nothing/],
  ['break outside a loop', 'gcs 1\nbreak\n', /break is for leaving a loop: there's none here/],
  ['a statement after a statement needs :', 'gcs 1\nx = 1 y = 2\n', /the statement ends here: another on the same line goes after a :/],
  ['gcs 2 refused', 'gcs 2\nprint 1\n', /speaks GCS 1, not "2"/],
  ['division by zero, strict: an error at its line', 'gcs 1\nstrict\nprint "before"\nx = 1 / 0\n', /before\nT\.GCS line 4, col 7: division by zero \(strict\)/],
  ['+ is for numbers', 'gcs 1\nprint "a" + 1\n', /\+ adds numbers: texts are joined with &/],
  ['if takes true or false', 'gcs 1\nn = 3\nif n then print n\n', /true or false is needed here, not a number \(if n != 0 then \.\.\.\)/],
  ['an index must be whole', 'gcs 1\nxs = [1, 2]\nprint xs[0.5]\n', /a whole number is needed here, not 0\.5/],
  ['past the end of a list', 'gcs 1\nxs = [1, 2]\nprint xs[2]\n', /2 is past the end of a list of 2 \(its items are 0 to 1\)/],
  ['a field that is not there', 'gcs 1\nr = {a: 1}\nprint r.b\n', /this record has no field "b" \(it has a\)/],
  ['nothing used', 'gcs 1\nx = nothing + 1\n', /\+ needs numbers \(or lists of them\), not nothing and a number/],
  ['comparing unlike things', 'gcs 1\nprint 1 == "1"\n', /== compares like with like: a number and a text/],
  ['assert', 'gcs 1\nn = 3\nassert n > 5, "n is {n}: too few"\n', /line 3, col 1: n is 3: too few/],
  ['recursion without end', 'gcs 1\nfunction f(x)\n  return f(x)\nend function\nprint f(1)\n', /calls 200 deep: a sub or function calling itself without end\?/],
  ['a wrong count of values', 'gcs 1\nfunction f(a, b)\n  return a\nend function\nprint f(1)\n', /function f takes 2 values, not 1/],
  ['too few, with defaults: the range', 'gcs 1\nfunction f(a, b = 1)\n  return a\nend function\nprint f(1, 2, 3)\n', /function f takes 1 to 2 values, not 3/],
  ['one with no default not given', 'gcs 1\nfunction f(a, b = 1)\n  return a\nend function\nprint f(b = 2)\n', /function f needs a: it has no default/],
  ['a name it does not have', 'gcs 1\nfunction f(a, xs...)\n  return a\nend function\nprint f(1, c = 2)\n', /function f has no value called c \(its are a, xs\.\.\.\)/],
  ['a value given twice', 'gcs 1\nfunction f(a, b = 1)\n  return a\nend function\nprint f(1, a = 2)\n', /a is given twice/],
  ['the rest is not named', 'gcs 1\nfunction f(a, xs...)\n  return a\nend function\nprint f(1, xs = [2])\n', /xs\.\.\. is the values left over, not one to name/],
  ['a call names with =, not :', 'gcs 1\nfunction f(a)\n  return a\nend function\nprint f(a: 1)\n', /line 5, col 10: name = value names a value \(a : is a record's/],
  ['in order, then named', 'gcs 1\nfunction f(a, b = 1)\n  return a\nend function\nprint f(b = 2, 1)\n', /values in order go before the named ones/],
  ['... spreads a list or a record', 'gcs 1\nfunction f(a)\n  return a\nend function\nprint f("abc"...)\n', /\.\.\. spreads a list \(its items, in order\) or a record \(its fields, by name\), not a text/],
  ['a record\'s field it does not take', 'gcs 1\nfunction f(a)\n  return a\nend function\nprint f({a: 1, z: 2}...)\n', /function f has no value called z/],
  ['after a default, a default', 'gcs 1\nfunction f(a = 1, b)\n  return a\nend function\n', /b needs a default: the ones after a default have one too/],
  ['the rest is the last', 'gcs 1\nfunction f(xs..., b)\n  return b\nend function\n', /xs\.\.\. gathers the values left over: it is the last/],
  ['a default\'s unknown name, before running', 'gcs 1\nprint "ran"\nfunction f(a = zz)\n  return a\nend function\n', /line 3, col 16: "zz" has no value(?![\s\S]*\nran)/],
  ['a refused command stops it, with its own message', 'gcs 1\nnet frob\nprint "after"\n', /line 2, col 1: net schmidt \| net wulff(?![\s\S]*after)/],
  ['a text is not changed in place', 'gcs 1\ns = "abc"\ns[0] = "x"\n', /a text can't be changed in place/],
  ['stop: quietly', 'gcs 1\nprint 1\nstop\nprint 2\n', /^1\n$/],
  ['a param past its range', 'gcs 1\nparam phi = 95 label "Friction" range 0 to 90\n', /line 2, col 1: phi=95: 0 to 90 is wanted/],
  ['a param not among its choices', 'gcs 1\nparam m = "x" choose "planar", "wedge"\n', /m=x: one of "planar", "wedge" is wanted/],
  ['a param clause misspelt', 'gcs 1\nparam m = 1 lable "M"\n', /line 2, col 13: label, range, choose or file expected here/],
  ['a file param\'s default is a name', 'gcs 1\nparam f = 3 file\n', /a file parameter's default is a text: its name/],
  ['group and label: the script runs as it would', 'gcs 1\ngroup "The slope"\nparam phi = 30 label "Friction angle" range 0 to 90\ngroup = 2\nprint phi + group\n', /^32\n$/],
];
for (const [what, text, re] of E) { const o = runText(text); check(`error: ${what}`, re.test(o), o); }

// ---- the special values (GCS 1): inf and nan, the flags and their warnings, strict, missing data ----
{
  const SP = 'gcs 1\n'
    + 'print 1 / 0, -1 / 0, 0 / 0, sqrt(-1), inf - inf, 1e384 * 10\n'
    + 'print isnan(nan), isinf(-inf), isfinite(35), ismissing(nan), ismissing(""), ismissing(0), ismissing("x")\n'
    + 'print nan == nan, nan != nan, nan < 1, nan > 1, inf > 1e384, -inf < -1e384\n'
    + 'print min([3, nan, 1]), nanmin([3, nan, 1]), max([3, nan, 1]), nanmax([3, nan, 1])\n'
    + 'print sum([1, nan, 2]), nansum([1, nan, 2]), nansum([nan]), mean([1, nan, 2]), nanmean([1, nan, 2])\n'
    + 'print median([5, nan, 1, 3]), nanmedian([5, nan, 1, 3]), count([1, nan, 2, nan]), count(["a", "", "b"]), count([1, nan], nan)\n'
    + 'print sort([3, nan, -inf, inf, 1]), unique([nan, 1, nan, 1])\n'
    + 'print num("x"), num("inf"), num("-Infinity"), text(nan), fmt(inf, 2), inf + 1, 1 / inf\n'
    + 'f = flags()\n'
    + 'print f.invalid, f.divzero, f.overflow\n';
  const want = 'inf -inf nan nan nan inf\n'
    + 'true true true true true false false\n'
    + 'false true false false true true\n'
    + 'nan 1 nan 3\n'
    + 'nan 3 0 nan 1.5\n'
    + 'nan 3 2 2 0\n'
    + '[-inf, 1, 3, inf, nan] [nan, 1]\n'
    + 'nan inf -inf nan inf inf 0\n'
    + '3 2 1\n'
    + 'warning: 3 results were not numbers (nan), the first at line 2: 0 / 0: no number is the answer\n'
    + 'warning: 2 results were divisions by zero (inf), the first at line 2: division by zero\n'
    + 'warning: 1 result was too large (inf), at line 2: a number past 9.999999999999999e384\n';
  const o = runText(SP);
  check('special values: inf and nan made, compared, counted, skipped; the flags, and the warnings at the end', o === want, o);
}
check('special values: a nan from data raises no flag (an empty cell isn\'t a fault)',
  runText('gcs 1\nx = num("") + 1\nprint x, flags().invalid\n') === 'nan 0\n', runText('gcs 1\nx = num("") + 1\nprint x, flags().invalid\n'));
check('special values: strict, then strict off',
  /line 3, col 5: sqrt: no number is the answer \(strict\)/.test(runText('gcs 1\nstrict\nx = sqrt(-1)\n'))
  && runText('gcs 1\nstrict\nstrict off\nprint sqrt(-1)\n') === 'nan\nwarning: 1 result was not a number (nan), at line 4: sqrt: no number is the answer\n',
  runText('gcs 1\nstrict\nx = sqrt(-1)\n'));
check('special values: a loop counts between numbers, not to inf', /a loop counts from one number to another: not inf or nan/.test(runText('gcs 1\nfor i = 1 to inf\nnext\n')), runText('gcs 1\nfor i = 1 to inf\nnext\n'));
check('special values: an index can\'t be nan', /a whole number is needed here, not nan/.test(runText('gcs 1\nxs = [1]\nprint xs[nan]\n')), runText('gcs 1\nxs = [1]\nprint xs[nan]\n'));
{ // /STRICT on the run line: the whole run strict
  fs.writeFileSync(path.join(work, 'ST.GCS'), 'gcs 1\nprint 1 / 0\n');
  const o1 = star(['/RUN', 'ST.GCS', '/BATCH']), o2 = star(['/RUN', 'ST.GCS', '/STRICT', '/BATCH']);
  check('special values: /STRICT on the run line makes the run strict', /^inf\nwarning: 1 result/.test(o1) && /line 2, col 9: division by zero \(strict\)/.test(o2), o1 + '|' + o2);
}
{ // csv: an empty cell is nan in a column of numbers, "" in one with text; nan written back as an empty field
  fs.writeFileSync(path.join(work, 'E.CSV'), 'depth,name,blank\n1.5,a,\n,b,\n3,,\n');
  fs.writeFileSync(path.join(work, 'E.GCS'), 'gcs 1\nt = csv.read("E.CSV")\nprint t.depth, t.name, t.blank, nanmean(t.depth), count(t.name)\ncsv.write("F.CSV", t)\nprint file.read("F.CSV")\n');
  const o = star(['/RUN', 'E.GCS', '/BATCH']);
  check('special values: csv.read: empty cells nan (numbers) or "" (text); csv.write: nan an empty field',
    o.startsWith('[1.5, nan, 3] ["a", "b", ""] [nan, nan, nan] 2.25 2\n') && /depth,name,blank\r?\n1\.5,a,\r?\n,b,\r?\n3,,/.test(o), o);
}

// ---- parameters ----
fs.writeFileSync(path.join(work, 'P.GCS'), 'gcs 1\nparam minimum = 20\nparam face = plane"135/60"\nparam name = "x"\nparam on = true\nprint minimum + 1, face, name, on\n');
let o = star(['/RUN', 'P.GCS', '/BATCH']);
check('param: the defaults', o === '21 135/60 x true\n', o);
o = star(['/RUN', 'P.GCS', 'minimum=30', 'face=140/50', 'name=Road Cut', 'on=false', '/BATCH']);
check('param: given on the command line, each read as its default\'s type', o === '31 140/50 Road Cut false\n', o);
o = star(['/RUN', 'P.GCS', 'minimum=lots', '/BATCH']);
check('param: a number wanted, said so', /minimum=lots: a number is wanted/.test(o), o);
fs.writeFileSync(path.join(work, 'S.GCS'), 'gcs 1\nparam minimum = 20\nparam face = plane"135/60"\nsets auto\nkinematic {face} 30 20\nreport save "S.TXT"\n');
star(['JOINTS.CSV', '/RUN', 'S.GCS', 'minimum=30', '/BATCH']);
{ const rep = fs.existsSync(path.join(work, 'S.TXT')) ? fs.readFileSync(path.join(work, 'S.TXT'), 'latin1') : '(none)';
  check('the report: each account says the script and the values that made it', /\*Made by the script S\.GCS \(minimum=30, face=135\/60\)\.\*/.test(rep) && (rep.match(/Made by the script/g) || []).length >= 2, rep.slice(0, 900)); }
fs.writeFileSync(path.join(work, 'Q.GCS'), 'gcs 1\nparam needed\nprint needed\n');
o = star(['/RUN', 'Q.GCS', '/BATCH']);
check('param: none given and no default (a batch run: no one to ask)', /the parameter needed has no value: \/RUN script needed=VALUE/.test(o), o);

// ---- the box ----
fs.mkdirSync(path.join(work, 'sub'), { recursive: true });
fs.writeFileSync(path.join(work, 'sub', 'B.GCS'), 'gcs 1\nfile.write("in.txt", "in the box")\nprint file.read("in.txt")\nprint file.exists("../T.GCS")\n');
o = star(['/RUN', 'sub\\B.GCS'.replace(/\\/g, path.sep), '/BATCH']);
check('the box: a script\'s files are in its own folder', o.startsWith('in the box\n') && fs.existsSync(path.join(work, 'sub', 'in.txt')), o);
check('the box: .. leads out of it: refused', /"\.\.\/T\.GCS": a script reads and writes in its own folder/.test(o), o);
o = runText('gcs 1\nsave "C:\\\\x.csv"\n', 'JOINTS.CSV');
check('the box: a command\'s file outside it: refused, the box said', /a script reads and writes in its own folder/.test(o), o);
fs.writeFileSync(path.join(work, 'R.GCS'), 'gcs 1\nparam out = "x.txt"\nfile.write(out, "given")\nprint file.read(out)\n');
o = star(['/RUN', 'R.GCS', `out=${path.join(work, 'sub', 'given.txt')}`, '/BATCH']);
check('the box: a path that came in as a parameter may go anywhere', o === 'given\n' && fs.existsSync(path.join(work, 'sub', 'given.txt')), o);
o = runText('gcs 1\nsave\nprint "saved"\n', 'JOINTS.CSV');
check('the box: the data open when it started may be saved', /saved/.test(o) && !/own folder/.test(o), o);

// ---- the console: ? and help ----
fs.writeFileSync(path.join(work, 'C.SCR'), '? 0.1 + 0.2\r\n? angle(plane"120/35", plane"300/40")\r\n? 1 +\r\nhelp sets\r\nhelp frob\r\n');
o = star(['JOINTS.CSV', '/RUN', 'C.SCR', '/BATCH']);
check('? EXPR at the console: its value', /^0\.3\n75\n/.test(o), o);
check('? with an error: said, the console goes on', /\? line 1, col 4: the line ends where a value was expected/.test(o) && /sets\(\)\n  the sets found last/.test(o), o);
check('help NAME: one table (the same the manual\'s appendix is made from)', /no help for frob/.test(o), o);
o = runText('gcs 1\nsets auto\nprint len(sets())\nundo\nprint "undone"\n', 'JOINTS.CSV');
check('commands inside a script: run as typed, their answers shown', /the sets are in the column "set"/.test(o) && /\n3\n/.test(o), o);

// ---- report templates (.GCT): Markdown text lines, {braces}, dot lines of GCS ----
fs.writeFileSync(path.join(work, 'SITE.GCT'), [
  '.gcs 1', '.param site = "Road cut, km 12"', '.# a site report', '{head(1, site)}',
  '.st = stats()', 'The {st.n} joints form a {st.shape} (K = {fmt(st.k, 2)}); "quotes" and # stay as they are.', '',
  '.for each s in sets()', '- J{s.number}: {s.plane}, kappa {fmt(s.kappa, 1)}', '.next', '',
  '\\.a line starting with a dot', '..and another', '.account "Sets"', '{len(results())} results; file {md(report.file)}',
].join('\r\n') + '\r\n');
o = runText('gcs 1\nsets auto\nreport save "SITE.TXT" template "SITE.GCT"\nprint "after the report"\n', 'JOINTS.CSV', [], 'T.GCS');
{ const t = fs.existsSync(path.join(work, 'SITE.TXT')) ? fs.readFileSync(path.join(work, 'SITE.TXT'), 'latin1') : '(none)';
  check('a template: its text, braces filled, the loops and the account', /^Road cut, km 12\r\n===============\r\n\r\nThe 195 joints form a cluster \(K = 1\.45\); "quotes" and # stay as they are\.\r\n\r\n- J1: 130\.28\/69\.38, kappa 39\.7\r\n/.test(t) && /\r\n\.a line starting with a dot\r\n\.and another\r\n/.test(t) && /    sets by EM/.test(t) && /\r\n1 results; file JOINTS\.CSV\r\n$/.test(t), t);
  check('... saved from inside a script, which goes on after it', /the report is in SITE\.TXT\nafter the report\n/.test(o), o); }
fs.writeFileSync(path.join(work, 'BAD.GCT'), '.gcs 1\r\nline one\r\n.x = 1 +\r\n');
o = runText('gcs 1\nsets auto\nreport save "B.TXT" template "BAD.GCT"\n', 'JOINTS.CSV', [], 'T.GCS');
check('a template\'s error: its own line, and the script stops there', /^the sets are[^\n]*\nBAD\.GCT line 3, col 9: the line ends where a value was expected\n  \.x = 1 \+\n          \^/.test(o), o);
fs.writeFileSync(path.join(work, 'NODOT.GCT'), 'Report\r\n');
o = runText('gcs 1\nsets auto\nreport save "B.TXT" template "NODOT.GCT"\n', 'JOINTS.CSV', [], 'T.GCS');
check('a template without .gcs 1 first: refused, saying so', /a template's first line is \.gcs 1/.test(o), o);
fs.writeFileSync(path.join(work, 'RT.SCR'), 'report template copy MINE.GCT\r\nsets auto\r\nkinematic 135/60\r\nreport save A.TXT\r\nreport save B.TXT template MINE.GCT\r\nreport template MINE.GCT\r\nreport save C.TXT\r\nreport template\r\nreport template default\r\nreport template NODOT.GCT\r\n');
const rto = star(['JOINTS.CSV', '/RUN', 'RT.SCR', '/BATCH']);
check('report template T.GCT: reports from then on made by it; alone, says which; default, StarStereo\'s own; one without .gcs 1 refused',
  fs.existsSync(path.join(work, 'C.TXT')) && fs.readFileSync(path.join(work, 'C.TXT')).equals(fs.readFileSync(path.join(work, 'A.TXT'))) &&
  /reports are made by MINE\.GCT from now on/.test(rto) && /reports are made by MINE\.GCT\n/.test(rto) && /reports are made by StarStereo's own template/.test(rto) &&
  /NODOT\.GCT: a template's first line is \.gcs 1/.test(rto), rto);
{ const a = fs.readFileSync(path.join(work, 'A.TXT')), b = fs.readFileSync(path.join(work, 'B.TXT')), m = fs.readFileSync(path.join(work, 'MINE.GCT'), 'latin1');
  check('report template copy FILE: the built-in template written out -- and used, the same report byte for byte', a.equals(b) && /^\.gcs 1\r\n/.test(m) && a.length > 1000, `${a.length} / ${b.length}`); }

// ---- /PIPE: a line in, its reply out -- what it said (a line starting with a dot given another), then ok or error ----
{
  const input = ['net wulff', '? 1/3', '? ".dotted"', 'frob', '? 1 +', 'add 045/30', 'run FACES.GCS', 'quit', 'net schmidt'].join('\r\n') + '\r\n';
  fs.copyFileSync(path.join(here, '..', 'docs', 'manual', 'scripts', 'FACES.GCS'), path.join(work, 'FACES.GCS'));
  const r = spawnSync(exe, ['JOINTS.CSV', '/PIPE'], { cwd: work, input, encoding: 'utf8' });
  const o = r.stdout.replace(/\r\n/g, '\n');
  check('/PIPE: each line answered, ok or error, a reply line starting with a dot doubled, quit ends it',
    o.startsWith('ok\n0.3333333333\nok\n..dotted\nok\nerror: frob? -- help lists the commands\nerror: ? line 1, col 4: the line ends where a value was expected\n1 added: 196 planes, 0 lines\nok\n') &&
    /\nerror: FACES\.GCS line 3, col 25: "140\/95" isn't a plane/.test(o) && o.endsWith('\nok\n') && !/net schmidt/.test(o) && (o.match(/^ok$/gm) || []).length === 5, o);
}

// ---- /PIPE: what a script prints that could read as a reply's end -- ok, error:, a dot -- given a dot ----
{
  fs.writeFileSync(path.join(work, 'OK.GCS'), 'gcs 1\nprint "ok"\nprint "error: not really"\nprint ".dot"\nprint "okay"\n');
  const r = spawnSync(exe, ['JOINTS.CSV', '/PIPE'], { cwd: work, input: 'run OK.GCS\r\n', encoding: 'utf8' });
  const o = r.stdout.replace(/\r\n/g, '\n');
  check('/PIPE: a printed ok, error: or dot line comes with a dot in front; the reply still ends at its own ok', o === '.ok\n.error: not really\n..dot\nokay\nok\n', o);
}

// ---- the help's examples are true: each "x  -> y" in `help functions`, worked out by ? x, gives y ----
{
  fs.writeFileSync(path.join(work, 'H.SCR'), 'help functions\r\n');
  const help = star(['JOINTS.CSV', '/RUN', 'H.SCR', '/BATCH']).split('\n').filter((l) => /^  .*  -> /.test(l)).map((l) => l.trim().split('  -> '));
  fs.writeFileSync(path.join(work, 'E.SCR'), help.map(([x]) => `? ${x}`).join('\r\n') + '\r\n');
  const got = star(['JOINTS.CSV', '/RUN', 'E.SCR', '/BATCH']).split('\n');
  const bad = help.filter(([x, y], i) => got[i] !== (/^"[^"]*"$/.test(y) ? y.slice(1, -1) : y)).map(([x, y]) => `${x}: says ${y}, gives ${got[help.findIndex((h) => h[0] === x)]}`);
  check(`help's examples: all ${help.length} give what they say`, help.length > 30 && !bad.length, bad.join('\n'));
}

// ---- the same scripts on DOS: STAR30.EXE itself (Watcom, a 386 with no coprocessor) in DOSBox, the same bytes out ----
{
  const os = await import('node:os');
  const runDos = path.join(process.env.SHOT_DOS ? path.dirname(process.env.SHOT_DOS) : path.join(os.homedir(), 'opt', 'jsdos'), 'run-dos.mjs');
  const dosExe = path.join(root, 'build', 'dos', 'STAR30.EXE');
  if (!fs.existsSync(runDos) || !fs.existsSync(dosExe)) console.log('skip  on DOS: no run-dos.mjs or build/dos/STAR30.EXE');
  else {
    const dd = path.join(work, 'dos');
    fs.mkdirSync(dd, { recursive: true });
    writeData(dd);
    fs.copyFileSync(dosExe, path.join(dd, 'STAR30.EXE'));
    for (const f of fs.readdirSync(G)) if (f.endsWith('.gcs')) fs.copyFileSync(path.join(G, f), path.join(dd, f.toUpperCase()));
    const names = Object.keys(GOLD);
    const cmds = names.map((nm, i) => `STAR30 ${GOLD[nm] || ''} /RUN ${nm.toUpperCase()}.GCS /BATCH > O${i}.TXT`).join('\n');
    const r = spawnSync(process.execPath, [runDos, dd, cmds, names.map((_, i) => `O${i}.TXT`).join(','), '600000'], { encoding: 'utf8', maxBuffer: 1 << 26 });
    let outs = null;
    try { outs = JSON.parse(r.stdout); } catch { outs = null; }
    if (!outs) check('on DOS: STAR30.EXE ran the scripts', false, r.stderr || r.stdout);
    else names.forEach((nm, i) => {
      const got = outs[`O${i}.TXT`] ? Buffer.from(outs[`O${i}.TXT`], 'base64').toString('utf8').replace(/\r\n/g, '\n') : '(not written)';
      const want = fs.readFileSync(path.join(G, nm + '.out'), 'utf8');
      const a = got.split('\n'), b = want.split('\n');
      let k = 0; while (k < a.length && a[k] === b[k]) k++;
      check(`on DOS: ${nm}.gcs, the same transcript from STAR30.EXE (386, no coprocessor)`, got === want, `first difference, line ${k + 1}:\n  DOS:    ${a[k]}\n  native: ${b[k]}`);
    });
  }
}

console.log(fails ? `${fails} of ${n} FAILED` : `all ${n} passed`);
process.exit(fails ? 1 : 0);
