#!/usr/bin/env node
// SITE.MJS -- the StarStereo site, from release/site.html and what release.mjs built (node release/release.mjs first):
// the page with its downloads table and hashes filled in, the screenshots, the downloads themselves. Into build/pages/
// (or the folder given: the gentropic/StarStereo checkout).   node release/site.mjs [OUT]
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const dist = path.join(root, 'build', 'dist');
const out = path.resolve(process.argv[2] || path.join(root, 'build', 'pages'));
const repo = !!process.argv[2];                       // (the StarStereo checkout: the page, no binaries -- they are a release's)
if (!fs.existsSync(path.join(dist, 'SHA256SUMS.TXT'))) throw new Error('build/dist is empty: node release/release.mjs first');

// what each download is, in the table's order
const FILES = [
  ['starstereo.zip', 'Everything, in a folder: the three programs, Setup, the samples and scripts, and the MCP adapter'],
  ['starstereo-manual.pdf', "The User's Guide"],
  ['starstereo-manual-a5.pdf', "The User's Guide, the A5 print edition: the same book, laid out to print and bind"],
  ['starstereo-1440k-disk1.img', '3½-inch 1.44 MB, disk 1 of 2: Windows (StarStereo 93, Setup)'],
  ['starstereo-1440k-disk2.img', '3½-inch 1.44 MB, disk 2 of 2: DOS (StarStereo 3.0 and 1.9)'],
  ['starstereo-1440k-boot93.img', 'A disk that starts a PC (FreeDOS) with StarStereo 93: booted, it runs as 1.9; in Windows, the full program'],
  ['starstereo-1440k-boot30.img', 'A disk that starts a PC (FreeDOS) into StarStereo 3.0'],
  ['starstereo-2880k.img', '3½-inch 2.88 MB disk: everything'],
  ['starstereo-1200k-disk1.img', '5¼-inch 1.2 MB, disk 1 of 2: Windows'],
  ['starstereo-1200k-disk2.img', '5¼-inch 1.2 MB, disk 2 of 2: DOS'],
  ['starstereo-720k.img', '3½-inch 720 KB: the DOS editions, StarStereo 3.0 and 1.9'],
  ['starstereo-360k.img', '5¼-inch 360 KB: StarStereo 1.9, the Field Edition, alone'],
  ['starstereo-360k-boot.img', 'The same disk, which also starts a PC (FreeDOS) into the Field Edition'],
  ['freedos-kernel.zip', 'FreeDOS 1.3 kernel, with its source (GPLv2): on the disks that start a PC'],
  ['freedos-freecom.zip', 'FreeDOS 1.3 FreeCOM (COMMAND.COM), with its source (GPLv2)'],
];
const SHOTS = ['star93-welcome.png', 'star93-kin-planar.png', 'star19-welcome.png', 'star93-console-turned.png'];

for (const d of ['downloads', 'img']) { fs.rmSync(path.join(out, d), { recursive: true, force: true }); fs.mkdirSync(path.join(out, d), { recursive: true }); }
const size = (n) => { const b = fs.statSync(path.join(dist, n)).size; return b >= 1048576 ? `${(b / 1048576).toFixed(1)} MB` : `${Math.round(b / 1024)} KB`; };
const sha = (n) => crypto.createHash('sha256').update(fs.readFileSync(path.join(dist, n))).digest('hex');
const esc = (s) => s.replace(/&/g, '&amp;').replace(/</g, '&lt;');

const rows = [], hashes = [];
for (const [n, what] of FILES) {
  if (!fs.existsSync(path.join(dist, n))) throw new Error(`${n}: not in build/dist`);
  if (!repo) fs.copyFileSync(path.join(dist, n), path.join(out, 'downloads', n));
  rows.push(`  <tr><td><a href="downloads/${n}">${n}</a></td><td class="hide-narrow">${esc(what)}</td><td class="n">${size(n)}</td></tr>`);
  hashes.push(`  <tr><td class="mono">${n}</td><td class="hash">${sha(n)}</td></tr>`);
}
fs.copyFileSync(path.join(dist, 'SHA256SUMS.TXT'), path.join(out, repo ? 'SHA256SUMS.TXT' : 'downloads/SHA256SUMS.TXT'));
if (repo) {                                             /* the workflow that fetches the release's files at deploy */
  fs.rmSync(path.join(out, 'downloads'), { recursive: true, force: true });
  fs.mkdirSync(path.join(out, '.github', 'workflows'), { recursive: true });
  fs.copyFileSync(path.join(here, 'publish.yml'), path.join(out, '.github', 'workflows', 'publish.yml'));
}
for (const s of SHOTS) fs.copyFileSync(path.join(root, 'docs', 'manual', 'figures', 'shots', s), path.join(out, 'img', s));
// the icon: STAR93.EXE's own, as a PNG (the largest size the .ico holds)
execFileSync('python', ['-c', `from PIL import Image; im=Image.open(r'${path.join(root, 'build', 'win', 'star93.ico')}'); im.size=max(im.ico.sizes()); im.load(); im.save(r'${path.join(out, 'img', 'icon.png')}')`]);

const when = execFileSync('git', ['log', '-1', '--format=%cs'], { cwd: root, encoding: 'utf8' }).trim();
const page = fs.readFileSync(path.join(here, 'site.html'), 'utf8')
  .replace('{{rows}}', rows.join('\n')).replace('{{hashes}}', hashes.join('\n'))
  .replace('{{zipKB}}', String(Math.round(fs.statSync(path.join(dist, 'starstereo.zip')).size / 1024)))
  .replace('{{pdfMB}}', (fs.statSync(path.join(dist, 'starstereo-manual.pdf')).size / 1048576).toFixed(1))
  .replace('{{a5MB}}', (fs.statSync(path.join(dist, 'starstereo-manual-a5.pdf')).size / 1048576).toFixed(1))
  .replace('{{date}}', `built ${when}`)
  .replace(/\{\{size:([^}]+)\}\}/g, (m, n) => {           // a picture's own width and height (a PNG's IHDR)
    const b = fs.readFileSync(path.join(out, 'img', n));
    return `width="${b.readUInt32BE(16)}" height="${b.readUInt32BE(20)}"`;
  });
if (/\{\{/.test(page)) throw new Error('a {{field}} was left unfilled');
fs.writeFileSync(path.join(out, 'index.html'), page);
fs.writeFileSync(path.join(out, '.nojekyll'), '');
console.log(`the site in ${out}: index.html, ${SHOTS.length} pictures, ` + (repo ? `the workflow; the ${FILES.length} downloads go on a release (build/dist)` : `${FILES.length} downloads (a preview)`));
