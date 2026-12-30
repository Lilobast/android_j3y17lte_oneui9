# apkswap.py <apk> <entry> <new file> <out.apk>: replace one compressed entry in place; it must not get bigger than its old room, so nothing
# else in the file moves (alignment, compiled code and the old signing block stay as they are; system apps are not checked against it)
import struct, sys, zipfile, zlib
src, name, nf, dst = sys.argv[1:]
b = bytearray(open(src, 'rb').read()); old = bytes(b); d = open(nf, 'rb').read()
z = zipfile.ZipFile(src); i = z.getinfo(name); assert i.compress_type == 8
best = None
for l in (9, 6):
    for m in (8, 9):
        for s in (0, 1, 3):
            c = zlib.compressobj(l, 8, -15, m, s); x = c.compress(d) + c.flush()
            if best is None or len(x) < len(best): best = x
h = i.header_offset; a = h + 30 + sum(struct.unpack_from('<HH', b, h + 26)); assert len(best) <= i.compress_size, (len(best), i.compress_size)
b[a:a + i.compress_size] = best + b'\0' * (i.compress_size - len(best))
crc = zlib.crc32(d)
def head(o):  # flags, ..., crc, sizes; offsets as in a local header
    struct.pack_into('<H', b, o, struct.unpack_from('<H', b, o)[0] & ~8); struct.pack_into('<III', b, o + 8, crc, len(best), len(d))
head(h + 6)
p = z.start_dir
while True:
    assert b[p:p + 4] == b'PK\1\2'
    n, e, k = struct.unpack_from('<3H', b, p + 28)
    if b[p + 46:p + 46 + n] == name.encode(): head(p + 8); break
    p += 46 + n + e + k
assert len(b) == len(old); open(dst, 'wb').write(b)
y = zipfile.ZipFile(dst); assert y.read(name) == d and y.namelist() == z.namelist()
assert [q.filename for q in y.infolist() if (q.CRC, q.header_offset, q.compress_size) != (lambda w: (w.CRC, w.header_offset, w.compress_size))(z.getinfo(q.filename))] == [name]
print('ok: room', i.compress_size, 'used', len(best))
