# mk.py <libui.so of an apex> <out>: same change as in the system's libui: accept our memory allocator (mapper 2.1) on API 36+
import sys
b=bytearray(open(sys.argv[1],'rb').read()); old=bytes.fromhex('1f8c0071'); new=bytes.fromhex('1ffc1f71'); n=0
for i in range(0,len(b)-3,4):
    if b[i:i+4]==old: b[i:i+4]=new; n+=1; print(hex(i))
assert n>0; open(sys.argv[2],'wb').write(b); print(n,'checks changed')
