// CMOS for an 86Box AT-class machine, set as its BIOS setup would leave it: the floppy, no hard disk, VGA (or CGA),
// the memory, the checksum -- so the BIOS boots without stopping at "CMOS not set, press F1".
//   node cmos.mjs <nvr file> <memKB> <floppy: 1440|1200|720|360> [cga]
import fs from 'node:fs';
const [file, memKB, fdd, video] = process.argv.slice(2);
const b = fs.existsSync(file) ? Buffer.from(fs.readFileSync(file)) : Buffer.alloc(128);
const TYPE = { 360: 1, 1200: 2, 720: 3, 1440: 4 };
for (let i = 0x10; i < 0x80; i++) b[i] = 0;    // (an erased chip reads FF: no setup leaves that)
b[0x0A] = 0x26; b[0x0B] = 0x02; b[0x0D] = 0x80; b[0x0E] = 0x00; b[0x0F] = 0x00;
b[0x10] = TYPE[fdd] << 4;                       // drive A: (high nibble), no B:
b[0x12] = 0x00;                                 // no hard disk
b[0x14] = 0x01 | (video === 'cga' ? 0x20 : 0x00);   // a floppy drive; display 00 = EGA/VGA, 10 = CGA 80 columns
const ext = Math.max(0, Number(memKB) - 1024);
b.writeUInt16LE(640, 0x15); b.writeUInt16LE(ext, 0x17); b.writeUInt16LE(ext, 0x30);
b[0x32] = 0x19;                                 // the century
let s = 0; for (let i = 0x10; i <= 0x2D; i++) s += b[i];
b[0x2E] = (s >> 8) & 0xFF; b[0x2F] = s & 0xFF;
fs.writeFileSync(file, b);
console.log(`cmos: ${file}: A: ${fdd}, ${memKB} KB, ${video === 'cga' ? 'CGA' : 'VGA'}, checksum ${s.toString(16)}`);
