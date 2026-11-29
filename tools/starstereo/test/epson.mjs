// node epson.mjs <in.prn> <out.png>: what an Epson 9-pin would put on paper, from STAR19's ESC/P stream.
// Understands what 1.9 sends: ESC @ (reset), ESC 3 n (line spacing n/216"), ESC 2 (1/6"), ESC L n1 n2 (120 dpi
// graphics, a byte a column, bit 7 the top pin), CR, LF; text bytes are drawn as small grey blocks. Each dot is
// a 120x72 dpi cell, so the PNG is drawn at 5 pixels across per dot... rather, 1 x 5/3: a dot is 1 wide, rows 5/3
// tall (rounded per row), so circles on paper come out circles here.
import fs from 'node:fs';
import zlib from 'node:zlib';

const [inp, out] = process.argv.slice(2);
const b = fs.readFileSync(inp);
const W = 960, rows = [];                          // rows of dots, each a Uint8Array(W)
let y = 0, spacing = 24, x = 0;                   // y in 1/216", spacing in 1/216"
const dot = (cx, yy) => { const r = Math.round(yy / 3); while (rows.length <= r) rows.push(new Uint8Array(W)); if (cx < W) rows[r][cx] = 1; };
for (let i = 0; i < b.length;) {
  const c = b[i];
  if (c === 0x1B) {
    const k = b[i + 1];
    if (k === 0x40) { spacing = 36; i += 2; }
    else if (k === 0x33) { spacing = b[i + 2]; i += 3; }
    else if (k === 0x32) { spacing = 36; i += 2; }
    else if (k === 0x4C) {
      const n = b[i + 2] | (b[i + 3] << 8);
      for (let j = 0; j < n; j++) { const v = b[i + 4 + j]; for (let p = 0; p < 8; p++) if (v & (0x80 >> p)) dot(x + j, y + p * 3); }
      x += n; i += 4 + n;
    } else throw new Error(`ESC ${k} at ${i}: not one 1.9 sends`);
  } else if (c === 13) { x = 0; i++; }
  else if (c === 10) { y += spacing; i++; }
  else { for (let p = 0; p < 7; p++) for (let q = 0; q < 6; q++) if ((p + q) % 2 === 0) dot(x * 1 + q + 0, y + p * 3); x += 12; i++; }   // text: 10 cpi = 12 dots
}
// to pixels: a dot column is 1 px, a dot row (1/72") is 5/3 px
const H = Math.ceil(rows.length * 5 / 3) + 2;
const raw = Buffer.alloc((W + 1) * H, 255);
for (let r = 0; r < rows.length; r++) {
  const y0 = Math.round(r * 5 / 3), y1 = Math.round((r + 1) * 5 / 3);
  for (let yy = y0; yy < y1; yy++) { raw[yy * (W + 1)] = 0; for (let xx = 0; xx < W; xx++) if (rows[r][xx]) raw[yy * (W + 1) + 1 + xx] = 0; }
}
for (let yy = 0; yy < H; yy++) raw[yy * (W + 1)] = 0;
const crc = (d) => { let c = ~0; for (const v of d) { c ^= v; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xEDB88320 & -(c & 1)); } return ~c >>> 0; };
const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
const ih = Buffer.alloc(13); ih.writeUInt32BE(W); ih.writeUInt32BE(H, 4); ih[8] = 8; ih[9] = 0;
fs.writeFileSync(out, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ih), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
console.log(`${out}: ${W}x${H}`);
