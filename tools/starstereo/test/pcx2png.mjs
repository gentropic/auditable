// PCX (8 bits, RLE, 256-colour palette — what STARSTER writes) → PNG, so a picture can be looked at and
// compared. node tools/starstereo/test/pcx2png.mjs IN.PCX OUT.PNG
import fs from 'node:fs';
import zlib from 'node:zlib';

export function readPcx(buf) {
  if (buf[0] !== 10 || buf[3] !== 8) throw new Error('not an 8-bit PCX');
  const w = buf.readUInt16LE(8) - buf.readUInt16LE(4) + 1, h = buf.readUInt16LE(10) - buf.readUInt16LE(6) + 1;
  const bpl = buf.readUInt16LE(66), px = new Uint8Array(w * h);
  let p = 128;
  for (let y = 0; y < h; y++) {
    let x = 0;
    while (x < bpl) {
      let c = buf[p++], run = 1;
      if ((c & 0xC0) === 0xC0) { run = c & 0x3F; c = buf[p++]; }
      for (let k = 0; k < run; k++, x++) if (x < w) px[y * w + x] = c;
    }
  }
  if (buf[buf.length - 769] !== 12) throw new Error('no 256-colour palette');
  return { w, h, px, pal: buf.subarray(buf.length - 768) };
}
const crc = (b) => { let c = ~0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xEDB88320 & -(c & 1)); } return ~c >>> 0; };
const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
export function toPng({ w, h, px, pal }, scaleY = 1) {
  const raw = Buffer.alloc((w * 3 + 1) * h * scaleY);
  for (let y = 0; y < h * scaleY; y++) for (let x = 0; x < w; x++) {
    const c = px[Math.floor(y / scaleY) * w + x], o = y * (w * 3 + 1) + 1 + x * 3;
    raw[o] = pal[c * 3]; raw[o + 1] = pal[c * 3 + 1]; raw[o + 2] = pal[c * 3 + 2];
  }
  const ih = Buffer.alloc(13); ih.writeUInt32BE(w); ih.writeUInt32BE(h * scaleY, 4); ih[8] = 8; ih[9] = 2;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ih), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]);
}
if (process.argv[2] && import.meta.url.endsWith(process.argv[1].replace(/\\/g, '/').split('/').pop())) {
  fs.writeFileSync(process.argv[3], toPng(readPcx(fs.readFileSync(process.argv[2]))));
}
