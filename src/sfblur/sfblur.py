#!/usr/bin/env python3
"""sfblur.py <surfaceflinger in> <out>: fewer blur computations in Samsung's compositor, practically the same look.

The J3 needs 15-28 ms of GPU time for a frame that computes blur; 60 fps allow 16.7. Two changes:
1. Strength (ROUND). While something opens, the strength changes a little in nearly every frame, and each new strength
   is a new blur. An unchanged strength over an unchanged background is kept from the frame before. So:
   276 and more unchanged; 208..275 -> 250; 16..207 -> three significant bits (32,40,48,56,64,80,...,128,160,192);
   below 16 unchanged. Rounding twice gives the same as rounding once.
2. Areas over areas (SAME). A blur area lying over another one of the SAME window (notification cards over the open
   shade) made the compositor finish the window so far, take a new picture of it and blur that. Now it blurs the same
   background as the area below. All that is lost is the lower area's own adjustment in the cards' background (shade:
   10 % contrast, no colour curve): 0.3 to 1.4 of 255 steps. Each area keeps its strength and colour curve.
3. Background picture (LIVE). The compositor draws the background into the screen buffer and copies it, full size, to have
   something to blur (4.2 ms of GPU time); the copy also saves drawing the background again while it does not change. While
   it moves, each copy was thrown away unused. Now: first new background = copy, as before; new again right after = moving:
   the blur reads the screen buffer directly (makeTemporaryImage, Samsung's own way out when a copy fails; blurs too weak
   for it still get their copy there), and only every 8th picture is a copy, to notice that the background stands still.
Blur stays live: a changed background is always blurred again.

Both must be changed in TWO places: where the areas are drawn (SkiaRenderEngine::drawLayersInternal) and where the
compositor lists, before drawing, which kept blurs are still needed; it throws all others away. With the drawing
alone changed (test images t38, t39), the changed blurs were thrown away and computed again in EVERY frame.
"""
import struct,sys
DRAW=0x40d89c                      # ldr w20,[x8]        x8 = area (0x90 bytes each), strength first; a call follows
LIST=0x5df02c                      # ldr w8,[sp,#0x68]   the strength as the list builder copied it
SAME=((0x40d904,0x41189c),(0x5def34,0x5defa0)) # b.ls "no earlier area of this window below" -> always (drawing, list)
PIC=0x40b508                       # cbz x27,0x40d66c    no kept picture of the background -> make a copy
KEEP=0x40b6ac                      # cbnz x8,0x40b700    a kept picture exists -> don't keep this one
DEAD=(0x4118a4,0x41194c)           # "finish the window so far, take a new picture": unreachable since SAME; the additions go here
CNT=0x92e320                       # new variable behind .bss: new backgrounds in a row
def live():
    c=DEAD[0]; pg=CNT&~0xfff; lo=(CNT&0xfff)>>2
    def adrp(pc,r): d=(pg>>12)-(pc>>12); return 0x90000000|(d&3)<<29|(d>>2&0x7ffff)<<5|r
    B=lambda t:lambda pc:0x14000000|((t-pc)>>2)&0x3ffffff
    C=lambda t,cond:lambda pc:0x54000000|(((t-pc)>>2)&0x7ffff)<<5|cond
    NZ=lambda t,r:lambda pc:0xB5000000|(((t-pc)>>2)&0x7ffff)<<5|r
    I=[lambda pc:adrp(pc,10), NZ(c+4*8,27),
       0xB9400149|lo<<10, 0x1100052B, 0xB900014B|lo<<10,   # ldr w9,[x10,cnt] / add w11,w9,#1 / str w11,[x10,cnt]
       0x7200093F, C(0x40d66c,0), B(0x40b518),              # tst w9,#7 / b.eq copy / b direct
       0xB900015F|lo<<10, B(0x40b50c),                      # kept picture: str wzr,[x10,cnt]
       NZ(0x40b700,8), lambda pc:adrp(pc,10), 0xB9400149|lo<<10, 0x51000529,  # KEEP: ldr w9 / sub w9,w9,#1
       0x7200093F, C(0x40b700,1), B(0x40b6b0)]              # tst w9,#7 / b.ne: read directly, must not be kept
    return struct.pack('<%dI'%len(I),*[x(c+4*i) if callable(x) else x for i,x in enumerate(I)]),c,c+4*10
