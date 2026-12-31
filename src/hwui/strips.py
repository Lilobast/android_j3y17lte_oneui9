# strips.py <libhwui.so> <out> <clang bin dir>: puts strips.c into Samsung's libhwui (after vdonce.py). See strips.c.
import struct,sys,subprocess,tempfile,os
if sys.argv[1]=='--check':
    b=open(sys.argv[2],'rb').read(); T=0xb70a80
    sys.exit(not all(struct.unpack_from('<I',b,a)[0]==(0x94000000|((T-a)>>2)&0x3ffffff) for a in (0x46680c,0x4698f0,0x7bde78)) or b[T:T+4]!=b'\x5f\x24\x03\xd5')
src,out,R=sys.argv[1:4]; b=bytearray(open(src,'rb').read()); H=os.path.dirname(os.path.abspath(__file__))
SYM=dict(canvas_save=0x6fa690,canvas_restore=0x461a38,canvas_clipRect=0x472950,canvas_translate=0x45d958,canvas_scale=0x478604,draw_content=0x46cc98)
W=lambda a:struct.unpack_from('<I',b,a)[0]
def put(a,old,new): assert W(a)==old,(hex(a),hex(W(a))); struct.pack_into('<I',b,a,new)
BL=lambda a,t:0x94000000|((t-a)>>2)&0x3ffffff
assert W(0x6fa690)==0xd503245f and W(0x46cc98)==0xd503233f and W(0x8b7fc0)==0xd503245f
po,=struct.unpack_from('<Q',b,32); n,=struct.unpack_from('<H',b,56)
for i in range(n):
    p=po+56*i; ty,fl,off,va,_,fs,ms,_=struct.unpack_from('<IIQQQQQQ',b,p)
    if ty==1 and fl&1: break
assert off==va and fs==ms; C=(va+fs+63)&~63
with tempfile.TemporaryDirectory() as t:
    o,e,f=t+'/a.o',t+'/a.elf',t+'/a.bin'
    subprocess.check_call([R+'/clang','--target=aarch64-linux-android35','-O2','-ffreestanding','-fno-stack-protector','-fno-asynchronous-unwind-tables','-ffunction-sections','-mbranch-protection=standard','-mcpu=cortex-a53','-Wall','-Werror','-c',H+'/strips.c','-o',o])
    open(t+'/l.ld','w').write('SECTIONS{ . = %d; .t : { *(.text.entry) *(.text*) *(.rodata*) } /DISCARD/ : { *(.comment) *(.note*) *(.ARM*) *(.eh_frame*) } }'%C)
    subprocess.check_call([R+'/ld.lld','-static','-T',t+'/l.ld']+['--defsym=%s=%d'%k for k in SYM.items()]+[o,'-o',e]); subprocess.check_call([R+'/llvm-objcopy','-O','binary',e,f]); c=open(f,'rb').read()
    print(subprocess.check_output([R+'/llvm-objdump','-d','--no-show-raw-insn',e]).decode() if '-v' in sys.argv else '',end='')
assert 100<len(c)<2000 and not any(b[va+fs:C+len(c)+64]); b[C:C+len(c)]=c
for i in range(n):   # nothing else is mapped from that place in the file
    q=struct.unpack_from('<IIQQQQQQ',b,po+56*i); assert not (q[0]==1 and off<q[2]<C+len(c))
struct.pack_into('<QQ',b,p+32,C+len(c)-va,C+len(c)-va)
for a in (0x46680c,0x4698f0,0x7bde78): put(a,BL(a,0x46cc98),BL(a,C))
# stretch(node, x, y, maxX, maxY): adds the amounts up in the max fields; mStretchDirection stays 0
new=(0xd503245f,       # bti c
 0x910c4008,              # add x8, x0, #0x310
 0x2d401504,              # ldp s4, s5, [x8]
 0x1e202884,              # fadd s4, s4, s0
 0x1e2128a5,              # fadd s5, s5, s1
 0x2d001504,              # stp s4, s5, [x8]
 0xb9402009,              # ldr w9, [x0, #0x20]
 0x321f0129,              # orr w9, w9, #2
 0xb9002009,              # str w9, [x0, #0x20]
 0x52800020,              # mov w0, #1
 0xd65f03c0)              # ret
for k,w in enumerate(new): struct.pack_into('<I',b,0x8b7fc0+4*k,w)
# clearStretch: looks at the max fields
put(0x8b7f74,0xbd431800,0xbd431000); put(0x8b7f8c,0xbd431c01,0xbd431401)
open(out,'wb').write(b); print('strips at',hex(C),len(c),'bytes')
