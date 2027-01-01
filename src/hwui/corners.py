# corners.py <libhwui.so> <out> <clang bin dir> | --check <libhwui.so>: puts corners.c into Samsung's libhwui (after strips.py). See corners.c.
import struct,sys,subprocess,tempfile,os
W=lambda b,a:struct.unpack_from('<I',b,a)[0]
CALL=0x79c470; BLR=0xd63f0100   # "blr x8" at the end of SkiaCanvas::drawPath
def segs(b):
    po,=struct.unpack_from('<Q',b,32); n,=struct.unpack_from('<H',b,56)
    return [(po+56*i,struct.unpack_from('<IIQQQQQQ',b,po+56*i)) for i in range(n)]
if sys.argv[1]=='--check':
    b=open(sys.argv[2],'rb').read(); w=W(b,CALL); t=CALL+((w&0x3ffffff)<<2); x=[s for _,s in segs(b) if s[0]==1 and s[1]&1][0]
    sys.exit(not(w>>26==0x25 and x[3]+0x770e18<=t<x[3]+x[5] and W(b,t) in (0xd503245f,0xd503233f)))
src,out,R=sys.argv[1:4]; b=bytearray(open(src,'rb').read()); H=os.path.dirname(os.path.abspath(__file__))
SYM=dict(rec_onDrawPath=0x8f8404,canvas_drawPath=0x5f0ec8,canvas_drawImage=0x4f11c4,canvas_translate=0x45d958,canvas_ctor=0x478b68,canvas_dtor=0x461454,bitmap_dtor=0x5febe8,
 bitmap_alloc=0x5a28a4,bitmap_erase=0x93844c,bitmap_immutable=0x4f2498,paint_ctor=0x6fb5f8,paint_dtor=0x4621e0,image_from=0x63f738)
for k,a in SYM.items(): assert W(b,a) in (0xd503245f,0xd503233f),k
assert W(b,CALL)==BLR and W(b,0x79c464)==0xf9407508 and W(b,0x79c46c)==0xaa1403e1   # ldr x8,[x8,#0xe8]; mov x1,x20
ld=[x for x in segs(b) if x[1][0]==1]; p,x=[s for s in ld if s[1][1]&1][0]; va,fs=x[3],x[5]; assert x[2]==va and fs==x[6]; C=(va+fs+63)&~63
q,d=ld[-1]; V=(d[3]+d[6]+31)&~31; assert d[1]&2 and d[6]>d[5]   # the variables go behind the last .bss, in its last page
with tempfile.TemporaryDirectory() as t:
    o,e,f=t+'/a.o',t+'/a.elf',t+'/a.bin'
    subprocess.check_call([R+'/clang','--target=aarch64-linux-android35','-O2','-ffreestanding','-fno-stack-protector','-fno-asynchronous-unwind-tables','-ffunction-sections','-mbranch-protection=standard','-mno-outline-atomics','-fno-jump-tables','-Wall','-Werror','-c',H+'/corners.c','-o',o])
    open(t+'/l.ld','w').write('SECTIONS{ . = %d; .t : { *(.text.entry) *(.text*) *(.rodata*) } /DISCARD/ : { *(.comment) *(.note*) *(.ARM*) *(.eh_frame*) } .got : { *(.got*) } .data : { *(.data*) *(.bss*) } ASSERT(SIZEOF(.got)+SIZEOF(.data)==0,"absolute addresses") }'%C)
    subprocess.check_call([R+'/ld.lld','-static','-T',t+'/l.ld','--defsym=cache=%d'%V]+['--defsym=%s=%d'%k for k in SYM.items()]+[o,'-o',e]); subprocess.check_call([R+'/llvm-objcopy','-O','binary',e,f]); c=open(f,'rb').read()
    if '-v' in sys.argv: print(subprocess.check_output([R+'/llvm-objdump','-d','--no-show-raw-insn',e]).decode())
S=16*56+8; assert V+S<=((d[3]+d[6]+4095)&~4095),'no room for the variables'
assert 300<len(c)<3000 and not any(b[va+fs:C+len(c)+64]); b[C:C+len(c)]=c
for _,s in segs(b): assert not (s[0]==1 and x[2]<s[2]<C+len(c))
struct.pack_into('<QQ',b,p+32,C+len(c)-va,C+len(c)-va); struct.pack_into('<Q',b,q+40,V+S-d[3])
struct.pack_into('<I',b,CALL,0x94000000|((C-CALL)>>2)&0x3ffffff)
open(out,'wb').write(b); print('corners at',hex(C),len(c),'bytes, variables at',hex(V))
