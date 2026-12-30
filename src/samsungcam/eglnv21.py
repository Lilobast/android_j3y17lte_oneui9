# eglnv21.py <libEGL_mesa.so> <out>: the table droid_yuv_formats (u_gralloc_internal.c) learns NV21; replaces {IMPLEMENTATION_DEFINED, YCrCb, 1, AYUV}, a hack for other phones
import struct,sys
b=bytearray(open(sys.argv[1],'rb').read()); f=lambda s:struct.unpack('<I',s.encode())[0]
yv=0x32315659
def e(n,o,s,c): return struct.pack('<iiII',n,o,s,f(c))
hit=[(cb,cr) for cb,cr in ((0,1),(1,2),(1,0)) if b.count(e(0x22,cb,2,'NV12')+e(0x22,cb,1,'YU12')+e(0x22,cr,1,'YV12')+e(0x22,cr,1,'AYUV'))==1]
assert len(hit)==1,hit
cr=hit[0][1]; a=e(0x22,cr,1,'AYUV'); assert b.count(a)==1; i=b.index(a); b[i:i+16]=e(0x11,cr,2,'NV21')
open(sys.argv[2],'wb').write(b); print('patched at %#x, order %s'%(i,hit[0]))
