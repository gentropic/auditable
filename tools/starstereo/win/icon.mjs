// STAR93.ICO, drawn. A little stereonet: the white disc and its black rim, a grey cross and graticule arcs, a navy
// great circle, red poles. Written by the build into build/win (no binary in the repo). Two kinds of image in one file:
//   - FIRST, 32x32 in the 16 VGA colours, pixel by pixel: the icon Windows 3.1 reads (it takes the first that fits);
//   - then the same picture drawn smooth, in full colour with alpha, at 16, 24, 32 and 48 (XP on) and 256 as a PNG
//     (Vista on: the taskbar, Alt+Tab, a big Explorer view), from the same shapes at each size, not scaled up.
import zlib from 'node:zlib';

// sizes: the smooth ones to carry. STAR93 takes them all; SETUP.EXE, met once on the disk, only 16 and 32 (the rest,
// 22 KB, is what a full 720 KB Windows disk hasn't room for -- Explorer draws it bigger from the 32)
export function makeIcon(sizes = [16, 24, 32, 48, 256]) {
  const small = vgaIcon();
  const imgs = sizes.map((w) => [w, w === 256 ? png(256, draw(256)) : bmp32(w)]);
  const n = 1 + imgs.length, dir = Buffer.alloc(6 + 16 * n);
  dir.writeUInt16LE(0, 0); dir.writeUInt16LE(1, 2); dir.writeUInt16LE(n, 4);
  let at = dir.length;
  const entry = (i, w, colours, bpp, img) => {
    const o = 6 + 16 * i;
    dir[o] = w & 0xFF; dir[o + 1] = w & 0xFF; dir[o + 2] = colours; dir[o + 3] = 0;       // (256 is written as 0)
    dir.writeUInt16LE(1, o + 4); dir.writeUInt16LE(bpp, o + 6); dir.writeUInt32LE(img.length, o + 8); dir.writeUInt32LE(at, o + 12);
    at += img.length;
  };
  entry(0, 32, 16, 4, small);
  imgs.forEach(([w, img], i) => entry(i + 1, w, 0, 32, img));
  return Buffer.concat([dir, small, ...imgs.map(([, img]) => img)]);
}

