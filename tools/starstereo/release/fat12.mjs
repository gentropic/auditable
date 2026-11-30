// FAT12.MJS -- a floppy disk image, as DOS's FORMAT would have made it, with files in its root directory. The five
// IBM PC formats (360 KB and 1.2 MB 5¼-inch; 720 KB, 1.44 MB and 2.88 MB 3½-inch), their BIOS parameter blocks as
// the period's disks carry them, a volume label, and a boot sector that says it isn't one. Byte for byte the same
// for the same files and date: nothing random (the volume serial comes from the label and the date).
//   makeFloppy(format, files: [{ name: 'STAR93.EXE', data: Buffer }], { label, date }) -> Buffer

export const FORMATS = {
  '360':  { sectors: 720,  spt: 9,  heads: 2, media: 0xFD, spc: 2, fat: 2, root: 112 },
  '720':  { sectors: 1440, spt: 9,  heads: 2, media: 0xF9, spc: 2, fat: 3, root: 112 },
  '1200': { sectors: 2400, spt: 15, heads: 2, media: 0xF9, spc: 1, fat: 7, root: 224 },
  '1440': { sectors: 2880, spt: 18, heads: 2, media: 0xF0, spc: 1, fat: 9, root: 224 },
  '2880': { sectors: 5760, spt: 36, heads: 2, media: 0xF0, spc: 2, fat: 9, root: 240 },
};

// what the disk holds for its files, in bytes (whole clusters each)
export function capacity(format) {
  const f = FORMATS[format];
  const data = f.sectors - 1 - 2 * f.fat - (f.root * 32) / 512;
  return Math.floor(data / f.spc) * f.spc * 512;
}
export function clusterBytes(format) { return FORMATS[format].spc * 512; }
export function used(format, files) { const c = clusterBytes(format); return files.reduce((s, x) => s + Math.ceil(x.data.length / c) * c, 0); }

// the boot code: "not a system disk", a key, then the BIOS tries the next device (int 19h)
const MSG = 'This is a StarStereo disk, not one to start a PC from.\r\nTake it out and press a key.\r\n';
function bootCode() {
  // at 0x3E: mov si, msg; .next: lodsb; or al, al; jz .key; mov ah, 0Eh; mov bx, 7; int 10h; jmp .next;
  // .key: xor ah, ah; int 16h; int 19h      (the segment is 07C0:0 or 0:7C00 -- set DS from CS, with the offset fixed)
  const code = [0x0E, 0x1F,                                   // push cs; pop ds
    0xE8, 0x00, 0x00, 0x5E,                                   // call $+3; pop si  (si = where we are)
    0x81, 0xC6, 0, 0,                                         // add si, (msg - here): patched below
    0xAC, 0x08, 0xC0, 0x74, 0x09, 0xB4, 0x0E, 0xBB, 0x07, 0x00, 0xCD, 0x10, 0xEB, 0xF2,
    0x30, 0xE4, 0xCD, 0x16, 0xCD, 0x19];
  const here = 5;                                            // si after pop: the offset of 'pop si' within code
  const delta = code.length - here;
  code[8] = delta & 0xFF; code[9] = delta >> 8;
  return Buffer.concat([Buffer.from(code), Buffer.from(MSG, 'latin1'), Buffer.from([0])]);
}

