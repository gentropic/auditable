// hash.js — incremental MD5, SHA-1, SHA-256, SHA-512 and the POSIX cksum CRC.
//
// md5sum & co. hash files of any size a chunk at a time; WebCrypto's digest() only takes
// the whole input, so these are pure JS. createHasher(name) → { update(bytes), hex() }.
// Not for security: checksums, the way scripts use them.

function _hBlockHasher(blockSize, lenBytes, bigEndian, compress, finish) {
  const block = new Uint8Array(blockSize);
  let fill = 0;
  let total = 0;          // bytes (a double: exact to 2^53)
  return {
    update(b) {
      let i = 0;
      total += b.length;
      if (fill) {
        const take = Math.min(blockSize - fill, b.length);
        block.set(b.subarray(0, take), fill);
        fill += take; i = take;
        if (fill === blockSize) { compress(block, 0); fill = 0; }
      }
      for (; i + blockSize <= b.length; i += blockSize) compress(b, i);
      if (i < b.length) { block.set(b.subarray(i), 0); fill = b.length - i; }
      return this;
    },
    hex() {
      const bits = total * 8;
      const pad = new Uint8Array(((fill + 1 + lenBytes) > blockSize ? 2 : 1) * blockSize - fill);
      pad[0] = 0x80;
      const L = pad.length;
      const hi = Math.floor(bits / 4294967296), lo = bits >>> 0;
      if (bigEndian) {
        pad[L - 1] = lo & 255; pad[L - 2] = (lo >>> 8) & 255; pad[L - 3] = (lo >>> 16) & 255; pad[L - 4] = lo >>> 24;
        pad[L - 5] = hi & 255; pad[L - 6] = (hi >>> 8) & 255; pad[L - 7] = (hi >>> 16) & 255; pad[L - 8] = hi >>> 24;
      } else {
        pad[L - 8] = lo & 255; pad[L - 7] = (lo >>> 8) & 255; pad[L - 6] = (lo >>> 16) & 255; pad[L - 5] = lo >>> 24;
        pad[L - 4] = hi & 255; pad[L - 3] = (hi >>> 8) & 255; pad[L - 2] = (hi >>> 16) & 255; pad[L - 1] = hi >>> 24;
      }
      const t = total;
      this.update(pad);
      total = t;
      return finish();
    },
  };
}

const _hHex = (n) => (n >>> 0).toString(16).padStart(8, '0');
const _hHexLE = (n) => { let s = ''; for (let i = 0; i < 4; i++) s += ((n >>> (i * 8)) & 255).toString(16).padStart(2, '0'); return s; };

// ── MD5 (RFC 1321) ──
const _MD5_K = new Int32Array(64).map((_, i) => Math.floor(Math.abs(Math.sin(i + 1)) * 4294967296) | 0);
const _MD5_S = [7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21];
function _md5() {
  let a0 = 0x67452301, b0 = 0xefcdab89 | 0, c0 = 0x98badcfe | 0, d0 = 0x10325476;
  const M = new Int32Array(16);
  return _hBlockHasher(64, 8, false, (b, o) => {
    for (let j = 0; j < 16; j++) { const p = o + j * 4; M[j] = b[p] | (b[p + 1] << 8) | (b[p + 2] << 16) | (b[p + 3] << 24); }
    let A = a0, B = b0, C = c0, D = d0;
    for (let j = 0; j < 64; j++) {
      let f, g;
      if (j < 16) { f = (B & C) | (~B & D); g = j; }
      else if (j < 32) { f = (D & B) | (~D & C); g = (5 * j + 1) & 15; }
      else if (j < 48) { f = B ^ C ^ D; g = (3 * j + 5) & 15; }
      else { f = C ^ (B | ~D); g = (7 * j) & 15; }
      const s = _MD5_S[(j >> 4) * 4 + (j & 3)];
      const x = (A + f + _MD5_K[j] + M[g]) | 0;
      A = D; D = C; C = B;
      B = (B + ((x << s) | (x >>> (32 - s)))) | 0;
    }
    a0 = (a0 + A) | 0; b0 = (b0 + B) | 0; c0 = (c0 + C) | 0; d0 = (d0 + D) | 0;
  }, () => _hHexLE(a0) + _hHexLE(b0) + _hHexLE(c0) + _hHexLE(d0));
}

