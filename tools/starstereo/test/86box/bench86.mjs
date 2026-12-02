// BENCH86 -- StarStereo's DOS editions timed on period machines in 86Box: a FreeDOS boot floppy whose AUTOEXEC runs
// each test between two TICKs (the emulated BIOS clock, 18.2 Hz) into A:\TIMES.TXT; 86Box runs it until END appears
// on the disk, then the times are read back. Nothing typed, nothing on screen needed.
// Needs: 86Box at ~/opt/86box (its ROMs there, never in this repo); the editions and the release's disks built first
// (node build.mjs, then the release's disk images in build/dist). VMs under ~/opt/86box/vms/ss-bench-<machine>.
//   node tools/starstereo/test/86box/bench86.mjs <machine> [secs]       machine: 386dx33 | xt
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawn, execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const ss = path.join(here, '..', '..');
const { make, out } = await import('./make.mjs');
make();
const { makeFloppy } = await import(path.join(ss, 'release', 'fat12.mjs').replace(/\\/g, '/').replace(/^/, 'file:///'));
const BOX = path.join(os.homedir(), 'opt', '86box', '86Box.exe');
const which = process.argv[2] || '386dx33', limit = Number(process.argv[3] || 900);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// ---- FAT12, read: the root directory's files (enough for FreeDOS's two and our TIMES.TXT)
function readFat(img) {
  const bps = img.readUInt16LE(11), spc = img[13], res = img.readUInt16LE(14), nf = img[16], nroot = img.readUInt16LE(17), spf = img.readUInt16LE(22);
  const fat = img.subarray(res * bps, (res + spf) * bps), rootAt = (res + nf * spf) * bps, dataAt = rootAt + nroot * 32;
  const next = (c) => { const o = Math.floor(c * 1.5), v = fat.readUInt16LE(o); return c & 1 ? v >> 4 : v & 0xFFF; };
  const out = {};
  for (let i = 0; i < nroot; i++) {
    const e = img.subarray(rootAt + i * 32, rootAt + i * 32 + 32);
    if (e[0] === 0) break;
    if (e[0] === 0xE5 || e[11] & 0x18) continue;
    const name = e.toString('latin1', 0, 8).trim() + (e.toString('latin1', 8, 11).trim() ? '.' + e.toString('latin1', 8, 11).trim() : '');
    const size = e.readUInt32LE(28), parts = [];
    for (let c = e.readUInt16LE(26), n = 0; c >= 2 && c < 0xFF8 && n * spc * bps < size + spc * bps; c = next(c), n++)
      parts.push(img.subarray(dataAt + (c - 2) * spc * bps, dataAt + (c - 1) * spc * bps));
    out[name] = Buffer.concat(parts).subarray(0, size);
  }
  return out;
}
const crlf = (s) => Buffer.from(s.replace(/\r?\n/g, '\r\n'), 'latin1');
const F = (name, data) => ({ name, data: typeof data === 'string' ? crlf(data) : data });

// FreeDOS (kernel + FreeCOM) from the release's own boot disk; the boot sector from the repo
const fd = readFat(fs.readFileSync(path.join(ss, 'build', 'dist', 'starstereo-1440k-boot30.img')));
const BOOT = fs.readFileSync(path.join(ss, 'release', 'freedos', 'BOOTFD.BIN'));
const DIST = (n) => fs.readFileSync(path.join(ss, 'build', ...n.split('/')));
const SAMPLE = fs.readFileSync(path.join(ss, 'build', 'cmdtest', 'JOINTS.CSV'));

// 2000 planes in three sets and a scatter (a fixed generator: the same file every run)
let seed = 1;
const rnd = () => ((seed = (seed * 1103515245 + 12345) >>> 0) / 4294967296);
const big = ['dipdir,dip'];
for (let i = 0; i < 2000; i++) {
  const s = [[120, 65], [200, 40], [330, 75], [0, 0]][i % 4];
  const dd = s[1] ? (s[0] + (rnd() - 0.5) * 30 + 360) % 360 : rnd() * 360, d = s[1] ? Math.min(90, Math.max(0, s[1] + (rnd() - 0.5) * 20)) : rnd() * 90;
  big.push(`${Math.round(dd)},${Math.round(d)}`);
}