const dosDate = (d) => ((d.getUTCFullYear() - 1980) << 9) | ((d.getUTCMonth() + 1) << 5) | d.getUTCDate();
const dosTime = (d) => (d.getUTCHours() << 11) | (d.getUTCMinutes() << 5) | (d.getUTCSeconds() >> 1);
function name83(n) {
  const [b, e = ''] = n.toUpperCase().split('.');
  if (!/^[A-Z0-9_\-$~!#%&@^(){}']{1,8}$/.test(b) || (e && !/^[A-Z0-9_\-$~!#%&@^(){}']{1,3}$/.test(e))) throw new Error(`not an 8.3 name: ${n}`);
  return Buffer.from(b.padEnd(8) + e.padEnd(3), 'latin1');
}

// boot: a 512-byte boot sector whose code is used (its jump, and 0x3E on) -- a disk that starts a PC; without one, a
// boot sector that says it doesn't
export function makeFloppy(format, files, { label = 'STARSTEREO', date = new Date(Date.UTC(2007, 0, 1)), boot = null } = {}) {
  const f = FORMATS[format];
  if (!f) throw new Error(`no such format: ${format}`);
  const img = Buffer.alloc(f.sectors * 512);
  const rootSecs = (f.root * 32) / 512, firstData = 1 + 2 * f.fat + rootSecs;
  const nclusters = Math.floor((f.sectors - firstData) / f.spc);
  const lab = label.toUpperCase().slice(0, 11).padEnd(11);
  let serial = (dosDate(date) << 16) ^ dosTime(date);
  for (const ch of lab) serial = (Math.imul(serial, 31) + ch.charCodeAt(0)) >>> 0;
  // the boot sector
  const b = img.subarray(0, 512);
  b[0] = 0xEB; b[1] = 0x3C; b[2] = 0x90;
  b.write('GCU  1.0', 3, 'latin1');
  b.writeUInt16LE(512, 11); b[13] = f.spc; b.writeUInt16LE(1, 14); b[16] = 2; b.writeUInt16LE(f.root, 17);
  b.writeUInt16LE(f.sectors, 19); b[21] = f.media; b.writeUInt16LE(f.fat, 22); b.writeUInt16LE(f.spt, 24);
  b.writeUInt16LE(f.heads, 26); b.writeUInt32LE(0, 28); b.writeUInt32LE(0, 32);
  b[36] = 0; b[37] = 0; b[38] = 0x29; b.writeUInt32LE(serial >>> 0, 39); b.write(lab, 43, 'latin1'); b.write('FAT12   ', 54, 'latin1');
  bootCode().copy(b, 62);
  if (boot) {                                                // a real one (FreeDOS's): its jump and its code, our BPB
    if (boot.length !== 512 || boot[510] !== 0x55 || boot[511] !== 0xAA) throw new Error('the boot sector: 512 bytes, ending 55 AA');
    boot.copy(b, 0, 0, 3);
    boot.copy(b, 0x3E, 0x3E, 0x1FE);
  }
  b[510] = 0x55; b[511] = 0xAA;
  // the FAT, and the files' clusters
  const fat = new Uint16Array(nclusters + 2);
  fat[0] = 0xF00 | f.media; fat[1] = 0xFFF;
  const root = Buffer.alloc(rootSecs * 512);
  let next = 2, slot = 0;
  const entry = (name11, attr, cluster, size) => {
    if (slot >= f.root) throw new Error('the root directory is full');
    const e = root.subarray(slot++ * 32, slot * 32);
    name11.copy(e, 0); e[11] = attr;
    e.writeUInt16LE(dosTime(date), 22); e.writeUInt16LE(dosDate(date), 24);
    e.writeUInt16LE(cluster, 26); e.writeUInt32LE(size, 28);
  };
  entry(Buffer.from(lab, 'latin1'), 0x08, 0, 0);            // the volume label
  for (const file of files) {
    const n = Math.ceil(file.data.length / (f.spc * 512));
    if (next + n > nclusters + 2) throw new Error(`${file.name}: the disk is full`);
    const first = n ? next : 0;
    for (let k = 0; k < n; k++) fat[next + k] = k === n - 1 ? 0xFFF : next + k + 1;
    if (n) file.data.copy(img, (firstData + (next - 2) * f.spc) * 512);
    entry(name83(file.name), file.attr ?? 0x20, first, file.data.length);
    next += n;
  }
  const fatBytes = Buffer.alloc(f.fat * 512);               // twelve bits a cluster, two in three bytes
  for (let c = 0; c < fat.length; c += 2) {
    const a = fat[c], z = c + 1 < fat.length ? fat[c + 1] : 0, o = (c / 2) * 3;
    if (o + 2 >= fatBytes.length) break;
    fatBytes[o] = a & 0xFF; fatBytes[o + 1] = ((a >> 8) & 0x0F) | ((z & 0x0F) << 4); fatBytes[o + 2] = z >> 4;
  }
  fatBytes.copy(img, 512); fatBytes.copy(img, (1 + f.fat) * 512);
  root.copy(img, (1 + 2 * f.fat) * 512);
  return img;
}