// ── SHA-1 ──
function _sha1() {
  const H = new Int32Array([0x67452301, 0xefcdab89 | 0, 0x98badcfe | 0, 0x10325476, 0xc3d2e1f0 | 0]);
  const W = new Int32Array(80);
  return _hBlockHasher(64, 8, true, (b, o) => {
    for (let j = 0; j < 16; j++) { const p = o + j * 4; W[j] = (b[p] << 24) | (b[p + 1] << 16) | (b[p + 2] << 8) | b[p + 3]; }
    for (let j = 16; j < 80; j++) { const x = W[j - 3] ^ W[j - 8] ^ W[j - 14] ^ W[j - 16]; W[j] = (x << 1) | (x >>> 31); }
    let [a, bb, c, d, e] = H;
    for (let j = 0; j < 80; j++) {
      let f, k;
      if (j < 20) { f = (bb & c) | (~bb & d); k = 0x5a827999; }
      else if (j < 40) { f = bb ^ c ^ d; k = 0x6ed9eba1; }
      else if (j < 60) { f = (bb & c) | (bb & d) | (c & d); k = 0x8f1bbcdc | 0; }
      else { f = bb ^ c ^ d; k = 0xca62c1d6 | 0; }
      const t = (((a << 5) | (a >>> 27)) + f + e + k + W[j]) | 0;
      e = d; d = c; c = (bb << 30) | (bb >>> 2); bb = a; a = t;
    }
    H[0] += a; H[1] += bb; H[2] += c; H[3] += d; H[4] += e;
  }, () => Array.from(H, _hHex).join(''));
}

// ── SHA-256 ──
const _SHA256_K = new Int32Array([
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
]);
function _sha256() {
  const H = new Int32Array([0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19]);
  const W = new Int32Array(64);
  return _hBlockHasher(64, 8, true, (b, o) => {
    for (let j = 0; j < 16; j++) { const p = o + j * 4; W[j] = (b[p] << 24) | (b[p + 1] << 16) | (b[p + 2] << 8) | b[p + 3]; }
    for (let j = 16; j < 64; j++) {
      const x = W[j - 15], y = W[j - 2];
      const s0 = ((x >>> 7) | (x << 25)) ^ ((x >>> 18) | (x << 14)) ^ (x >>> 3);
      const s1 = ((y >>> 17) | (y << 15)) ^ ((y >>> 19) | (y << 13)) ^ (y >>> 10);
      W[j] = (W[j - 16] + s0 + W[j - 7] + s1) | 0;
    }
    let a = H[0], bb = H[1], c = H[2], d = H[3], e = H[4], f = H[5], g = H[6], h = H[7];
    for (let j = 0; j < 64; j++) {
      const S1 = ((e >>> 6) | (e << 26)) ^ ((e >>> 11) | (e << 21)) ^ ((e >>> 25) | (e << 7));
      const t1 = (h + S1 + ((e & f) ^ (~e & g)) + _SHA256_K[j] + W[j]) | 0;
      const S0 = ((a >>> 2) | (a << 30)) ^ ((a >>> 13) | (a << 19)) ^ ((a >>> 22) | (a << 10));
      const t2 = (S0 + ((a & bb) ^ (a & c) ^ (bb & c))) | 0;
      h = g; g = f; f = e; e = (d + t1) | 0; d = c; c = bb; bb = a; a = (t1 + t2) | 0;
    }
    H[0] += a; H[1] += bb; H[2] += c; H[3] += d; H[4] += e; H[5] += f; H[6] += g; H[7] += h;
  }, () => Array.from(H, _hHex).join(''));
}

