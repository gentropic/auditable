// FAT16 on a raw hard-disk image (first MBR partition): list, read, write (create/overwrite), mkdir.
// Enough for putting files into a DOS C: drive from the host and reading them back. 8.3 names only.
import fs from 'node:fs';

export class Fat16 {
  constructor(file, mode = 'r+') {
    this.file = file;
    this.fd = fs.openSync(file, mode);
    const mbr = this.rd(0, 512);
    this.base = mbr.readUInt32LE(446 + 8) * 512;
    const b = this.rd(this.base, 512);
    this.bps = b.readUInt16LE(11); this.spc = b[13]; this.res = b.readUInt16LE(14); this.nf = b[16];
    this.nroot = b.readUInt16LE(17); this.spf = b.readUInt16LE(22);
    this.total = b.readUInt16LE(19) || b.readUInt32LE(32);
    this.fatAt = this.base + this.res * this.bps;
    this.rootAt = this.fatAt + this.nf * this.spf * this.bps;
    this.dataAt = this.rootAt + this.nroot * 32;
    this.csize = this.spc * this.bps;
    this.fat = this.rd(this.fatAt, this.spf * this.bps);
    this.nclus = Math.floor((this.total - (this.dataAt - this.base) / this.bps) / this.spc) + 2;
  }
  rd(at, n) { const b = Buffer.alloc(n); fs.readSync(this.fd, b, 0, n, at); return b; }
  wr(at, b) { fs.writeSync(this.fd, b, 0, b.length, at); }
  close() { for (let i = 0; i < this.nf; i++) this.wr(this.fatAt + i * this.spf * this.bps, this.fat); fs.closeSync(this.fd); }
  next(c) { return this.fat.readUInt16LE(c * 2); }
  chain(c) { const out = []; while (c >= 2 && c < 0xFFF8 && out.length < 70000) { out.push(c); c = this.next(c); } return out; }
  cat(c) { return this.dataAt + (c - 2) * this.csize; }
  // a directory: { at: [byte offsets of its 32-byte slots] }
  dirSlots(clus) {
    if (!clus) return Array.from({ length: this.nroot }, (_, i) => this.rootAt + i * 32);
    const s = [];
    for (const c of this.chain(clus)) for (let i = 0; i < this.csize / 32; i++) s.push(this.cat(c) + i * 32);
    return s;
  }
  entries(clus) {
    const out = [];
    for (const at of this.dirSlots(clus)) {
      const e = this.rd(at, 32);
      if (e[0] === 0) break;
      if (e[0] === 0xE5 || (e[11] & 0x0F) === 0x0F || e[11] & 0x08) continue;
      const n = e.toString('latin1', 0, 8).trim(), x = e.toString('latin1', 8, 11).trim();
      out.push({ name: x ? `${n}.${x}` : n, attr: e[11], clus: e.readUInt16LE(26), size: e.readUInt32LE(28), at });
    }
    return out;
  }
  find(p) {   // -> entry or {clus:0} for root
    const parts = p.replace(/^[A-Za-z]:/, '').split(/[\\/]/).filter(Boolean).map((s) => s.toUpperCase());
    let cur = { clus: 0, attr: 0x10, name: '\\' };
    for (const s of parts) {
      if (!(cur.attr & 0x10)) return null;
      cur = this.entries(cur.clus).find((e) => e.name === s);
      if (!cur) return null;
    }
    return cur;
  }
  list(p = '\\') { const d = this.find(p); return d ? this.entries(d.clus) : null; }
  read(p) {
    const e = this.find(p);
    if (!e || e.attr & 0x10) return null;
    return Buffer.concat(this.chain(e.clus).map((c) => this.rd(this.cat(c), this.csize))).subarray(0, e.size);
  }
  alloc(n) {
    const got = [];
    for (let c = 2; c < this.nclus && got.length < n; c++) if (this.fat.readUInt16LE(c * 2) === 0) got.push(c);
    if (got.length < n) throw new Error('disk full');
    got.forEach((c, i) => this.fat.writeUInt16LE(i + 1 < got.length ? got[i + 1] : 0xFFFF, c * 2));
    return got;
  }
  free(c) { for (const k of this.chain(c)) this.fat.writeUInt16LE(0, k * 2); }
  name83(s) {
    const [n, x = ''] = s.replace(/[a-z]/g, (c) => c.toUpperCase()).split('.');   // (ASCII only: a UTF-8 name's bytes as they are)
    if (n.length > 8 || x.length > 3) throw new Error(`not 8.3: ${s}`);
    return Buffer.from(n.padEnd(8) + x.padEnd(3), 'latin1');
  }
  stamp(e) {   // 2026-12-02 12:00
    const t = (12 << 11), d = ((2026 - 1980) << 9) | (12 << 5) | 2;
    e.writeUInt16LE(t, 22); e.writeUInt16LE(d, 24);
  }
  slotIn(dirClus) {
    let slots = this.dirSlots(dirClus);
    for (const at of slots) { const b = this.rd(at, 1)[0]; if (b === 0 || b === 0xE5) return at; }
    if (!dirClus) throw new Error('root full');
    const chain = this.chain(dirClus), [c] = this.alloc(1);
    this.fat.writeUInt16LE(c, chain[chain.length - 1] * 2);
    this.wr(this.cat(c), Buffer.alloc(this.csize));
    return this.cat(c);
  }
  write(p, data) {
    const parts = p.replace(/^[A-Za-z]:/, '').split(/[\\/]/).filter(Boolean);
    const name = parts.pop(), dir = this.find(parts.join('\\') || '\\');
    if (!dir || !(dir.attr & 0x10)) throw new Error(`no dir for ${p}`);
    const old = this.entries(dir.clus).find((e) => e.name === name.toUpperCase());
    if (old) this.free(old.clus);
    const n = Math.ceil(data.length / this.csize), cl = n ? this.alloc(n) : [];
    cl.forEach((c, i) => { const b = Buffer.alloc(this.csize); data.copy(b, 0, i * this.csize, (i + 1) * this.csize); this.wr(this.cat(c), b); });
    const at = old ? old.at : this.slotIn(dir.clus), e = Buffer.alloc(32);
    this.name83(name).copy(e, 0); e[11] = 0x20; this.stamp(e);
    e.writeUInt16LE(cl[0] || 0, 26); e.writeUInt32LE(data.length, 28);
    this.wr(at, e);
  }
  mkdir(p) {
    if (this.find(p)) return;
    const parts = p.replace(/^[A-Za-z]:/, '').split(/[\\/]/).filter(Boolean);
    const name = parts.pop(), dir = this.find(parts.join('\\') || '\\');
    const [c] = this.alloc(1), blk = Buffer.alloc(this.csize);
    const dot = (nm, cl) => { const e = Buffer.alloc(32); Buffer.from(nm.padEnd(11), 'latin1').copy(e); e[11] = 0x10; this.stamp(e); e.writeUInt16LE(cl, 26); return e; };
    dot('.', c).copy(blk, 0); dot('..', dir.clus).copy(blk, 32);
    this.wr(this.cat(c), blk);
    const at = this.slotIn(dir.clus), e = Buffer.alloc(32);
    this.name83(name).copy(e, 0); e[11] = 0x10; this.stamp(e); e.writeUInt16LE(c, 26);
    this.wr(at, e);
  }
}

// CLI: node fat16.mjs <img> ls [path] | cat <path>
if (import.meta.url.endsWith(process.argv[1].replace(/\\/g, '/').split('/').pop())) {
  const [img, cmd, p] = process.argv.slice(2);
  const f = new Fat16(img);
  if (cmd === 'ls') for (const e of f.list(p || '\\') || []) console.log(`${e.attr & 0x10 ? '<DIR>' : String(e.size).padStart(9)}  ${e.name}`);
  if (cmd === 'cat') process.stdout.write(f.read(p) || '(none)\n');
  fs.closeSync(f.fd);
}
