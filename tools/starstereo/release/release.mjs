#!/usr/bin/env node
// RELEASE.MJS -- StarStereo's distribution, from the built programs (node build.mjs first): the disk sets, each format's
// images, a ZIP of the same files, and SHA256SUMS.TXT. Into build/dist/.
//   node release/release.mjs
//
// The sets (every file plain, as the guide promises -- each program runs from the disk as it is):
//   1440, 2880   one disk: everything
//   1200         two disks: Windows (StarStereo 93, Setup) and DOS (3.0, 1.9); the samples and scripts on both
//   720          one disk: the DOS editions (3.0, 1.9) -- StarStereo 93 comes on the others
//   360          one disk: the Field Edition alone -- the disk an 8086 took into the field
// PACKING.LST on each disk says what is on which (STAR93 /INSTALL reads it).
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import crypto from 'node:crypto';
import { fileURLToPath } from 'node:url';
import { makeFloppy, capacity, used } from './fat12.mjs';
import { writeData } from '../docs/manual/data.mjs';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
const out = path.join(root, 'build', 'dist');
fs.rmSync(out, { recursive: true, force: true });
fs.mkdirSync(out, { recursive: true });

// the date on every file and in the ZIP: the commit's, so the same source makes the same bytes
const when = new Date(execFileSync('git', ['log', '-1', '--format=%cI'], { cwd: root, encoding: 'utf8' }).trim());
const date = new Date(Date.UTC(when.getUTCFullYear(), when.getUTCMonth(), when.getUTCDate(), 12, 0, 0));

const crlf = (s) => Buffer.from(s.replace(/\r?\n/g, '\r\n'), 'latin1');
const bin = (p) => { const f = path.join(root, p); if (!fs.existsSync(f)) throw new Error(`${p}: build it first (node build.mjs)`); return fs.readFileSync(f); };
const text = (p) => crlf(fs.readFileSync(path.join(root, p), 'utf8'));

// the samples and scripts, as the guide uses them
const tmp = fs.mkdtempSync(path.join(out, 'samples-'));
writeData(tmp);
const samples = fs.readdirSync(tmp).filter((f) => /^[A-Z0-9_]{1,8}\.CSV$/.test(f)).sort().map((f) => ({ name: f, data: fs.readFileSync(path.join(tmp, f)) }));
fs.rmSync(tmp, { recursive: true, force: true });
const scripts = fs.readdirSync(path.join(root, 'docs', 'manual', 'scripts')).filter((f) => /\.(GCS|GCT)$/.test(f)).sort()
  .map((f) => ({ name: f, data: text(path.join('docs', 'manual', 'scripts', f)) }));

const F = (name, data) => ({ name, data });