// ---- the smooth ones: the picture as shapes, drawn at 4x and averaged down ----
const INK = [[255, 255, 255], [0, 0, 0], [170, 170, 170], [0, 0, 128], [200, 0, 0]];   // disc rim graticule gc poles
export function draw(S) {
  const K = 4, N = S * K, cov = new Float32Array(N * N * 4);                // RGBA, premultiplied, at 4x
  // line half-widths, in 1/4 pixels: proportional when big, never under a pixel's worth when small (a 16 px icon
  // wants a one-pixel rim, not a smudge)
  const c = N / 2, R = N * 0.455, lw = N / 64, rimW = Math.max(K * 0.5, lw * 0.9), thinW = Math.max(K * 0.3, lw * 0.5), gcW = Math.max(K * 0.45, lw * 0.8);
  const over = (i, rgb, a) => { const k = i * 4, t = 1 - a; cov[k] = rgb[0] * a + cov[k] * t; cov[k + 1] = rgb[1] * a + cov[k + 1] * t; cov[k + 2] = rgb[2] * a + cov[k + 2] * t; cov[k + 3] = a + cov[k + 3] * t; };
  const disc = (x, y, r, rgb) => { for (let j = Math.max(0, Math.floor(y - r)); j <= Math.min(N - 1, Math.ceil(y + r)); j++) for (let i = Math.max(0, Math.floor(x - r)); i <= Math.min(N - 1, Math.ceil(x + r)); i++) if ((i + 0.5 - x) ** 2 + (j + 0.5 - y) ** 2 <= r * r) over(j * N + i, rgb, 1); };
  const stroke = (pts, w, rgb) => { const mask = new Uint8Array(N * N); for (let k = 0; k < pts.length; k++) { const [x, y] = pts[k]; for (let j = Math.max(0, Math.floor(y - w)); j <= Math.min(N - 1, Math.ceil(y + w)); j++) for (let i = Math.max(0, Math.floor(x - w)); i <= Math.min(N - 1, Math.ceil(x + w)); i++) if ((i + 0.5 - x) ** 2 + (j + 0.5 - y) ** 2 <= w * w && (i + 0.5 - c) ** 2 + (j + 0.5 - c) ** 2 <= (R + w) ** 2) mask[j * N + i] = 1; } for (let i = 0; i < mask.length; i++) if (mask[i]) over(i, rgb, 1); };
  const arc = (f) => { const p = []; for (let a = -Math.PI / 2; a <= Math.PI / 2 + 1e-9; a += 0.5 / R) p.push(f(a)); return p; };
  disc(c, c, R, INK[0]);
  if (S >= 32) for (const k of [0.45, 0.8]) for (const sg of [1, -1]) stroke(arc((a) => [c + sg * Math.cos(a) * R * k, c + Math.sin(a) * R]), thinW, INK[2]);   // (no arcs when small)
  stroke([...Array(Math.ceil(2 * R)).keys()].map((t) => [c, c - R + t]), thinW, INK[2]);
  stroke([...Array(Math.ceil(2 * R)).keys()].map((t) => [c - R + t, c]), thinW, INK[2]);
  stroke(arc((a) => [c + Math.cos(a) * R * 0.62, c + Math.sin(a) * R]), gcW, INK[3]);
  for (const [x, y] of [[8, 9], [10, 7], [9, 12], [7, 11], [11, 10], [22, 20], [21, 22], [24, 21], [19, 24]]) disc((x + 1) / 32 * N, (y + 1) / 32 * N, S <= 24 ? N / 24 : N / 34, INK[4]);
  // the rim, and the north tick
  const ring = []; for (let a = 0; a < 2 * Math.PI; a += 0.5 / R) ring.push([c + Math.cos(a) * R, c + Math.sin(a) * R]);
  stroke(ring, rimW, INK[1]);
  stroke([...Array(Math.ceil(N * 0.06)).keys()].map((t) => [c, c - R - t]), rimW, INK[1]);
  // averaged down: straight RGBA
  const out = new Uint8Array(S * S * 4);
  for (let y = 0; y < S; y++) for (let x = 0; x < S; x++) {
    let r = 0, g = 0, b = 0, a = 0;
    for (let j = 0; j < K; j++) for (let i = 0; i < K; i++) { const k = ((y * K + j) * N + x * K + i) * 4; r += cov[k]; g += cov[k + 1]; b += cov[k + 2]; a += cov[k + 3]; }
    const o = (y * S + x) * 4;
    out[o + 3] = Math.round(a / (K * K) * 255);
    if (a > 0) { out[o] = Math.round(r / a); out[o + 1] = Math.round(g / a); out[o + 2] = Math.round(b / a); }
  }
  return out;
}
// an icon image as a 32-bit DIB: BITMAPINFOHEADER (height doubled), BGRA bottom-up, then a 1-bit AND mask
function bmp32(S) {
  const px = draw(S), bih = Buffer.alloc(40), xor = Buffer.alloc(S * S * 4), andRow = Math.ceil(S / 32) * 4, and = Buffer.alloc(andRow * S);
  bih.writeUInt32LE(40, 0); bih.writeInt32LE(S, 4); bih.writeInt32LE(S * 2, 8); bih.writeUInt16LE(1, 12); bih.writeUInt16LE(32, 14);
  bih.writeUInt32LE(xor.length + and.length, 20);
  for (let y = 0; y < S; y++) for (let x = 0; x < S; x++) {
    const i = (y * S + x) * 4, o = ((S - 1 - y) * S + x) * 4;
    xor[o] = px[i + 2]; xor[o + 1] = px[i + 1]; xor[o + 2] = px[i]; xor[o + 3] = px[i + 3];
    if (px[i + 3] < 128) and[(S - 1 - y) * andRow + (x >> 3)] |= 0x80 >> (x & 7);
  }
  return Buffer.concat([bih, xor, and]);
}
// a PNG (RGBA, no filter): IHDR, one IDAT, IEND
export function png(S, px) {
  const crcT = Array.from({ length: 256 }, (_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
  const crc = (b) => { let c = 0xFFFFFFFF; for (const x of b) c = crcT[(c ^ x) & 0xFF] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
  const chunk = (type, data) => { const t = Buffer.concat([Buffer.from(type, 'latin1'), data]), len = Buffer.alloc(4), cr = Buffer.alloc(4); len.writeUInt32BE(data.length); cr.writeUInt32BE(crc(t)); return Buffer.concat([len, t, cr]); };
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(S, 0); ihdr.writeUInt32BE(S, 4); ihdr[8] = 8; ihdr[9] = 6;
  const raw = Buffer.alloc(S * (S * 4 + 1));
  for (let y = 0; y < S; y++) Buffer.from(px.buffer, y * S * 4, S * 4).copy(raw, y * (S * 4 + 1) + 1);
  return Buffer.concat([Buffer.from([0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}

// ---- the 1993 one: 32x32, 16 colours, pixel by pixel (an ICONDIR entry's image: header, palette, bits, mask) ----
function vgaIcon() {
  const VGA = [[0, 0, 0], [128, 0, 0], [0, 128, 0], [128, 128, 0], [0, 0, 128], [128, 0, 128], [0, 128, 128], [192, 192, 192],
    [128, 128, 128], [255, 0, 0], [0, 255, 0], [255, 255, 0], [0, 0, 255], [255, 0, 255], [0, 255, 255], [255, 255, 255]];
  const BLACK = 0, NAVY = 4, GREY = 8, SILVER = 7, RED = 9, WHITE = 15, TEAL = 6;
  const W = 32, px = Array.from({ length: W }, () => new Array(W).fill(-1));   // -1: transparent
  const cx = 15.5, cy = 15.5, R = 14.5;
  const put = (x, y, c) => { if (x >= 0 && y >= 0 && x < W && y < W) px[y][x] = c; };
  for (let y = 0; y < W; y++) for (let x = 0; x < W; x++) {
    const d = Math.hypot(x - cx, y - cy);
    if (d <= R - 0.6) px[y][x] = WHITE;
    else if (d <= R + 0.6) px[y][x] = BLACK;
  }
  for (let t = 1; t < 31; t++) { if (px[t][15] === WHITE) put(15, t, SILVER); if (px[15][t] === WHITE) put(t, 15, SILVER); }
  // a graticule arc each side, and a navy great circle (dip ~50 to the east)
  for (let a = -Math.PI / 2; a <= Math.PI / 2; a += 0.01) {
    for (const k of [0.45, 0.8]) { put(Math.round(cx + Math.cos(a) * R * k), Math.round(cy + Math.sin(a) * R), SILVER); put(Math.round(cx - Math.cos(a) * R * k), Math.round(cy + Math.sin(a) * R), SILVER); }
    put(Math.round(cx + 3 + Math.cos(a) * R * 0.55), Math.round(cy + Math.sin(a) * R), NAVY);
  }
  for (const [x, y] of [[8, 9], [10, 7], [9, 12], [7, 11], [11, 10], [22, 20], [21, 22], [24, 21], [19, 24]]) { put(x, y, RED); put(x + 1, y, RED); put(x, y + 1, RED); put(x + 1, y + 1, RED); }
  put(15, 0, BLACK); put(16, 0, BLACK);                                       // the north tick
  for (let y = 0; y < W; y++) for (let x = 0; x < W; x++) if (px[y][x] === SILVER && Math.hypot(x - cx, y - cy) > R - 0.6) px[y][x] = BLACK;
  void GREY; void TEAL;
  // the image: a BITMAPINFOHEADER (height doubled: colour then mask), palette, bits, mask
  const xorRow = W / 2, andRow = 4, xor = Buffer.alloc(xorRow * W), and = Buffer.alloc(andRow * W);
  for (let y = 0; y < W; y++) {
    const row = W - 1 - y;                                                     // bottom-up
    for (let x = 0; x < W; x++) {
      const c = px[y][x];
      if (c < 0) and[row * andRow + (x >> 3)] |= 0x80 >> (x & 7);
      else xor[row * xorRow + (x >> 1)] |= x & 1 ? c : c << 4;
    }
  }
  const pal = Buffer.alloc(64);
  VGA.forEach(([r, g, b], i) => { pal[i * 4] = b; pal[i * 4 + 1] = g; pal[i * 4 + 2] = r; });
  const bih = Buffer.alloc(40);
  bih.writeUInt32LE(40, 0); bih.writeInt32LE(W, 4); bih.writeInt32LE(W * 2, 8); bih.writeUInt16LE(1, 12); bih.writeUInt16LE(4, 14);
  bih.writeUInt32LE(xor.length + and.length, 20);
  return Buffer.concat([bih, pal, xor, and]);
}
