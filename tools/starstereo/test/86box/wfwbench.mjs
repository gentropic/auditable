const U = Buffer.from('节理', 'utf8').toString('latin1');
// WFWBENCH -- StarStereo 93 (Win32s) timed under Windows for Workgroups 3.11 on an emulated 386DX/33 in 86Box.
// The machine: the QEMU box's C: (DOS 6.22 + WfW 3.11 + Win32s 1.30c) converted to a raw image, C:\BENCH put on it,
// AUTOEXEC.BAT ending in WIN with SYSTEM.INI's shell= RUNNER.EXE (a Win16 timer, runner.c), which runs each test in
// RUN.TXT and writes the times into C:\BENCH\TIMES.TXT, then leaves Windows. TICKC.COM brackets the WIN session on
// the BIOS clock. 86Box runs until "END" is in TIMES.TXT (read from the image on the host), then is killed by PID.
// Needs: 86Box at ~/opt/86box (its ROMs there, never in this repo) and the base image, ~/opt/86box/vms/ss-wfw-base/
// c-active.img (DOS 6.22 + WfW 3.11 + Win32s, licensed media: built by hand, never in this repo; WFW_BASE=... to move it).
// The editions built first (node build.mjs). The VM is ~/opt/86box/vms/ss-wfw-386, a fresh copy of the base each run.
// STARLOG is set, so STAR93's own timings (each count, net picture, layout) come back in build/86box/w31_LOG.TXT.
//   node tools/starstereo/test/86box/wfwbench.mjs [secs] [memKB] [tests]   tests: a comma list of labels (default: all)
//   SHOTS=1 takes a screenshot every 5 s into build/86box/shots; HOLD=<ms> keeps each window open that long
import fs from 'node:fs';
import zlib from 'node:zlib';
import os from 'node:os';
import path from 'node:path';
import { spawn, execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { Fat16 } from './fat16.mjs';
import { make, out } from './make.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const ss = path.join(here, '..', '..');
make();
const BOX = path.join(os.homedir(), 'opt', '86box', '86Box.exe');
const limit = Number(process.argv[2] || 900), memKB = Number(process.argv[3] || 4096), only = process.argv[4] ? process.argv[4].split(',') : null;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const crlf = (s) => Buffer.from(s.replace(/\r?\n/g, '\r\n'), 'latin1');

// ---- the data: JOINTS (195 planes) and the DOS bench's 2,000 (the same generator, the same file)
const joints = fs.readFileSync(path.join(ss, 'build', 'cmdtest', 'JOINTS.CSV'));
let seed = 1;
const rnd = () => ((seed = (seed * 1103515245 + 12345) >>> 0) / 4294967296);
const big = ['dipdir,dip'];
for (let i = 0; i < 2000; i++) {
  const s = [[120, 65], [200, 40], [330, 75], [0, 0]][i % 4];
  const dd = s[1] ? (s[0] + (rnd() - 0.5) * 30 + 360) % 360 : rnd() * 360, d = s[1] ? Math.min(90, Math.max(0, s[1] + (rnd() - 0.5) * 20)) : rnd() * 90;
  big.push(`${Math.round(dd)},${Math.round(d)}`);
}
// a document (.SSD) of a CSV's planes with a contour method on: what STAR93 opens with the contours drawn
function ssd(name, csvText, contours) {
  const rows = csvText.toString('latin1').split(/\r?\n/).slice(1).filter((l) => /\d/.test(l)).map((l) => { const [a, b] = l.split(','); return `plane,${+a},${+b},`; });
  return `; StarStereo 93 document\n[StarStereo]\nversion=1\nprojection=schmidt\n\n[dataset 1]\nname=${name}\nsource=${name}\nconvention=dipdir\nstatistics=planes\n` +
    `shown=1\npoints=1\ncircles=auto\ncontours=${contours}\neigenvectors=1\nslip arrows=1\npt axes=0\ncolour=1\ncircle colour=green\n\n` +
    `[data 1]\ntype,dip_dir_or_trend,dip_or_plunge,label\n${rows.join('\n')}\n`;
}
const B = 'C:\\BENCH\\', S93 = B + 'STAR93.EXE', SP = B + 'OUT\\SAVE.PIC\\';
const dist = path.join(ss, 'build', 'dist'), FLOPPY = ['starstereo-1440k-disk1.img', 'starstereo-1440k-disk2.img'];   // (node release/release.mjs)
function floppyFiles(file) {                          // a FAT12 floppy's root files: { NAME.EXT: bytes }
  if (!fs.existsSync(file)) return null;
  const d = fs.readFileSync(file), bps = d.readUInt16LE(11), spc = d[13], res = d.readUInt16LE(14), nf = d[16], nr = d.readUInt16LE(17), spf = d.readUInt16LE(22);
  const fat = res * bps, root = (res + nf * spf) * bps, data = root + nr * 32, cb = spc * bps, files = {};
  const next = (c) => { const v = d.readUInt16LE(fat + Math.floor(c * 1.5)); return c & 1 ? v >> 4 : v & 0xFFF; };
  for (let i = 0; i < nr; i++) {
    const e = root + i * 32;
    if (d[e] === 0) break;
    if (d[e] === 0xE5 || d[e + 11] & 0x18) continue;
    const name = d.toString('latin1', e, e + 8).trim() + (d.toString('latin1', e + 8, e + 11).trim() ? '.' + d.toString('latin1', e + 8, e + 11).trim() : '');
    const size = d.readUInt32LE(e + 28), parts = [];
    for (let c = d.readUInt16LE(e + 26), got = 0; c >= 2 && c < 0xFF8 && got < size; c = next(c), got += cb) parts.push(d.subarray(data + (c - 2) * cb, data + (c - 1) * cb));
    files[name] = Buffer.concat(parts).subarray(0, size);
  }
  return files;
}
const disk1 = floppyFiles(path.join(dist, FLOPPY[0])), disk2 = floppyFiles(path.join(dist, FLOPPY[1]));
const FILES = {
  'STAR93.EXE': fs.readFileSync(path.join(ss, 'build', 'win', 'STAR93.EXE')),
  'RUNNER.EXE': fs.readFileSync(path.join(out, 'RUNNER.EXE')),
  'TICKC.COM': fs.readFileSync(path.join(out, 'TICKC.COM')),
  'JOINTS.CSV': joints,
  'BIG.CSV': crlf(big.join('\n') + '\n'),
  'KAMB.SSD': crlf(ssd('JOINTS.CSV', joints, 'kamb')),
  'MKAMB.SSD': crlf(ssd('JOINTS.CSV', joints, 'modified kamb')),
  'KERNEL.SSD': crlf(ssd('JOINTS.CSV', joints, 'kernel')),
  'BIGKAMB.SSD': crlf(ssd('BIG.CSV', crlf(big.join('\n')), 'kamb')),
  'REP.SCR': crlf(`diary ${B}OUT\\R.TXT\nreport\nquit\n`),
  'BIGREP.SCR': crlf(`diary ${B}OUT\\BR.TXT\nreport\nquit\n`),
  'EPS.SCR': crlf(`eps ${B}OUT\\K.EPS\nquit\n`),
  'PDF.SCR': crlf(`pdf ${B}OUT\\K.PDF\npdf ${B}OUT\\U.PDF\npdfa ${B}OUT\\A.PDF\nwmf ${B}OUT\\K.WMF\nquit\n`),
  'Q.SCR': crlf('quit\n'),
  'U8.CSV': fs.readFileSync(path.join(here, 'U8.CSV')),
  [U + '.CSV']: fs.readFileSync(path.join(here, 'U8.CSV')),
  'STAR30.EXE': fs.readFileSync(path.join(ss, 'build', 'dos', 'STAR30.EXE')),
  // calls 196 deep answered, a call without end stopped at 200 with its message (Win32s' stack: 4a7cf34e's 544 B a level)
  'DEEP.GCS': crlf('gcs 1\nfunction down(n)\n  if n == 0 then return 0\n  return 1 + down(n - 1)\nend function\nprint "deep", down(195)\n'),
  'LOOP.GCS': crlf('gcs 1\nfunction f(x)\n  return f(x)\nend function\nprint f(1)\n'),
  'DEEP.SCR': crlf(`diary ${B}OUT\\DEEP.TXT\nrun ${B}DEEP.GCS\nrun ${B}LOOP.GCS\nquit\n`),
  // PNG from the console: the net at the window's size and at 2000 x 1400, Kalsbeek's contours, the rose as figure 2
  'PNG.SCR': crlf(`diary ${B}OUT\\P.TXT\npng ${B}OUT\\NET.PNG\npng ${B}OUT\\BIG.PNG 2000 1400\ncontour kalsbeek\npng ${B}OUT\\KAL.PNG\nrose\npng ${B}OUT\\ROSE.PNG figure 2\nquit\n`),
  'KERNEL.GCS': crlf('gcs 1\ncontour kernel\n'),
  'MODKAMB.GCS': crlf('gcs 1\ncontour modified\n'),
};
// STAR30 (DOS) from the same hard disk, before Windows: the DOS bench's tests, a baseline on the same machine
const DT = (label, cmd) => [`C:\\BENCH\\TICKC ${label}.a`, cmd, `C:\\BENCH\\TICKC ${label}.b`];
const DOS = process.env.NODOS ? [] : [...DT('d-net', 'STAR30 JOINTS.CSV /BATCH /PDF NUL >NUL'), ...DT('d-kamb', 'STAR30 JOINTS.CSV /KAMB /BATCH /PDF NUL >NUL'),
  ...DT('d-modkamb', 'STAR30 JOINTS.CSV /RUN MODKAMB.GCS /BATCH /PDF NUL >NUL'), ...DT('d-kernel', 'STAR30 JOINTS.CSV /RUN KERNEL.GCS /BATCH /PDF NUL >NUL')];   // (NODOS=1: Windows only)
// label | the main window's class (- none: it closes itself) | the command line
const TESTS = [
  ['progman', 'Progman', 'C:\\WINDOWS\\PROGMAN.EXE'],
  ['empty1', 'StarStereoFrame', S93],
  ['empty2', 'StarStereoFrame', S93],
  ['quit', '-', `${S93} /RUN ${B}Q.SCR`],
  ['net', 'StarStereoFrame', `${S93} ${B}JOINTS.CSV`],
  ['u8', 'StarStereoFrame', `${S93} ${B}U8.CSV`],
  ['report', '-', `${S93} ${B}JOINTS.CSV /RUN ${B}REP.SCR`],
  ['kamb', 'StarStereoFrame', `${S93} ${B}KAMB.SSD`],
  ['kamb-pdf', '-', `${S93} ${B}KAMB.SSD /RUN ${B}PDF.SCR`],
  ['u8-pdf', '-', `${S93} ${B}U8.CSV /RUN ${B}PDF.SCR`],
  ['kamb-eps', '-', `${S93} ${B}KAMB.SSD /RUN ${B}EPS.SCR`],
  ['modkamb', 'StarStereoFrame', `${S93} ${B}MKAMB.SSD`],
  ['kernel', 'StarStereoFrame', `${S93} ${B}KERNEL.SSD`],
  ['big-net', 'StarStereoFrame', `${S93} ${B}BIG.CSV`],
  ['big-report', '-', `${S93} ${B}BIG.CSV /RUN ${B}BIGREP.SCR`],
  ['big-kamb', 'StarStereoFrame', `${S93} ${B}BIGKAMB.SSD`],
  // driven (runner.c's steps; checked after the run): the old common dialog's Save picture, in a folder with a dot
  ['deep', '-', `${S93} /RUN ${B}DEEP.SCR`],
  ['png', '-', `${S93} ${B}JOINTS.CSV /RUN ${B}PNG.SCR`],
  ['savepic', 'StarStereoFrame', `${S93} ${B}JOINTS.CSV`, ['wait=StarStereoFrame', 'calm=1500',
    ...[['A', 0], ['B', 1], ['C.PNG', 1]].flatMap(([n, t]) => ['cmd=1002', `save=${SP}${n},${t}`, 'calm=1500', 'nobox=2000']),
    'cmd=1002', `save=${SP}A,0`, 'box=7', 'calm=1500', 'cmd=1002', `save=${SP}A,0`, 'box=6', 'calm=1500', 'nobox=2000'].join(';')],
  // Setup from the two-disk 1.44 MB set: disk 1 in B: (in A: the BIOS would try to start from it), its dialog OK'd,
  // disk 2's question Cancelled (86Box can't change a floppy from here); then disk 2's half as Setup's own second
  // step runs it, its files in C:\BENCH\DISK2 (read off the disk 2 image on the host)
  ['setup', '-', 'B:\\SETUP.EXE', ['exec=C:\\WINDOWS\\PROGMAN.EXE', 'box=1', 'box=2', 'box=1', 'wait=StarStereoFrame', 'calm=1500', 'close=StarStereoFrame'].join(';')],
  ['setup2', '-', `C:\\STAR93\\STAR93.EXE /INSTALL-FROM ${B}DISK2\\ 1 0 0 0 1`, ['box=1', 'calm=3000', 'close=StarStereoFrame', 'close=Progman'].join(';')],
].filter(([l]) => !only || only.includes(l));

// ---- the VM: a fresh copy of the base image each run (the base is never booted)
const base = process.env.WFW_BASE || path.join(os.homedir(), 'opt', '86box', 'vms', 'ss-wfw-base', 'c-active.img');
const vm = path.join(os.homedir(), 'opt', '86box', 'vms', 'ss-wfw-386');
fs.rmSync(vm, { recursive: true, force: true });
fs.mkdirSync(path.join(vm, 'nvr'), { recursive: true });
const C = 1015, H = 16, SPT = 63;                     // the QEMU disk's geometry (BPB: 16 heads, 63 sectors; 1,022,112 sectors used)
const img = path.join(vm, 'c.img');
{ const src = fs.openSync(base, 'r'), dst = fs.openSync(img, 'w'), n = C * H * SPT * 512, buf = Buffer.alloc(1 << 20);
  for (let at = 0; at < n; at += buf.length) { const k = fs.readSync(src, buf, 0, Math.min(buf.length, n - at), at); fs.writeSync(dst, buf, 0, k, at); }
  fs.closeSync(src); fs.closeSync(dst); }
const f = new Fat16(img);
f.mkdir('BENCH'); f.mkdir('BENCH\\OUT'); f.mkdir('BENCH\\FONTS'); f.mkdir('BENCH\\OUT\\SAVE.PIC');
for (const [n, d] of Object.entries(FILES)) f.write('BENCH\\' + n, d);
if (disk2) { f.mkdir('BENCH\\DISK2'); for (const [n, d] of Object.entries(disk2)) f.write('BENCH\\DISK2\\' + n, d); }
f.write('BENCH\\RUN.TXT', crlf(TESTS.map((t) => t.slice(0, 3).join('|') + (t[3] ? '|!' + t[3] : process.env.HOLD && t[1] !== '-' ? '|' + process.env.HOLD : '')).join('\n') + '\n'));
f.write('BENCH\\BENCH.BAT', crlf(['@ECHO OFF', 'C:\\BENCH\\TICKC BOOT', 'C:', 'CD \\BENCH', ...DOS, 'CD \\', 'SET STARLOG=C:\\BENCH\\OUT\\LOG.TXT', 'C:\\BENCH\\TICKC win.a', 'WIN', 'C:\\BENCH\\TICKC win.b',
  'C:\\BENCH\\TICKC END', 'ECHO done'].join('\n') + '\n'));
f.write('AUTOEXEC.BAT', Buffer.concat([f.read('AUTOEXEC.BAT'), crlf('C:\\BENCH\\BENCH.BAT\n')]));
f.write('WINDOWS\\SYSTEM.INI', Buffer.from(f.read('WINDOWS\\SYSTEM.INI').toString('latin1').replace(/^shell=.*$/im, 'shell=C:\\BENCH\\RUNNER.EXE'), 'latin1'));
f.close();

// ---- the CMOS: Arthur's saved asus386 setup, with drive C: made a user type (47) of the disk's geometry.
// This AMI BIOS keeps two checksums (both read off the saved file): 0x10..0x2D at 0x2E (big-endian), 0x34..0x3D at 0x3E.
const nvr = Buffer.from(fs.readFileSync(path.join(here, 'asus386.nvr')));
nvr[0x10] = 0x44;                       // A: and B: 1.44 MB (B: holds Setup's disk 1)
nvr[0x12] = 0xF0;                       // C: type in the extended byte; no D:
nvr[0x19] = 47; nvr[0x1A] = 0;
nvr.writeUInt16LE(C, 0x1B); nvr[0x1D] = H; nvr.writeUInt16LE(0xFFFF, 0x1E); nvr[0x20] = H > 8 ? 0x08 : 0; nvr.writeUInt16LE(C, 0x21); nvr[0x23] = SPT;
nvr[0x14] |= 0x01;
const memExt = Math.max(0, memKB - 1024);
nvr.writeUInt16LE(memExt, 0x17); nvr.writeUInt16LE(memExt, 0x30);
{ let s = 0; for (let i = 0x10; i <= 0x2D; i++) s += nvr[i]; nvr[0x2E] = (s >> 8) & 255; nvr[0x2F] = s & 255;
  let e = 0; for (let i = 0x34; i <= 0x3D; i++) e += nvr[i]; nvr[0x3E] = (e >> 8) & 255; nvr[0x3F] = e & 255; }
fs.writeFileSync(path.join(vm, 'nvr', 'asus386.nvr'), nvr);

const win = (p) => path.resolve(p);
fs.writeFileSync(path.join(vm, '86box.cfg'), `[General]
confirm_exit = 0
confirm_reset = 0
confirm_save = 0
vid_renderer = qt_software

[Machine]
machine = asus386
cpu_family = i386dx
cpu_speed = 33333333
cpu_multi = 1
cpu_use_dynarec = 0
mem_size = ${memKB}

[Video]
gfxcard = vga

[Input devices]
mouse_type = none

[Storage controllers]
hdc_1 = ide_isa

[Hard disks]
hdd_01_parameters = ${SPT}, ${H}, ${C}, 0, ide
hdd_01_fn = ${win(img)}
hdd_01_ide_channel = 0:0

[Floppy and CD-ROM drives]
fdd_01_type = 35_2hd
fdd_02_type = 35_2hd
${disk1 ? (fs.copyFileSync(path.join(dist, FLOPPY[0]), path.join(vm, FLOPPY[0])), `fdd_02_fn = ${win(path.join(vm, FLOPPY[0]))}\n`) : ''}`);

const t0 = Date.now();
const box = spawn(BOX, ['-P', win(vm), '-L', win(path.join(vm, 'log.txt'))], { stdio: 'ignore' });
console.log(`86Box pid ${box.pid}; ${memKB} KB; ${TESTS.length} tests`);
fs.writeFileSync(path.join(out, 'pid.txt'), String(box.pid));
let times = '', seen = '';
const read = () => { try { const g = new Fat16(img, 'r'); const t = g.read('BENCH\\TIMES.TXT'); fs.closeSync(g.fd); return t ? t.toString('latin1') : ''; } catch { return times; } };
while (Date.now() - t0 < limit * 1000) {
  await sleep(5000);
  if (process.env.SHOTS) try { fs.mkdirSync(path.join(out, 'shots'), { recursive: true }); execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', path.join(here, 'snap2.ps1'), String(box.pid), path.join(out, 'shots', `${String(Math.round((Date.now() - t0) / 1000)).padStart(4, '0')}.png`)], { stdio: 'ignore' }); } catch { /* */ }
  times = read();
  if (times !== seen) { process.stdout.write(times.slice(seen.length)); seen = times; }
  if (/^END /m.test(times)) break;
}
try { execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', path.join(here, 'snap2.ps1'), String(box.pid), path.join(out, 'last.png')], { stdio: 'ignore' }); } catch { /* */ }
execFileSync('taskkill', ['/PID', String(box.pid), '/F'], { stdio: 'ignore' });
await sleep(1500);
times = read();
fs.writeFileSync(path.join(out, `times-${memKB}.txt`), times);
for (const n of ['LOG.TXT', 'R.TXT', 'BR.TXT', 'K.PDF', 'U.PDF', 'A.PDF', 'K.WMF', 'K.EPS']) {   // what STAR93 wrote, copied out
  try { const g = new Fat16(img, 'r'); const b = g.read('BENCH\\OUT\\' + n); fs.closeSync(g.fd); if (b) fs.writeFileSync(path.join(out, 'w31_' + n), b); } catch { /* */ }
}
console.log(`\nhost ${((Date.now() - t0) / 1000).toFixed(0)} s`);
const tk = {}; const w = [];
for (const l of times.split(/\r?\n/).filter(Boolean)) { const p = l.split(' '); if (p[0] === 'W') w.push(p); else tk[p[0]] = Number(p[1]); }
const s = (ms) => (Number(ms) / 1000).toFixed(1).padStart(7);
for (const k of Object.keys(tk)) if (k.startsWith('d-') && k.endsWith('.a')) { const n = k.slice(0, -2); console.log(`  DOS ${n.padEnd(11)} ${((tk[n + '.b'] - tk[k]) / 18.2065).toFixed(1).padStart(6)} s`); }
if (tk['win.a'] != null && tk['win.b'] != null) console.log(`WIN session (DOS ticks): ${((tk['win.b'] - tk['win.a']) / 18.2065).toFixed(1)} s; DOS boot→WIN: ${tk['win.a'] != null && tk.BOOT != null ? ((tk['win.a'] - tk.BOOT) / 18.2065).toFixed(1) : '?'}`);
const sh = w.find((p) => p[1] === 'shell');
if (sh && tk['win.a'] != null) console.log(`WIN typed → the shell (RUNNER) running: ${((Number(sh[4]) - tk['win.a']) / 18.2065).toFixed(1)} s (BIOS ticks)`);
console.log('label        window   ready    gone   loops maxgap  (s from launch, Windows clock)');
for (const p of w) if (p.length === 7) console.log(`  ${p[1].padEnd(11)}${s(p[2])} ${s(p[3])} ${s(p[4])} ${p[5].padStart(7)} ${p[6].padStart(6)}`); else console.log('  ' + p.slice(1).join(' '));
if (!/^END /m.test(times)) console.log('did not finish');

// ---- the driven tests, checked: what runner.c logged ("A label ...") and what STAR93 wrote on the disk
const said = times.split(/\r?\n/).filter((l) => l.startsWith('A '));
const ran = (l) => w.some((p) => p[1] === l);
if (said.length) console.log('\nwhat the driven tests met:\n' + said.map((l) => '  ' + l.slice(2)).join('\n'));
let fails = 0;
const check = (c, what) => { console.log(`${c ? 'ok  ' : 'FAIL'}  ${what}`); if (!c) fails++; };
const g = new Fat16(img, 'r');
const rd = (p) => { try { return g.read(p); } catch { return null; } };
function png(b) {                                     // a PNG read strictly: every chunk's CRC, the pixels' bytes all there
  if (!b || b.length < 8 || b.toString('latin1', 1, 4) !== 'PNG') return null;
  let at = 8, w0 = 0, h0 = 0, ct = 0, idat = [];
  while (at + 12 <= b.length) {
    const n = b.readUInt32BE(at), t = b.toString('latin1', at + 4, at + 8);
    if (zlib.crc32(b.subarray(at + 4, at + 8 + n)) !== b.readUInt32BE(at + 8 + n)) return null;
    if (t === 'IHDR') { w0 = b.readUInt32BE(at + 8); h0 = b.readUInt32BE(at + 12); ct = b[at + 17]; }
    if (t === 'IDAT') idat.push(b.subarray(at + 8, at + 8 + n));
    if (t === 'IEND') break;
    at += 12 + n;
  }
  try { const raw = zlib.inflateSync(Buffer.concat(idat)); return raw.length === h0 * (1 + w0 * (ct === 2 ? 3 : 1)) ? { w: w0, h: h0, raw } : null; } catch { return null; }
}
if (ran('deep')) {
  const t = (rd('BENCH\\OUT\\DEEP.TXT') || Buffer.alloc(0)).toString('latin1');
  check(/deep\s+195/.test(t), 'GCS on Win32s: calls 196 deep answered (deep 195)');
  check(/calls 200 deep/.test(t), 'GCS on Win32s: a call without end stopped at 200 deep, saying so');
}
if (ran('png')) {
  const t = (rd('BENCH\\OUT\\P.TXT') || Buffer.alloc(0)).toString('latin1');
  const net = png(rd('BENCH\\OUT\\NET.PNG')), kal = png(rd('BENCH\\OUT\\KAL.PNG')), rose = png(rd('BENCH\\OUT\\ROSE.PNG')), big = png(rd('BENCH\\OUT\\BIG.PNG'));
  check(net, `png NET.PNG: a whole PNG${net ? ` (${net.w} x ${net.h})` : ''}`);
  check(big ? big.w === 2000 && big.h === 1400 : /memory|refus/i.test(t), `png BIG.PNG 2000 1400: ${big ? 'written, 2000 x 1400' : 'refused, saying why'}`);
  check(kal && net && Buffer.compare(kal.raw, net.raw) !== 0, 'contour kalsbeek, then png KAL.PNG: a whole PNG, the contours drawn');
  check(rose && net && Buffer.compare(rose.raw, net.raw) !== 0, 'rose, then png ROSE.PNG figure 2: a whole PNG, the rose');
}
if (ran('savepic')) {
  const dir = 'BENCH\\OUT\\SAVE.PIC\\', head = (n) => rd(dir + n);
  check(png(head('A.PNG')), 'Save picture, the old dialog: A with PNG chosen -> A.PNG, a PNG');
  check(head('B.BMP')?.toString('latin1', 0, 2) === 'BM' && !head('B.PNG'), 'B with Bitmap chosen -> B.BMP, a bitmap');
  check(png(head('C.PNG')) && !head('C.BMP'), 'C.PNG with Bitmap chosen -> C.PNG, a PNG (what is typed wins)');
  const asks = said.filter((l) => /^A savepic box [67]:/.test(l));
  check(asks.length === 2 && asks.every((l) => /A\.png/i.test(l)), 'A again: asked twice whether to replace A.png (No, then Yes)');
  check(!said.some((l) => /^A savepic (unexpected|stuck)/.test(l)), 'savepic: no box nobody expected, no step left waiting');
}
if (ran('setup') && disk1) {
  const want = { ...disk1, ...(ran('setup2') ? disk2 : {}) };
  const got = Object.fromEntries((g.list('STAR93') || []).filter((e) => !(e.attr & 0x10)).map((e) => [e.name, rd('STAR93\\' + e.name)]));
  const listed = (rd('STAR93\\PACKING.LST') || Buffer.alloc(0)).toString('latin1');
  const missing = Object.keys(want).filter((n) => listed.toUpperCase().includes(n) && !(got[n] && (n === 'STAR93.INI' || Buffer.compare(got[n], want[n]) === 0)));   // (STAR93.INI: there; StarStereo, started after, keeps its settings in it)
  check(!missing.length && Object.keys(got).length > 1, `Setup: every file of the disks in C:\\STAR93, byte for byte (${Object.keys(got).length} files${missing.length ? '; not: ' + missing.join(' ') : ''})`);
  const pm = (rd('WINDOWS\\PROGMAN.INI') || Buffer.alloc(0)).toString('latin1');
  check(/^Group\d+=.*STAR/im.test(pm), 'Setup: a group in Program Manager (PROGMAN.INI)');
  check(!said.some((l) => /^A setup2? (unexpected|stuck)/.test(l)), 'Setup: no box nobody expected, no step left waiting');
  check(said.some((l) => /^A setup box 1: .*StarStereo is in C:\\STAR93/.test(l)) && !said.some((l) => /^A setup2? box.*couldn't/.test(l)),
    'Setup: done, nothing it "couldn\'t" do (the dialog\'s choices kept by its second step: no shortcut on Windows 3.1)');
}
fs.closeSync(g.fd);
if (said.length) console.log(fails ? `wfwbench: ${fails} FAILED` : 'wfwbench: the driven tests passed');