// FreeDOS, for the disks that start a PC (release/freedos/README.md): the 1.3 packages, fetched once into
// build/freedos and checked; the kernel and FreeCOM from them; the boot sector SYS wrote
const FREEDOS = {
  'kernel.zip': '1efdba830a473891bf4c5c81e1858d86c247a0c2a03f00d69b5f40969c442905',
  'freecom.zip': '25fef0309e94e87b88b634452b780bd2821fb6d94b0d0e149ad97633ea7d6be7',
};
const fdDir = path.join(root, 'build', 'freedos');
fs.mkdirSync(fdDir, { recursive: true });
for (const [z, want] of Object.entries(FREEDOS)) {
  const p = path.join(fdDir, z);
  if (!fs.existsSync(p)) {
    const r = await fetch(`https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.3/base/${z}`);
    if (!r.ok) throw new Error(`FreeDOS ${z}: ${r.status}`);
    fs.writeFileSync(p, Buffer.from(await r.arrayBuffer()));
  }
  const got = crypto.createHash('sha256').update(fs.readFileSync(p)).digest('hex');
  if (got !== want) throw new Error(`FreeDOS ${z}: not the package expected (${got})`);
}
const unzip1 = (zip, member, dir = fdDir) => {           // one member of a ZIP (stored or deflated)
  const b = fs.readFileSync(path.join(dir, zip));
  for (let o = 0; o < b.length - 4; ) {
    if (b.readUInt32LE(o) !== 0x04034b50) break;
    const how = b.readUInt16LE(o + 8), csize = b.readUInt32LE(o + 18), nl = b.readUInt16LE(o + 26), xl = b.readUInt16LE(o + 28);
    const name = b.toString('latin1', o + 30, o + 30 + nl), d = o + 30 + nl + xl;
    if (name.toUpperCase() === member) return how === 8 ? zlib.inflateRawSync(b.subarray(d, d + csize)) : b.subarray(d, d + csize);
    o = d + csize;
  }
  throw new Error(`${member} not in ${zip}`);
};
// FreeCOM goes on the disks packed by UPX 4.2.4 (85,480 bytes -> about 67 KB: the 1.44 MB disk's room). UPX is fetched
// once into build/upx and checked like the packages; the packed copy is unpacked again and must be the same program:
// the same bytes, header and image and FreeCOM's strings after it, but for the relocation table, which UPX writes back
// normalised -- each entry must still point at the same place. Anything else and the release stops.
const UPX = { zip: 'upx-4.2.4-win64.zip', exe: 'UPX-4.2.4-WIN64/UPX.EXE', version: 'upx 4.2.4',
  url: 'https://github.com/upx/upx/releases/download/v4.2.4/upx-4.2.4-win64.zip',
  sha256: '22e9ef20e4c72aad85e32c71cbc9c086436c179456382aa75c0c24868456a671' };
async function upxExe() {
  const dir = path.join(root, 'build', 'upx'), exe = path.join(dir, 'upx.exe');
  if (process.env.UPX) {                                   // elsewhere than Windows: a UPX of the same version, named
    const v = execFileSync(process.env.UPX, ['--version'], { encoding: 'utf8' }).split('\n')[0].trim();
    if (v !== UPX.version) throw new Error(`UPX=${process.env.UPX} is ${v}, not ${UPX.version}`);
    return process.env.UPX;
  }
  if (process.platform !== 'win32') throw new Error(`packing FreeCOM needs ${UPX.version}: set UPX to one`);
  fs.mkdirSync(dir, { recursive: true });
  const z = path.join(dir, UPX.zip);
  if (!fs.existsSync(z)) {
    const r = await fetch(UPX.url);
    if (!r.ok) throw new Error(`${UPX.zip}: ${r.status}`);
    fs.writeFileSync(z, Buffer.from(await r.arrayBuffer()));
  }
  const got = crypto.createHash('sha256').update(fs.readFileSync(z)).digest('hex');
  if (got !== UPX.sha256) throw new Error(`${UPX.zip}: not the one expected (${got})`);
  if (!fs.existsSync(exe)) fs.writeFileSync(exe, unzip1(UPX.zip, UPX.exe, dir));
  return exe;
}
function sameProgram(a, b) {                               // two MZ files: equal but for how the relocations are written
  const h = (x) => ({ n: x.readUInt16LE(6), at: x.readUInt16LE(0x18) });
  const ha = h(a), hb = h(b);
  if (a.length !== b.length || ha.n !== hb.n || ha.at !== hb.at) return 'the sizes differ';
  const end = ha.at + 4 * ha.n;
  for (let i = 0; i < a.length; i++) if ((i < ha.at || i >= end) && a[i] !== b[i]) return `byte ${i} differs`;
  const lin = (x) => Array.from({ length: ha.n }, (_, k) => x.readUInt16LE(ha.at + 4 * k + 2) * 16 + x.readUInt16LE(ha.at + 4 * k)).sort((p, q) => p - q);
  const la = lin(a), lb = lin(b);
  for (let k = 0; k < ha.n; k++) if (la[k] !== lb[k]) return `relocation ${k} points elsewhere`;
  return null;
}
async function packCom(plain) {
  const exe = await upxExe(), t = fs.mkdtempSync(path.join(out, 'upx-'));
  const p = path.join(t, 'PLAIN.COM'), q = path.join(t, 'PACKED.COM'), r = path.join(t, 'BACK.COM');
  fs.writeFileSync(p, plain);
  execFileSync(exe, ['-q', '--best', '--8086', '-o', q, p], { stdio: 'ignore' });
  execFileSync(exe, ['-q', '-d', '-o', r, q], { stdio: 'ignore' });
  const packed = fs.readFileSync(q), why = sameProgram(plain, fs.readFileSync(r));
  fs.rmSync(t, { recursive: true, force: true });
  if (why) throw new Error(`FreeCOM packed and unpacked is not FreeCOM: ${why}`);
  return packed;
}
const BOOT = fs.readFileSync(path.join(here, 'freedos', 'BOOTFD.BIN'));
const FD = [F('KERNEL.SYS', unzip1('kernel.zip', 'BIN/KERNL86.SYS')), F('COMMAND.COM', await packCom(unzip1('freecom.zip', 'BIN/COMMAND.COM'))),
  F('FREEDOS.TXT', text('release/freedos/FREEDOS.TXT'))];
