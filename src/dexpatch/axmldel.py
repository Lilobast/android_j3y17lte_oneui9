# axmldel.py <in.xml> <out.xml> <key> [...]: a compiled Android XML; the elements with these android:key values (no children) are replaced by an
# empty text node of the same size, so nothing moves. Settings pages skip text between the lines.
import struct, sys
src, dst, *keys = sys.argv[1:]
d = bytearray(open(src, 'rb').read())
t, h, n = struct.unpack_from('<HHI', d, 8); assert t == 1
cnt, _, flags, start, _ = struct.unpack_from('<IIIII', d, 16); utf8 = flags & 0x100
def text(i):
    o = 8 + start + struct.unpack_from('<I', d, 8 + h + 4 * i)[0]
    if utf8:
        for _ in (0, 1):
            l = d[o]; o += 1
            if l & 0x80: l = (l & 0x7f) << 8 | d[o]; o += 1
        return d[o:o + l].decode()
    l, = struct.unpack_from('<H', d, o); o += 2; assert l < 0x8000
    return d[o:o + 2 * l].decode('utf-16le')
s = [text(i) for i in range(cnt)]; o, C = 8, []
while o < len(d): c = struct.unpack_from('<HHI', d, o); C.append((o, *c)); o += c[2]
done = []
for (o, t, h, z), (o2, t2, h2, z2) in zip(C, C[1:]):
    if t != 0x102: continue
    a, w, k = struct.unpack_from('<HHH', d, o + h + 8)
    for i in range(k):
        _, name, _, _, _, kind, data = struct.unpack_from('<IIIHBBI', d, o + h + a + i * w)
        if s[name] == 'key' and kind == 3 and s[data] in keys:
            assert t2 == 0x103 and o2 == o + z, 'has children'; line = d[o + 8:o + 12]; q = z + z2
            d[o:o + q] = struct.pack('<HHI', 0x104, 16, q) + line + b'\xff' * 4 + struct.pack('<IHBBI', 0, 8, 0, 0, 0) + bytes(q - 28); done.append(s[data])
assert sorted(done) == sorted(keys), done
open(dst, 'wb').write(d); print('removed:', *done)
