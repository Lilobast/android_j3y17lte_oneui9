# shadowscale.py <libhwui.so> <out>  |  --check <libhwui.so>
# Skia's drawFastShadow refuses views whose scale differs between x and y and then computes every elevation shadow as a real blur
# (mask + 2 blur passes, each frame). Our stretch (strips.c) scales exactly that way, so pages with cards and buttons fell to 26-46 fps at the
# end of the page. ShadowCircularRRectOp maps the rectangle with the matrix and only takes the radius from the x scale: good up to 0.5 difference.
import struct,sys
A=0x5876fc; OLD,NEW=0x1e270101,0x1e2c1001	# fmov s1, w8 (1/4096) -> fmov s1, #0.5
chk=sys.argv[1]=='--check'; b=bytearray(open(sys.argv[2 if chk else 1],'rb').read()); W=lambda a:struct.unpack_from('<I',b,a)[0]
if chk: sys.exit(W(A)!=NEW)
assert W(A)==OLD and W(0x586468)==0xd503233f and W(0x5876e4)==0x52a73008 and W(0x587700)==0x1e212000, hex(W(A))
struct.pack_into('<I',b,A,NEW); open(sys.argv[2],'wb').write(b); print('shadows of stretched views: fast way')
