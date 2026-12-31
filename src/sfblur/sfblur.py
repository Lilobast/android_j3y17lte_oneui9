#!/usr/bin/env python3
"""sfblur.py <surfaceflinger in> <out>: fewer blur computations while something opens, same look.

One UI 9 blurs the background of the open shade twice per frame (strength 250 for the window, 300 for the cards)
and again for every small change of strength while something opens: 15-28 ms of GPU time per frame on the J3, 60 fps
allow 16.7. Areas of equal strength share one result, and an unchanged strength over an unchanged background is
kept from the frame before. So round the strength where SkiaRenderEngine::drawLayersInternal reads it (blur regions):
  276 and more unchanged; 216..275 -> 250; 16..215 -> three significant bits (32,40,48,56,64,80,...,128,160,192); below 16 unchanged.
The cards' 300 must NOT become 250 too (test image t38 did that): the cards lie over the already blurred window, so
the two results differ, and with one strength each throws the other out of the compositor's memory: the shade then blurs
in every frame, even standing still (measured 31 December 2026: 64 computations instead of 45).
The motion itself keeps its 60 pictures per second. Blur stays live: a changed background is always blurred again.
"""
import struct,sys
SITE=0x40d89c                      # ldr w20,[x8]   x8 = region (0x90 bytes each), strength first; next instruction is a call
def w(b,o): return struct.unpack_from('<I',b,o)[0]
def asm(cave):
    # w9-w11 are free here (a call follows), x0 and x8 must stay
    I=[0xB9400114,                 # ldr  w20,[x8]
       0x7104529F,                 # cmp  w20,#276
       None,                       # b.hs out
       0x7103629F,                 # cmp  w20,#216
       None,                       # b.hs big
       0x7100429F,                 # cmp  w20,#16
       None,                       # b.lo out
       0x5AC01289,                 # clz  w9,w20
       0x528003AA,                 # mov  w10,#29
       0x4B090149,                 # sub  w9,w10,w9        shift = bits below the top three
       0x5280002B,                 # mov  w11,#1
       0x1AC9216B,                 # lsl  w11,w11,w9
       0x0B4B0694,                 # add  w20,w20,w11,lsr #1
       0x1AC92694,                 # lsr  w20,w20,w9
       0x1AC92294,                 # lsl  w20,w20,w9
       0x14000002,                 # b    out
       0x52801F54,                 # big: mov w20,#250
       0xB9000114,                 # out: str w20,[x8]
       0xD65F03C0]                 # ret
    big,out=16,17
    I[2]=0x54000000|((out-2)<<5)|2; I[4]=0x54000000|((big-4)<<5)|2; I[6]=0x54000000|((out-6)<<5)|3
    return struct.pack('<%dI'%len(I),*I)
def patch(b):
    b=bytearray(b)
    ph,n=struct.unpack_from('<Q',b,32)[0],struct.unpack_from('<H',b,56)[0]; seg=None
    for i in range(n):
        t,fl,off,va,_,fs,ms,al=struct.unpack_from('<IIQQQQQQ',b,ph+56*i)
        if t==1 and fl&1: seg=(ph+56*i,off,va,fs,ms,al)
    p,off,va,fs,ms,al=seg; assert off==va and fs==ms
    cave=(va+fs+15)&~15; code=asm(cave); end=(va+fs+al-1)&~(al-1)
    assert cave+len(code)<=end and not any(b[va+fs:end]),'no free room at the end of the code'
    assert w(b,SITE)==0xB9400114,'not the expected build'          # ldr w20,[x8]
    assert w(b,SITE-8)==0x52800040 and w(b,SITE+4)==0xF90053E8 and w(b,SITE+8)>>26==0x25,'surroundings differ'  # mov w0,#2 / str x8,[sp,#0xa0] / bl
    b[cave:cave+len(code)]=code
    struct.pack_into('<I',b,SITE,0x94000000|(((cave-SITE)>>2)&0x3ffffff))
    struct.pack_into('<QQ',b,p+32,cave+len(code)-va,cave+len(code)-va)
    return bytes(b),cave
def q(r): 
    if r>=276: return r
    if r>=216: return 250
    if r<16: return r
    s=r.bit_length()-3; return (r+((1<<s)>>1))>>s<<s
def check(b):
    o=w(b,SITE); assert o>>26==0x25,'not patched'; c=SITE+((o&0x3ffffff)<<2); a=asm(c); assert b[c:c+len(a)]==a,'other addition'
if __name__=='__main__':
    if sys.argv[1]=='--check': check(open(sys.argv[2],'rb').read()); sys.exit()
    o,c=patch(open(sys.argv[1],'rb').read()); open(sys.argv[2],'wb').write(o); print('patched, addition at %#x'%c)