const FD93 = [F('AUTOEXEC.BAT', text('release/freedos/AUTOEXEC.B93'))];
const FD30 = [F('AUTOEXEC.BAT', text('release/freedos/AUTOEXEC.B30'))];
const FDFIELD = [F('AUTOEXEC.BAT', text('release/freedos/AUTOEXEC.360'))];
const WIN = [F('SETUP.EXE', bin('build/win/SETUP.EXE')), F('STAR93.EXE', bin('build/win/STAR93.EXE')), F('STAR93.INI', Buffer.alloc(0))];
const DOS = [F('STAR30.EXE', bin('build/dos/STAR30.EXE')), F('STAR19.EXE', bin('build/field/STAR19.EXE')),
  F('HELP.MOD', bin('build/field/HELP.MOD')), F('COM.MOD', bin('build/field/COM.MOD')), F('EXPORT.MOD', bin('build/field/EXPORT.MOD')),
  F('README19.TXT', text('field/README.TXT'))];
const DOCS = [F('README.TXT', text('release/README.TXT')), F('NOTE2026.TXT', text('release/NOTE2026.TXT')), F('LICENSE.TXT', text('release/LICENSE.TXT'))];
const INSTALL = F('INSTALL.BAT', text('release/INSTALL.BAT'));

// PACKING.LST: every file once, with its disk and its part
function packing(disks) {
  const lines = ['; PACKING.LST -- what is on the StarStereo disks, and which (STAR93 /INSTALL reads it)', ';', '; disk N  what it holds', '; FILE  DISK  PART (windows: always; dos: if asked for)'];
  disks.forEach((d, i) => lines.push(`disk ${i + 1} ${d.what}`));
  const seen = new Set();
  disks.forEach((d, i) => d.files.forEach((f) => {
    if (seen.has(f.name) || f.name === 'PACKING.LST') return;
    seen.add(f.name);
    lines.push(`${f.name.padEnd(13)}${i + 1}  ${d.dos?.has(f.name) ? 'dos' : 'windows'}`);
  }));
  return crlf(lines.join('\n') + '\n');
}
const dosNames = new Set(DOS.map((f) => f.name)), winNames = new Set(WIN.map((f) => f.name));

