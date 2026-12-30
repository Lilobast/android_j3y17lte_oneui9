# core2.py <libcore2nativeutil.camera.samsung.so> <out>: the camera app keeps plain NV21 for the preview instead of Exynos' two-part NV21M (285), which Mesa cannot show
import sys
b=bytearray(open(sys.argv[1],'rb').read()); a=bytes.fromhex('b3238052'); n=bytes.fromhex('33028052')  # mov w19,#0x11d -> mov w19,#0x11
assert b.count(a)==1,b.count(a); i=b.index(a); b[i:i+4]=n; open(sys.argv[2],'wb').write(b); print('patched at %#x'%i)
