# vdonce.py <libhwui.so> <out>: an icon (vector drawable) that is marked as changed but never drawn, because it is clipped or hidden, asked for a
# redraw of its whole layer in every frame, for ever (quick settings page: 3 layers, 16 ms of GPU per frame). Now it asks 8 times (one icon can be in
# several layers), then only again after its next change; it stays marked, so it is painted fresh when it does show up.
# mCache.dirty (Tree+0xb0): 0 clean, bit 0 = ask for a redraw (all writers store 1 or OR 1), other bits = count; 0x80 = changed, asked often enough.
import struct,sys
b=bytearray(open(sys.argv[1],'rb').read()); W=lambda a:struct.unpack_from('<I',b,a)[0]
def put(a,old,new): assert W(a)==old,(hex(a),hex(W(a))); struct.pack_into('<I',b,a,new)
B=lambda a,t:0x14000000|((t-a)>>2)&0x3ffffff
# text segment: address = place in the file; the free rest of its last page takes 7 instructions
po,=struct.unpack_from('<Q',b,32); n,=struct.unpack_from('<H',b,56)
for i in range(n):
    p=po+56*i; ty,fl,off,va,_,fs,ms,_=struct.unpack_from('<IIQQQQQQ',b,p)
    if ty==1 and fl&1: break
assert off==va and fs==ms; C=(va+fs+15)&~15; assert C+28<=(va+fs+4095)&~4095 and not any(b[va+fs:C+32])
L=0x4378e0
put(0x437658,0x7100051f,0x36000000|((L-0x437658)>>2&0x3fff)<<5|8)  # cmp w8,#1 -> tbz w8,#0,next icon
put(0x43765c,0x54000001|((L-0x43765c)>>2)<<5,0xd503201f)           # b.ne next -> nop
assert W(0x437904)==0x52800035 and W(0x437908)==0x39000000|0xc8<<10|8<<5|21
put(0x43790c,B(0x43790c,L),B(0x43790c,C))
for k,w in enumerate([0x39400000|0xb0<<10|8<<5|9, 0x11000929, 0x721c013f, 0x5280100a, 0x1a891149, 0x39000000|0xb0<<10|8<<5|9, B(C+24,L)]): struct.pack_into('<I',b,C+4*k,w)
put(0x5a3330,0x7100051f,0x7100011f)                                # drawing: cmp w8,#1 / b.eq repaint -> cmp w8,#0 / b.ne
w=W(0x5a3334); assert w&0xff00001f==0x54000000; put(0x5a3334,w,w|1)
struct.pack_into('<QQ',b,p+32,C+28-va,C+28-va); open(sys.argv[2],'wb').write(b); print('ok cave',hex(C))
