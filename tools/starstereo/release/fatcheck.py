"""FATCHECK.PY -- a floppy image read back the way DOS reads one (BPB, FAT chains, root directory), each file compared
with the one it was made from. python fatcheck.py IMAGE DIR  -- prints each file: ok, or what differs; exits 1 if any."""
import os, struct, sys

img, ref = open(sys.argv[1], 'rb').read(), sys.argv[2]
bps, spc, res, nfat, nroot, tot, media, fatsz = struct.unpack_from('<HBHBHHBH', img, 11)
fat = img[res * bps:(res + fatsz) * bps]
root0 = (res + nfat * fatsz) * bps
data0 = root0 + nroot * 32
def nxt(c):
    o = c * 3 // 2
    v = fat[o] | fat[o + 1] << 8
    return (v >> 4) if c & 1 else (v & 0xFFF)
bad = 0
for k in range(nroot):
    e = img[root0 + k * 32:root0 + k * 32 + 32]
    if e[0] in (0, 0xE5) or e[11] & 0x08: continue
    name = e[:8].decode('latin1').strip() + ('.' + e[8:11].decode('latin1').strip() if e[8:11].strip() else '')
    clus, size = struct.unpack_from('<HI', e, 26)
    out, c, seen = bytearray(), clus, 0
    while size and 2 <= c < 0xFF8 and seen < 5000:
        out += img[data0 + (c - 2) * spc * bps:data0 + (c - 1) * spc * bps]; c = nxt(c); seen += 1
    out = bytes(out[:size])
    p = os.path.join(ref, name)
    want = open(p, 'rb').read() if os.path.exists(p) else None
    ok = want is not None and want == out
    bad += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {name:12} {size:8}" + ('' if ok else ('  (no reference)' if want is None else f'  differs (ref {len(want)})')))
print(f'{tot} sectors, {spc} a cluster, media {media:02X}: ' + ('all the same' if not bad else f'{bad} differ'))
sys.exit(1 if bad else 0)
