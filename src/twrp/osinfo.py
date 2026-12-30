# osinfo.py <system.img (EROFS)> <build.prop> [write]: TWRP of the J3 (kernel 3.18) can't read EROFS, so it says "No OS installed" and Magisk's zip stops.
# EROFS leaves the first 1024 bytes of the partition free. A complete read-only cramfs fits there, with only the version lines of build.prop:
#   /build.prop, /system/build.prop (same data), /init (link, as on every phone with the system as root), /system/bin and /vendor (empty)
# Android's own kernel mounts the partition as EROFS (superblock at 1024) and never looks at it.
import struct, sys, zlib
img, prop = sys.argv[1:3]
want = ['ro.build.version.sdk', 'ro.build.version.release', 'ro.build.display.id', 'ro.product.cpu.abi', 'ro.product.cpu.abilist', 'ro.product.device', 'ro.product.model', 'ro.build.version.security_patch']
kv = dict(l.split('=', 1) for l in open(prop, encoding='utf-8').read().splitlines() if '=' in l and not l.startswith('#'))
for k, v in (('ro.product.device', 'j3y17lte'), ('ro.product.model', 'SM-J330F'), ('ro.build.display.id', 'OneUI9')): kv[k] = v
kv.setdefault('ro.product.cpu.abi', 'arm64-v8a'); kv.setdefault('ro.product.cpu.abilist', 'arm64-v8a')
text = ''.join('%s=%s\n' % (k, kv[k]) for k in want if k in kv).encode(); assert b'version.sdk=' in text
def comp(d): return zlib.compress(d, 9)
def inode(mode, size, name, offset):  # mode16 uid16 | size24 gid8 | namelen6 offset26, both in units of 4
    n = (len(name) + 3) // 4
    return struct.pack('<HHII', mode, 0, size, n | (offset // 4) << 6) + name.ljust(4 * n, b'\0')
def dirsize(names): return sum(12 + (len(n) + 3) // 4 * 4 for n in names)
root = [b'build.prop', b'init', b'system', b'vendor']; sub = [b'bin', b'build.prop']  # sorted
R = 76; S = R + dirsize(root); D = S + dirsize(sub)
def block(d): c = comp(d); return c
c = block(text); link = b'/system/bin/init'; cl = block(link)
F = D; fdata = struct.pack('<I', F + 4 + len(c)) + c; L = (F + len(fdata) + 3) // 4 * 4; ldata = struct.pack('<I', L + 4 + len(cl)) + cl; end = L + len(ldata)
rootd = inode(0o100644, len(text), b'build.prop', F) + inode(0o120777, len(link), b'init', L) + inode(0o040755, dirsize(sub), b'system', S) + inode(0o040755, 0, b'vendor', 0)
subd = inode(0o040755, 0, b'bin', 0) + inode(0o100644, len(text), b'build.prop', F)
assert len(rootd) == S - R and len(subd) == D - S and end <= 1024, end
body = (rootd + subd + fdata).ljust(L - R, b'\0') + ldata
def sup(crc): return struct.pack('<III I 16s IIII 16s', 0x28cd3d45, 4096, 0x3, 0, b'Compressed ROMFS', crc, 0, 2, 7, b'OneUI9') + struct.pack('<HHII', 0o040755, 0, len(rootd), (R // 4) << 6)
assert len(sup(0)) == 76
full = (sup(0) + body).ljust(4096, b'\0'); full = sup(zlib.crc32(full)) + full[76:]
with open(img, 'r+b' if sys.argv[3:] else 'rb') as f:
    h = f.read(1152); assert h[1024:1028] == bytes.fromhex('e2e1f5e0'), 'no EROFS'; assert h[:1024] == bytes(1024) or h[:4] == struct.pack('<I', 0x28cd3d45), 'start not empty'
    if sys.argv[3:]: f.seek(0); f.write(full[:1024])
print('OS info for TWRP: %d of 1024 bytes, %d lines' % (end, text.count(b'\n')))
if not sys.argv[3:]: open('osinfo.bin', 'wb').write(full[:1024])