const SETS = [
  { id: '1440', label: '3½-inch 1.44 MB', boots: [
    // (a disk that starts a PC carries one program: STAR93 -- booted, its DOS part, 1.9; in Windows, the full program --
    // or STAR30, for the one who lives in DOS)
    { tag: '93', files: [...FD, ...FD93], keep: (f) => !dosNames.has(f.name) && f.name !== 'INSTALL.BAT' || f.name === 'README19.TXT', note: 'StarStereo 93 (booted, it runs as 1.9)' },
    { tag: '30', files: [...FD, ...FD30], keep: (f) => !winNames.has(f.name) && !['STAR19.EXE', 'HELP.MOD', 'COM.MOD', 'EXPORT.MOD', 'README19.TXT'].includes(f.name), note: 'StarStereo 3.0' }],
  disks: [{ what: 'StarStereo', files: [...DOCS, ...WIN, ...DOS, INSTALL, ...samples, ...scripts] }] },
  { id: '2880', label: '3½-inch 2.88 MB', disks: [{ what: 'StarStereo', files: [...DOCS, ...WIN, ...DOS, INSTALL, ...samples, ...scripts] }] },
  { id: '1200', label: '5¼-inch 1.2 MB', disks: [
    { what: 'Windows', files: [...DOCS, ...WIN, ...samples, ...scripts] },
    { what: 'DOS', files: [...DOS, INSTALL, F('README.TXT', text('release/README.TXT')), ...samples, ...scripts] }] },
  // (720 KB: the DOS editions alone. StarStereo 93 needs a 386 for Win32s, and a 386 of 1993 came with a 1.44 MB
  // drive; the 720 KB drive is the older PC's and the laptop's -- 3.0's and 1.9's)
  { id: '720', label: '3½-inch 720 KB, the DOS editions', disks: [
    { what: 'StarStereo 3.0 and 1.9, for DOS', files: [...DOCS, ...DOS, INSTALL, ...samples, ...scripts] }] },
  { id: '360', label: '5¼-inch 360 KB, the Field Edition', field: true, boots: [{ tag: '', files: [...FD, ...FDFIELD], keep: () => true, note: '' }], disks: [
    { what: 'StarStereo 1.9, the Field Edition', files: [F('README.TXT', text('field/README.TXT')), F('NOTE2026.TXT', text('release/NOTE2026.TXT')),
      F('LICENSE.TXT', text('release/LICENSE.TXT')), ...DOS.filter((f) => f.name !== 'STAR30.EXE' && f.name !== 'README19.TXT'), ...samples] }] },
];

const made = [];
for (const set of SETS) {
  set.disks.forEach((d) => { d.dos = dosNames; });
  const list = set.field ? null : packing(set.disks);
  set.disks.forEach((d, i) => for_each_kind(set, d, i, list));
}
// each disk plain; a set with set.boots also as disks that start a PC (-bootTAG: FreeDOS's files first, as SYS puts
// them, then the disk's files that boot keeps)
function for_each_kind(set, d, i, list) {
  for (const boot of [null, ...(set.boots || [])]) {
    const own = boot ? d.files.filter(boot.keep) : d.files;
    const lst = boot && list ? packing([{ ...d, files: own }]) : list;
    const files = [...(boot ? boot.files : []), ...own, ...(lst ? [F('PACKING.LST', lst)] : [])];
    const names = files.map((f) => f.name);
    const dup = names.find((n, k) => names.indexOf(n) !== k);
    if (dup) throw new Error(`${set.id} disk ${i + 1}: ${dup} twice`);
    const u = used(set.id, files), cap = capacity(set.id);
    if (u > cap) throw new Error(`${set.id} disk ${i + 1}${boot ? ' (boot)' : ''} doesn't fit: ${u} of ${cap} bytes`);
    const label = set.field ? 'STARSTER 19' : set.disks.length > 1 ? `STARSTEREO${i + 1}` : 'STARSTEREO';
    const img = makeFloppy(set.id, files, { label, date, boot: boot ? BOOT : null });
    const name = `starstereo-${set.id}k${set.disks.length > 1 ? `-disk${i + 1}` : ''}${boot ? `-boot${boot.tag}` : ''}.img`;
    fs.writeFileSync(path.join(out, name), img);
    made.push({ name, note: `${set.label}${set.disks.length > 1 ? `, disk ${i + 1} of ${set.disks.length} (${d.what})` : ''}${boot ? `, starts a PC (FreeDOS)${boot.note ? ': ' + boot.note : ''}` : ''}`, free: cap - u });
  }
}

