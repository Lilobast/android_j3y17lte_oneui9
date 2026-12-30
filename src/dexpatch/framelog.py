# framelog.py <framework dir>: View.setRequestedFrameRate builds and logs a list of its callers on every call (about 3 % of System UI's main
# thread while the quick panel moves; the method is not compiled either). The log line is jumped over, everything else in the method stays.
# CRC32 and adler32 of the dex stay Samsung's, so all compiled code stays valid; the filler for that sits in the jumped-over part.
import os, struct, sys, zipfile, zlib, functools
J = sys.argv[1] + '/framework.jar'; j = bytearray(open(J, 'rb').read()); Z = zipfile.ZipFile(J)
P = bytes.fromhex('38002d00')  # if-eqz v0, +2d; the 41 units after it are the log line, then iput v3, v2
hits = []
for n in Z.namelist():
    if n.startswith('classes') and n.endswith('.dex'):
        d = Z.read(n); o = d.find(P)
        while o >= 0:
            q = o + 4
            if d[q:q + 2] == b'\x22\x00' and d[q + 4:q + 6] == b'\x1b\x01' and d[q + 82:q + 84] == b'\x59\x23' and d[q + 48:q + 50] == b'\x12\x51': hits.append((n, q))
            o = d.find(P, o + 1)
assert len(hits) == 1, hits
name, q = hits[0]; zi = Z.getinfo(name); assert zi.compress_type == 0; old = zi.CRC; size = zi.file_size
a = zi.header_offset + 30 + sum(struct.unpack_from('<HH', j, zi.header_offset + 26)); dex = bytearray(j[a:a + size]); assert zlib.crc32(dex) == old
hd = []; o = 0
while o < size:
    fs = struct.unpack_from('<I', dex, o + 32)[0]; assert dex[o:o + 4] == b'dex\n' and zlib.adler32(dex[o + 12:o + fs]) == struct.unpack_from('<I', dex, o + 8)[0]; hd.append((o, fs)); o += fs
# goto/16 +41; then four "const-wide v0, <8 bytes>" as filler; then nops
code = bytearray(b'\x29\x00\x29\x00' + (b'\x18\x00' + b'\x80' * 8) * 4); code += bytes(82 - len(code)); dex[q:q + 82] = code
S = [q + 4 + 10 * w + 2 + 3 * g for w in range(4) for g in range(2)]  # 8 groups of 3 filler bytes
for o, fs in hd: struct.pack_into('<I', dex, o + 8, zlib.adler32(dex[o + 12:o + fs]))
def zeros(c, k):  # CRC state after k more zero bytes
    mat = [0xEDB88320 if i == 0 else 1 << (i - 1) for i in range(32)]
    mul = lambda m, v: functools.reduce(lambda r, i: r ^ (m[i] if v >> i & 1 else 0), range(32), 0)
    k *= 8
    while k:
        if k & 1: c = mul(mat, c)
        mat = [mul(mat, x) for x in mat]; k >>= 1
    return c
want = zlib.crc32(dex) ^ old
base = {b: zlib.crc32(bytes([1 << b])) ^ zlib.crc32(b'\0') for b in range(8)}
unit = {p: [zeros(base[b], size - p - 1) for b in range(8)] for s in S for p in (s, s + 1, s + 2)}
def eff(p, x):
    r = 0
    for b in range(8):
        if x >> b & 1: r ^= unit[p][b]
    return r
opts = [[(eff(p, 0x80 ^ (0x80 + d)) ^ eff(p + 1, 0x80 ^ (0x80 - 2 * d)) ^ eff(p + 2, 0x80 ^ (0x80 + d)), d) for d in range(-50, 51)] for p in S]
def half(gs):
    r = [(0, ())]
    for g in gs: r = [(c ^ x, ds + (d,)) for c, ds in r for x, d in opts[g]]
    return r
L = dict(half(range(3))); hit = None  # 3 groups in memory, the other ones searched
for c1, d1 in half((3, 4)):
    for c2, d2 in half((5,)):
        k = c1 ^ c2 ^ want
        if k in L: hit = L[k] + d1 + d2 + (0, 0); break
    if hit: break
assert hit, 'no solution'
for p, d in zip(S, hit): dex[p] += d; dex[p + 1] -= 2 * d; dex[p + 2] += d
assert zlib.crc32(dex) == old and all(zlib.adler32(dex[o + 12:o + fs]) == struct.unpack_from('<I', dex, o + 8)[0] for o, fs in hd)
j[a:a + size] = dex; m = os.stat(J).st_mode & 0o777; os.unlink(J); open(J, 'wb').write(j); os.chmod(J, m)  # hard link: never write in place
z = zipfile.ZipFile(J); assert z.testzip() is None
print('no caller list per frame rate request:', name, 'crc %08x kept, dex files %d' % (old, len(hd)))