def w(b,o): return struct.unpack_from('<I',b,o)[0]
def asm(load,r,store=None):        # w9-w11 are free at both places
    cmp=lambda v: 0x7100001F|v<<10|r<<5
    I=[load,cmp(276),(2,'out'),cmp(208),(2,'big'),cmp(16),(3,'out'),
       0x5AC01009|r<<5,            # clz  w9,r
       0x528003AA,                 # mov  w10,#29
       0x4B090149,                 # sub  w9,w10,w9        shift = bits below the top three
       0x5280002B,                 # mov  w11,#1
       0x1AC9216B,                 # lsl  w11,w11,w9
       0x0B4B0400|r<<5|r,          # add  r,r,w11,lsr #1
       0x1AC92400|r<<5|r,          # lsr  r,r,w9
       0x1AC92000|r<<5|r,          # lsl  r,r,w9
       0x14000002,                 # b    out
       0x52801F40|r]               # big: mov r,#250
    at={'big':16,'out':17}
    I=[0x54000000|(at[x[1]]-i)<<5|x[0] if isinstance(x,tuple) else x for i,x in enumerate(I)]
    I+=([store] if store else [])+[0xD65F03C0] # out: (str) ret
    return struct.pack('<%dI'%len(I),*I)
ADD=((DRAW,asm(0xB9400114,20,0xB9000114)),(LIST,asm(0xB9406BE8,8)))
def patch(b):
    b=bytearray(b)
    ph,n=struct.unpack_from('<Q',b,32)[0],struct.unpack_from('<H',b,56)[0]; seg=None
    for i in range(n):
        t,fl,off,va,_,fs,ms,al=struct.unpack_from('<IIQQQQQQ',b,ph+56*i)
        if t==1 and fl&1: seg=(ph+56*i,off,va,fs,ms,al)
    p,off,va,fs,ms,al=seg; assert off==va and fs==ms
    cave=(va+fs+15)&~15; code=b''.join(c for _,c in ADD); end=(va+fs+al-1)&~(al-1)
    assert cave+len(code)<=end and not any(b[va+fs:end]),'no free room at the end of the code'
    assert w(b,DRAW)==0xB9400114 and w(b,DRAW-8)==0x52800040 and w(b,DRAW+4)==0xF90053E8 and w(b,DRAW+8)>>26==0x25,'not the expected build (drawing)' # mov w0,#2 / str x8,[sp,#0xa0] / bl
    assert w(b,LIST)==0xB9406BE8 and w(b,LIST+4)==0xD101C3A1 and w(b,LIST+12)==0x4B1B0108,'not the expected build (list)' # sub x1,x29,#0x70 / sub w8,w8,w27
    assert w(b,SAME[0][0]-8)==0xEB28433F and w(b,SAME[1][0]-0x38)==0xEB0A033F,'not the expected build (areas)' # cmp x25,w8,uxtw / cmp x25,x10
    b[cave:cave+len(code)]=code; c=cave
    for s,x in ADD: struct.pack_into('<I',b,s,0x94000000|((c-s)>>2)&0x3ffffff); c+=len(x)
    for s,d in SAME: assert w(b,s)==0x54000000|((d-s)>>2)<<5|9; struct.pack_into('<I',b,s,0x14000000|(d-s)>>2)
    struct.pack_into('<QQ',b,p+32,c-va,c-va)
    assert w(b,PIC)==0xB4000000|((0x40d66c-PIC)>>2)<<5|27 and w(b,KEEP)==0xB5000000|((0x40b700-KEEP)>>2)<<5|8,'not the expected build (picture)'
    x,one,two=live(); assert len(x)<=DEAD[1]-DEAD[0] and w(b,DEAD[0])==0xF940CFE8 # ldr x8,[sp,#0x198]
    b[one:one+len(x)]=x; struct.pack_into('<I',b,PIC,0x14000000|(one-PIC)>>2); struct.pack_into('<I',b,KEEP,0x14000000|(two-KEEP)>>2)
    for i in range(n):              # four more bytes of zeroed memory for the counter
        q=ph+56*i; t,fl,_,v,_,f,m,_=struct.unpack_from('<IIQQQQQQ',b,q)
        if t==1 and fl&2 and v<=CNT<v+m+0x100: assert v+m<=CNT and v+m>>12==CNT>>12; struct.pack_into('<Q',b,q+40,CNT+4-v); break
    else: raise SystemExit('no .bss')
    return bytes(b),cave
def q(r):
    if r>=276 or r<16: return r
    if r>=208: return 250
    s=r.bit_length()-3; return (r+((1<<s)>>1))>>s<<s
def check(b):
    for s,x in ADD:
        o=w(b,s); assert o>>26==0x25,'not patched'; c=s+((o&0x3ffffff)<<2); assert b[c:c+len(x)]==x,'other addition'
    for s,d in SAME: assert w(b,s)==0x14000000|(d-s)>>2,'areas not patched'
    x,one,two=live(); assert b[one:one+len(x)]==x and w(b,PIC)==0x14000000|(one-PIC)>>2 and w(b,KEEP)==0x14000000|(two-KEEP)>>2,'picture not patched'
if __name__=='__main__':
    if sys.argv[1]=='--check': check(open(sys.argv[2],'rb').read()); sys.exit()
    o,c=patch(open(sys.argv[1],'rb').read()); open(sys.argv[2],'wb').write(o); print('patched, additions at %#x'%c)