// the ZIP: the 1.44 MB disk's files, in a folder of their own (stored by deflate; the same date on each)
function zip(files, folder) {
  const parts = [], dir = [];
  let off = 0;
  const t = ((date.getUTCHours() << 11) | (date.getUTCMinutes() << 5)), dd = (((date.getUTCFullYear() - 1980) << 9) | ((date.getUTCMonth() + 1) << 5) | date.getUTCDate());
  for (const f of files) {
    const name = Buffer.from(`${folder}/${f.name}`, 'latin1'), z = zlib.deflateRawSync(f.data, { level: 9 }), crc = zlib.crc32(f.data);
    const h = Buffer.alloc(30); h.writeUInt32LE(0x04034b50, 0); h.writeUInt16LE(20, 4); h.writeUInt16LE(0, 6); h.writeUInt16LE(8, 8);
    h.writeUInt16LE(t, 10); h.writeUInt16LE(dd, 12); h.writeUInt32LE(crc, 14); h.writeUInt32LE(z.length, 18); h.writeUInt32LE(f.data.length, 22);
    h.writeUInt16LE(name.length, 26); h.writeUInt16LE(0, 28);
    const c = Buffer.alloc(46); c.writeUInt32LE(0x02014b50, 0); c.writeUInt16LE(20, 4); c.writeUInt16LE(20, 6); c.writeUInt16LE(0, 8); c.writeUInt16LE(8, 10);
    c.writeUInt16LE(t, 12); c.writeUInt16LE(dd, 14); c.writeUInt32LE(crc, 16); c.writeUInt32LE(z.length, 20); c.writeUInt32LE(f.data.length, 24);
    c.writeUInt16LE(name.length, 28); c.writeUInt32LE(off, 42);
    parts.push(h, name, z); dir.push(c, name);
    off += 30 + name.length + z.length;
  }
  const cd = Buffer.concat(dir), e = Buffer.alloc(22);
  e.writeUInt32LE(0x06054b50, 0); e.writeUInt16LE(files.length, 8); e.writeUInt16LE(files.length, 10); e.writeUInt32LE(cd.length, 12); e.writeUInt32LE(off, 16);
  return Buffer.concat([...parts, cd, e]);
}
const all = SETS[0].disks[0].files;
// (and the MCP adapter, a modern piece with a long name: the ZIP's, not the disks')
fs.writeFileSync(path.join(out, 'starstereo.zip'), zip([...all, F('PACKING.LST', packing(SETS[0].disks)),
  F('starstereo_mcp.py', fs.readFileSync(path.join(root, 'mcp', 'starstereo_mcp.py')))], 'STARSTEREO'));
made.unshift({ name: 'starstereo.zip', note: 'the same files as the 1.44 MB disk, in a folder' });
for (const z of Object.keys(FREEDOS)) {                  // FreeDOS's packages, sources inside: the GPL's source, beside the disks
  const n = `freedos-${z}`;
  fs.copyFileSync(path.join(fdDir, z), path.join(out, n));
  made.push({ name: n, note: 'FreeDOS 1.3 package, with its source (GPLv2), for the disks that start a PC' });
}

// the manuals, if they have been built: the guide to read on a screen, and the A5 print edition
for (const [n, note] of [['starstereo-manual.pdf', "the User's Guide"], ['starstereo-manual-a5.pdf', "the User's Guide, the A5 print edition"]]) {
  const pdf = path.join(root, 'docs', 'manual', 'build', n);
  if (fs.existsSync(pdf)) { fs.copyFileSync(pdf, path.join(out, n)); made.push({ name: n, note }); }
}

const sums = made.map((m) => `${crypto.createHash('sha256').update(fs.readFileSync(path.join(out, m.name))).digest('hex')}  ${m.name}`);
fs.writeFileSync(path.join(out, 'SHA256SUMS.TXT'), sums.join('\n') + '\n');
for (const m of made) console.log(`${m.name.padEnd(30)} ${String(fs.statSync(path.join(out, m.name)).size).padStart(9)}  ${m.note}${m.free !== undefined ? `  (${(m.free / 1024).toFixed(0)} KB free)` : ''}`);
console.log(`into ${path.relative(root, out)}, dated ${date.toISOString().slice(0, 10)}; SHA256SUMS.TXT`);