// ── SHA-512 (64-bit words as hi/lo int32 pairs) ──
const _SHA512_K = [
  0x428a2f98, 0xd728ae22, 0x71374491, 0x23ef65cd, 0xb5c0fbcf, 0xec4d3b2f, 0xe9b5dba5, 0x8189dbbc,
  0x3956c25b, 0xf348b538, 0x59f111f1, 0xb605d019, 0x923f82a4, 0xaf194f9b, 0xab1c5ed5, 0xda6d8118,
  0xd807aa98, 0xa3030242, 0x12835b01, 0x45706fbe, 0x243185be, 0x4ee4b28c, 0x550c7dc3, 0xd5ffb4e2,
  0x72be5d74, 0xf27b896f, 0x80deb1fe, 0x3b1696b1, 0x9bdc06a7, 0x25c71235, 0xc19bf174, 0xcf692694,
  0xe49b69c1, 0x9ef14ad2, 0xefbe4786, 0x384f25e3, 0x0fc19dc6, 0x8b8cd5b5, 0x240ca1cc, 0x77ac9c65,
  0x2de92c6f, 0x592b0275, 0x4a7484aa, 0x6ea6e483, 0x5cb0a9dc, 0xbd41fbd4, 0x76f988da, 0x831153b5,
  0x983e5152, 0xee66dfab, 0xa831c66d, 0x2db43210, 0xb00327c8, 0x98fb213f, 0xbf597fc7, 0xbeef0ee4,
  0xc6e00bf3, 0x3da88fc2, 0xd5a79147, 0x930aa725, 0x06ca6351, 0xe003826f, 0x14292967, 0x0a0e6e70,
  0x27b70a85, 0x46d22ffc, 0x2e1b2138, 0x5c26c926, 0x4d2c6dfc, 0x5ac42aed, 0x53380d13, 0x9d95b3df,
  0x650a7354, 0x8baf63de, 0x766a0abb, 0x3c77b2a8, 0x81c2c92e, 0x47edaee6, 0x92722c85, 0x1482353b,
  0xa2bfe8a1, 0x4cf10364, 0xa81a664b, 0xbc423001, 0xc24b8b70, 0xd0f89791, 0xc76c51a3, 0x0654be30,
  0xd192e819, 0xd6ef5218, 0xd6990624, 0x5565a910, 0xf40e3585, 0x5771202a, 0x106aa070, 0x32bbd1b8,
  0x19a4c116, 0xb8d2d0c8, 0x1e376c08, 0x5141ab53, 0x2748774c, 0xdf8eeb99, 0x34b0bcb5, 0xe19b48a8,
  0x391c0cb3, 0xc5c95a63, 0x4ed8aa4a, 0xe3418acb, 0x5b9cca4f, 0x7763e373, 0x682e6ff3, 0xd6b2b8a3,
  0x748f82ee, 0x5defb2fc, 0x78a5636f, 0x43172f60, 0x84c87814, 0xa1f0ab72, 0x8cc70208, 0x1a6439ec,
  0x90befffa, 0x23631e28, 0xa4506ceb, 0xde82bde9, 0xbef9a3f7, 0xb2c67915, 0xc67178f2, 0xe372532b,
  0xca273ece, 0xea26619c, 0xd186b8c7, 0x21c0c207, 0xeada7dd6, 0xcde0eb1e, 0xf57d4f7f, 0xee6ed178,
  0x06f067aa, 0x72176fba, 0x0a637dc5, 0xa2c898a6, 0x113f9804, 0xbef90dae, 0x1b710b35, 0x131c471b,
  0x28db77f5, 0x23047d84, 0x32caab7b, 0x40c72493, 0x3c9ebe0a, 0x15c9bebc, 0x431d67c4, 0x9c100d4c,
  0x4cc5d4be, 0xcb3e42b6, 0x597f299c, 0xfc657e2a, 0x5fcb6fab, 0x3ad6faec, 0x6c44198c, 0x4a475817,
].map((x) => x | 0);
function _sha512() {
  const H = new Int32Array([
    0x6a09e667, 0xf3bcc908, 0xbb67ae85, 0x84caa73b, 0x3c6ef372, 0xfe94f82b, 0xa54ff53a, 0x5f1d36f1,
    0x510e527f, 0xade682d1, 0x9b05688c, 0x2b3e6c1f, 0x1f83d9ab, 0xfb41bd6b, 0x5be0cd19, 0x137e2179,
  ]);
  const W = new Int32Array(160);
  // 64-bit add of (ah:al) + (bh:bl) → out[0] = hi, out[1] = lo
  const add = (ah, al, bh, bl, out) => {
    const lo = (al >>> 0) + (bl >>> 0);
    out[0] = (ah + bh + (lo > 0xffffffff ? 1 : 0)) | 0;
    out[1] = lo | 0;
  };
  const t1 = [0, 0], t2 = [0, 0], tmp = [0, 0];
  return _hBlockHasher(128, 16, true, (b, o) => {
    for (let j = 0; j < 32; j++) { const p = o + j * 4; W[j] = (b[p] << 24) | (b[p + 1] << 16) | (b[p + 2] << 8) | b[p + 3]; }
    for (let j = 16; j < 80; j++) {
      const xh = W[(j - 15) * 2], xl = W[(j - 15) * 2 + 1];
      // σ0 = rotr1 ^ rotr8 ^ shr7
      const s0h = ((xh >>> 1) | (xl << 31)) ^ ((xh >>> 8) | (xl << 24)) ^ (xh >>> 7);
      const s0l = ((xl >>> 1) | (xh << 31)) ^ ((xl >>> 8) | (xh << 24)) ^ ((xl >>> 7) | (xh << 25));
      const yh = W[(j - 2) * 2], yl = W[(j - 2) * 2 + 1];
      // σ1 = rotr19 ^ rotr61 ^ shr6
      const s1h = ((yh >>> 19) | (yl << 13)) ^ ((yl >>> 29) | (yh << 3)) ^ (yh >>> 6);
      const s1l = ((yl >>> 19) | (yh << 13)) ^ ((yh >>> 29) | (yl << 3)) ^ ((yl >>> 6) | (yh << 26));
      add(W[(j - 16) * 2], W[(j - 16) * 2 + 1], s0h, s0l, tmp);
      add(tmp[0], tmp[1], W[(j - 7) * 2], W[(j - 7) * 2 + 1], tmp);
      add(tmp[0], tmp[1], s1h, s1l, tmp);
      W[j * 2] = tmp[0]; W[j * 2 + 1] = tmp[1];
    }
    let ah = H[0], al = H[1], bh = H[2], bl = H[3], ch = H[4], cl = H[5], dh = H[6], dl = H[7];
    let eh = H[8], el = H[9], fh = H[10], fl = H[11], gh = H[12], gl = H[13], hh = H[14], hl = H[15];
    for (let j = 0; j < 80; j++) {
      // Σ1(e) = rotr14 ^ rotr18 ^ rotr41
      const S1h = ((eh >>> 14) | (el << 18)) ^ ((eh >>> 18) | (el << 14)) ^ ((el >>> 9) | (eh << 23));
      const S1l = ((el >>> 14) | (eh << 18)) ^ ((el >>> 18) | (eh << 14)) ^ ((eh >>> 9) | (el << 23));
      const chh = (eh & fh) ^ (~eh & gh), chl = (el & fl) ^ (~el & gl);
      add(hh, hl, S1h, S1l, t1);
      add(t1[0], t1[1], chh, chl, t1);
      add(t1[0], t1[1], _SHA512_K[j * 2], _SHA512_K[j * 2 + 1], t1);
      add(t1[0], t1[1], W[j * 2], W[j * 2 + 1], t1);
      // Σ0(a) = rotr28 ^ rotr34 ^ rotr39
      const S0h = ((ah >>> 28) | (al << 4)) ^ ((al >>> 2) | (ah << 30)) ^ ((al >>> 7) | (ah << 25));
      const S0l = ((al >>> 28) | (ah << 4)) ^ ((ah >>> 2) | (al << 30)) ^ ((ah >>> 7) | (al << 25));
      const mjh = (ah & bh) ^ (ah & ch) ^ (bh & ch), mjl = (al & bl) ^ (al & cl) ^ (bl & cl);
      add(S0h, S0l, mjh, mjl, t2);
      hh = gh; hl = gl; gh = fh; gl = fl; fh = eh; fl = el;
      add(dh, dl, t1[0], t1[1], tmp); eh = tmp[0]; el = tmp[1];
      dh = ch; dl = cl; ch = bh; cl = bl; bh = ah; bl = al;
      add(t1[0], t1[1], t2[0], t2[1], tmp); ah = tmp[0]; al = tmp[1];
    }
    const v = [ah, al, bh, bl, ch, cl, dh, dl, eh, el, fh, fl, gh, gl, hh, hl];
    for (let k = 0; k < 16; k += 2) { add(H[k], H[k + 1], v[k], v[k + 1], tmp); H[k] = tmp[0]; H[k + 1] = tmp[1]; }
  }, () => Array.from(H, _hHex).join(''));
}

