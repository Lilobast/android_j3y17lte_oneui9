# axmlval.py in.xml out.xml <attribute> <old string> <new string>: a compiled Android XML; the one attribute with the old value gets the
# new one (a string that is in the file already), nothing moves or changes size
import struct, sys
src, dst, attr, old, new = sys.argv[1:]
d = bytearray(open(src, 'rb').read())
t, h, n = struct.unpack_from('<HHI', d, 8); assert t == 1  # string pool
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
s = [text(i) for i in range(cnt)]; assert s.count(old) == 1 and s.count(new) == 1, (s.count(old), s.count(new))
o, hits = 8, 0
while o < len(d):
    t, h, size = struct.unpack_from('<HHI', d, o)
    if t == 0x102:  # start of an element
        astart, asize, acount = struct.unpack_from('<HHH', d, o + h + 8)
        for k in range(acount):
            p = o + h + astart + k * asize
            _, name, raw, _, _, kind, data = struct.unpack_from('<IIIHBBI', d, p)
            if s[name] == attr and kind == 3 and s[data] == old:
                i = s.index(new); struct.pack_into('<I', d, p + 8, i); struct.pack_into('<I', d, p + 16, i); hits += 1
    o += size
assert hits == 1, hits
open(dst, 'wb').write(d)