const T = (label, cmd) => `TICK ${label}.a\n${cmd}\nTICK ${label}.b`;    // (not < >: DOS reads those as redirection)
const M = {
  '386dx33': {
    cfg: { machine: 'asus386', cpu_family: 'i386dx', cpu_speed: 33333333, mem_size: 4096, gfxcard: 'vga', fdd: '35_2hd', format: '1440' },
    files: [F('STAR30.EXE', DIST('dos/STAR30.EXE')), F('JOINTS.CSV', SAMPLE), F('BIG.CSV', big.join('\n') + '\n'),
      F('KERNEL.GCS', 'gcs 1\ncontour kernel\n'), F('MODKAMB.GCS', 'gcs 1\ncontour modified\n')],
    tests: [
      T('load', 'STAR30 /? >NUL'),
      T('report', 'STAR30 JOINTS.CSV /BATCH >NUL'),
      T('net', 'STAR30 JOINTS.CSV /PCX NUL >NUL'),
      T('kamb', 'STAR30 JOINTS.CSV /KAMB /PCX NUL >NUL'),
      T('modkamb', 'STAR30 JOINTS.CSV /RUN MODKAMB.GCS /PCX NUL >NUL'),
      T('kernel', 'STAR30 JOINTS.CSV /RUN KERNEL.GCS /PCX NUL >NUL'),
      T('big-report', 'STAR30 BIG.CSV /BATCH >NUL'),
      T('big-kamb', 'STAR30 BIG.CSV /KAMB /PCX NUL >NUL'),
    ],
  },
  xt: {
    cfg: { machine: 'ibmxt', cpu_family: '8088', cpu_speed: 4772728, mem_size: 640, gfxcard: 'cga', fdd: '525_2dd', format: '360' },
    files: [F('STAR19.EXE', DIST('field/STAR19.EXE')), F('HELP.MOD', DIST('field/HELP.MOD')), F('EXPORT.MOD', DIST('field/EXPORT.MOD')),
      F('JOINTS.CSV', SAMPLE)],
    tests: [
      T('load', 'STAR19 /? >NUL'),
      T('report', 'STAR19 JOINTS.CSV /BATCH >NUL'),
      T('kamb-pdf', 'STAR19 JOINTS.CSV /KAMB /BATCH /PDF NUL >NUL'),
    ],
  },
}[which];
if (!M) throw new Error(`no machine ${which}`);

const vm = path.join(os.homedir(), 'opt', '86box', 'vms', `ss-bench-${which}`);
fs.rmSync(vm, { recursive: true, force: true });
fs.mkdirSync(path.join(vm, 'nvr'), { recursive: true });
const nvrKeep = path.join(here, `${M.cfg.machine}.nvr`);              // (the CMOS its BIOS setup saved, once, by hand)
if (fs.existsSync(nvrKeep)) fs.copyFileSync(nvrKeep, path.join(vm, 'nvr', `${M.cfg.machine}.nvr`));
const auto = ['@ECHO OFF', 'PATH A:\\', 'TICK BOOT', ...M.tests, 'TICK END', 'ECHO done'].join('\n') + '\n';
const files = [F('KERNEL.SYS', fd['KERNEL.SYS']), F('COMMAND.COM', fd['COMMAND.COM']), F('AUTOEXEC.BAT', auto),
  F('TICK.COM', fs.readFileSync(path.join(out, 'TICK.COM'))), ...M.files];
const img = path.join(vm, 'bench.img');
fs.writeFileSync(img, makeFloppy(M.cfg.format, files, { label: 'BENCH', boot: BOOT }));
const win = (p) => path.resolve(p);
const c = M.cfg;
fs.writeFileSync(path.join(vm, '86box.cfg'), `[General]
confirm_exit = 0
confirm_reset = 0
confirm_save = 0
vid_renderer = qt_software

[Machine]
machine = ${c.machine}
cpu_family = ${c.cpu_family}
cpu_speed = ${c.cpu_speed}
cpu_multi = 1
cpu_use_dynarec = 0
mem_size = ${c.mem_size}

[Video]
gfxcard = ${c.gfxcard}

[Floppy and CD-ROM drives]
fdd_01_type = ${c.fdd}
fdd_01_fn = ${win(img)}
fdd_02_type = none
`);

const t0 = Date.now();
const box = spawn(BOX, ['-P', win(vm), '-L', win(path.join(vm, 'log.txt'))], { stdio: 'ignore', detached: false });
console.log(`${which}: 86Box pid ${box.pid}`);
let times = '';
while (Date.now() - t0 < limit * 1000) {
  await sleep(5000);
  try { times = (readFat(fs.readFileSync(img))['TIMES.TXT'] || '').toString('latin1'); } catch { /* mid-write */ }
  if (/^END /m.test(times)) break;
}
execFileSync('taskkill', ['/PID', String(box.pid), '/F']);
const t = Object.fromEntries(times.trim().split(/\r?\n/).filter(Boolean).map((l) => l.split(' ')).map(([k, v]) => [k, Number(v)]));
console.log(`${which}: host ${((Date.now() - t0) / 1000).toFixed(0)} s; on the machine's clock (55 ms ticks):`);
for (const k of Object.keys(t)) if (k.endsWith('.a')) {
  const n = k.slice(0, -2), d = t[n + '.b'] - t[k];
  console.log(`  ${n.padEnd(12)} ${isFinite(d) ? (d / 18.2065).toFixed(1).padStart(7) + ' s' : '  (unfinished)'}`);
}
if (!/^END /m.test(times)) { console.log('  did not finish; TIMES.TXT so far:\n' + times); }