// ── POSIX cksum: CRC-32 (poly 0x04C11DB7, not reflected) over the bytes, then the length ──
const _CKSUM_T = (() => {
  const t = new Int32Array(256);
  for (let i = 0; i < 256; i++) {
    let c = i << 24;
    for (let k = 0; k < 8; k++) c = (c & 0x80000000) ? (c << 1) ^ 0x04c11db7 : c << 1;
    t[i] = c;
  }
  return t;
})();
function _cksum() {
  let crc = 0, total = 0;
  return {
    update(b) {
      for (let i = 0; i < b.length; i++) crc = (crc << 8) ^ _CKSUM_T[((crc >>> 24) ^ b[i]) & 255];
      total += b.length;
      return this;
    },
    // → "CRC SIZE" (decimal), what cksum prints before the name
    hex() {
      let n = total, c = crc;
      while (n > 0) { c = (c << 8) ^ _CKSUM_T[((c >>> 24) ^ (n & 255)) & 255]; n = Math.floor(n / 256); }
      return `${(~c) >>> 0} ${total}`;
    },
  };
}

const _HASHERS = { md5: _md5, sha1: _sha1, sha256: _sha256, sha512: _sha512, cksum: _cksum };

export function createHasher(name) {
  const f = _HASHERS[name];
  if (!f) throw new Error(`unknown hash ${name}`);
  return f();
}
