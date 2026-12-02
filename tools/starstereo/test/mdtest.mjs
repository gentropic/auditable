#!/usr/bin/env node
// Markdown to RTF (core/mdrtf.c) on its own: each construct of the subset MDRTF.H names, checked in the RTF it makes;
// the characters (UTF-8 and Windows' 1252 alike); a picture (a placeable metafile) put in as \wmetafile8; and the
// whole of test/md/cases.md against its recorded RTF, byte for byte (node mdtest.mjs record: record it again).
//   node tools/starstereo/test/mdtest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const work = path.join(root, 'build', 'mdtest');
fs.rmSync(work, { recursive: true, force: true });
fs.mkdirSync(work, { recursive: true });
const exe = path.join(work, process.platform === 'win32' ? 'mdtest.exe' : 'mdtest');
const core = path.join(root, 'core');
execFileSync('clang', ['-std=c89', '-pedantic', '-Werror=declaration-after-statement', '-O2', '-Wall', '-Wno-deprecated-declarations', '-I' + core, '-o', exe, path.join(here, 'mdtest.c'), path.join(core, 'mdrtf.c'), path.join(core, 'fileio.c')], { stdio: 'inherit' });

let fails = 0, n = 0;
const check = (what, ok, detail) => { n++; console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}`); if (!ok) { fails++; if (detail !== undefined) console.log(String(detail).split('\n').map((l) => '        | ' + l).join('\n')); } };
const conv = (md, name = 'T') => {
  fs.writeFileSync(path.join(work, name + '.MD'), md);
  execFileSync(exe, [name + '.MD', name + '.RTF'], { cwd: work });
  return fs.readFileSync(path.join(work, name + '.RTF'), 'latin1');
};
const body = (r) => r.split('\n').slice(2).join('\n');                 // (the fonts and margins left out)
const balanced = (r) => (r.match(/(?<!\\)\{/g) || []).length === (r.match(/(?<!\\)\}/g) || []).length;

let r = conv('Title\n=====\n\nSecond\n------\n\n# One\n## Two ##\n###### Six\n####### seven\n');
check('headings: underlined (= and -), and # .. ###### (closing #s dropped; seven is a paragraph)',
  /\\fs36[^\n]*\\keepn Title\\par/.test(r) && /\\fs30[^\n]*\\keepn Second\\par/.test(r) && /\\fs36[^\n]*\\keepn One\\par/.test(r) && /\\fs30[^\n]*\\keepn Two\\par/.test(r)
  && /\\fs22[^\n]*\\keepn Six\\par/.test(r) && /\\sa120 ####### seven\\par/.test(r), body(r));

r = conv('a line\njoined to this\n\na break here  \nand here\\\nand none\n');
check('paragraphs: lines joined; two spaces or a backslash at the end break the line', /\\sa120 a line joined to this\\par/.test(r) && /a break here\\line and here\\line and none\\par/.test(r), body(r));

r = conv('- one\n- two\n  wrapped\n* three\n\n3. three\n4. four\n1) one\n');
check('lists: - * + bullets (a wrapped line continues its item), numbered ones counting on from the first',
  /\\'95\\tab one\\par/.test(r) && /\\'95\\tab two wrapped\\par/.test(r) && /\\'95\\tab three\\par/.test(r) && /3\.\\tab three\\par[\s\S]*4\.\\tab four\\par[\s\S]*5\.\\tab one\\par/.test(r), body(r));

r = conv('- an item\n\nafter the list\n\n- again\n\n    code after it\n\n# a heading\n\npara\n');
check('room above a paragraph or code that follows a list (a heading has its own)', /\\sb120\\sa120 after the list\\par/.test(r) && /\\li360\\sb120\\sa120\\keep code after it/.test(r) && /\\fs22\\sa120 para\\par/.test(r), body(r));

r = conv('para\n\n    S1 0.4866  axis 328/40\n     K  1.451\n\n    after a blank\n\n\nnext\n');
check('code: four spaces in, kept as they are (their spaces, a blank inside), a fixed-width font; the blanks after it dropped',
  /\\f2\\fs18[^\n]*\\keep S1 0\.4866  axis 328\/40\\line\n K  1\.451\\line\n\\line\nafter a blank\\par\n/.test(r) && /\\sa120 next\\par/.test(r), body(r));

r = conv('text\n    not code: a continuation\n');
check('an indented line after a paragraph continues it (not code)', /\\sa120 text not code: a continuation\\par/.test(r), body(r));

r = conv('above\n\n***\n\n---\n');
check('rules: *** and --- on their own', (r.match(/\\brdrb/g) || []).length === 2, body(r));

r = conv('**bold** and *italic* and _too_, a snake_case_name, 2*3*4 and \\*not\\* and `a*b{c}` and ** loose ** and *unclosed\n');
check('inline: bold, italic (* and _), not inside a word for _, escapes, a code span literal (its { } escaped), loose marks literal',
  balanced(r) && /\\b bold\\b0  and \\i italic\\i0  and \\i too\\i0 , a snake_case_name, 2\\i 3\\i0 4 and \*not\* and \{\\f2 a\*b\\\{c\\\}\} and \*\* loose \*\* and \*unclosed\\par/.test(r), body(r));

r = conv('**open bold *and italic\n');
check('marks with nothing to close them: literal, as CommonMark has them (none switched on)', balanced(r) && /\\sa120 \*\*open bold \*and italic\\par/.test(r), body(r));

r = conv(Buffer.concat([Buffer.from('UTF-8: a\u00e7a\u00ed \u2014 \u20ac 5 \u2192 x; 1252: ', 'utf8'), Buffer.from([0x61, 0xe7, 0x61, 0x20, 0x97]), Buffer.from(' {braces} \\back\n', 'latin1')]));
check("characters: UTF-8 and 1252 bytes alike (ç as \\'e7, — \\'97, € \\'80), past 1252 as \\u (→ \\u8594?); { } \\ escaped",
  /UTF-8: a\\'e7a\\'ed \\'97 \\'80 5 \\u8594\? x; 1252: a\\'e7a \\'97 \\\{braces\\\} \\\\back\\par/.test(r), body(r));

r = conv('节理 🌋\n');
check('characters past the BMP (an emoji) as its UTF-16 pair, a \\u each (🌋: \\u-10180?\\u-8437?); CJK as \\u (节: \\u-32126?)',
  /\\u-32126\?\\u29702\? \\u-10180\?\\u-8437\?\\par/.test(r), body(r));

r = conv('x'.repeat(3000) + '\nafter\n');
check('a line longer than the buffer: cut, and the next line still read', /\\sa120 x{100,}[^\n]*after\\par/.test(r) || /after\\par/.test(r), body(r).slice(0, 200));

{ // a picture: a placeable metafile (header: the box 0,0..2880,1440 at 1440 units/inch -> 2 x 1 inches), then a tiny body
  const h = Buffer.alloc(22);
  h.writeUInt32LE(0x9AC6CDD7, 0); h.writeInt16LE(0, 6); h.writeInt16LE(0, 8); h.writeInt16LE(2880, 10); h.writeInt16LE(1440, 12); h.writeUInt16LE(1440, 14);
  const meta = Buffer.from([1, 0, 9, 0, 0, 3, 12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0]);
  fs.writeFileSync(path.join(work, 'NET.WMF'), Buffer.concat([h, meta]));
  r = conv('before\n\n![The net, *poles*](NET.WMF)\n\n![gone](NONE.WMF)\n');
  const hex = meta.toString('hex');
  check('a picture: the metafile (its placeable header gone) as \\wmetafile8, 2 x 1 inches; the caption under it',
    /\{\\pict\\wmetafile8\\picw5080\\pich2540\\picwgoal2880\\pichgoal1440\n/.test(r) && r.replace(/\n/g, '').includes(hex) && !r.includes('d7cdc69a') && /\\i\\sa200 The net, \\i poles\\i0 \\i0\\par/.test(r), body(r));
  check('a picture not there: said so, in the text', /\[picture not found: NONE\.WMF\]/.test(r), body(r));
}

{ // the default name: IN with .RTF; a file not there: refused, said why
  fs.writeFileSync(path.join(work, 'NOTES.TXT'), '# Notes\n');
  const said = execFileSync(exe, ['NOTES.TXT'], { cwd: work, encoding: 'latin1' });
  check('no OUT given: IN with .RTF', fs.existsSync(path.join(work, 'NOTES.RTF')) && /made NOTES\.RTF from NOTES\.TXT/.test(said), said);
  let refused = '';
  try { execFileSync(exe, ['NOPE.TXT'], { cwd: work, encoding: 'latin1' }); } catch (e) { refused = e.stdout; }
  check("a file not there: refused, said why", /can't read NOPE\.TXT/.test(refused), refused);
}

{ // the whole of cases.md, recorded
  const src = path.join(here, 'md', 'cases.md'), gold = path.join(here, 'md', 'cases.rtf');
  r = conv(fs.readFileSync(src), 'CASES');
  if (process.argv[2] === 'record') { fs.writeFileSync(gold, r, 'latin1'); console.log('recorded test/md/cases.rtf'); }
  check('test/md/cases.md: the recorded RTF, byte for byte; balanced', balanced(r) && fs.existsSync(gold) && fs.readFileSync(gold, 'latin1') === r, 'node test/mdtest.mjs record, once the difference is checked');
}

console.log(fails ? `${fails} of ${n} FAILED` : `all ${n} passed`);
process.exit(fails ? 1 : 0);
