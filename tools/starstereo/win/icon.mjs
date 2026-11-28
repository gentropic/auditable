// STAR93.ICO, drawn: 32x32 in the 16 VGA colours, the icon format Windows 3.1 reads (and every Windows since).
// A little stereonet: the white disc and its black rim, a grey cross and graticule arc, a navy great circle,
// red poles. Written by the build into build/win (no binary in the repo).
export function makeIcon() {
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
  // the .ico: ICONDIR, one entry, a BITMAPINFOHEADER (height doubled: colour then mask), palette, bits, mask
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
  const img = Buffer.concat([bih, pal, xor, and]);
  const dir = Buffer.alloc(6 + 16);
  dir.writeUInt16LE(0, 0); dir.writeUInt16LE(1, 2); dir.writeUInt16LE(1, 4);
  dir[6] = W; dir[7] = W; dir[8] = 16; dir[9] = 0; dir.writeUInt16LE(1, 10); dir.writeUInt16LE(4, 12);
  dir.writeUInt32LE(img.length, 14); dir.writeUInt32LE(22, 18);
  return Buffer.concat([dir, img]);
}
