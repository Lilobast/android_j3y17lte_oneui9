# arscbool.py <in.arsc> <out.arsc> <resource id hex>=<0|1> ...: changes boolean resources in place (all configurations)
import sys,struct
b=bytearray(open(sys.argv[1],'rb').read()); W={int(a.split('=')[0],16):int(a.split('=')[1]) for a in sys.argv[3:]}; done={k:0 for k in W}
def u16(o): return struct.unpack_from('<H',b,o)[0]
def u32(o): return struct.unpack_from('<I',b,o)[0]
def walk(o,end,pkg):
    while o<end:
        t,h,s=u16(o),u16(o+2),u32(o+4)
        if t==0x200: walk(o+h,o+s,u32(o+8))
        elif t==0x201:
            tid,fl,n,st=b[o+8],b[o+9],u32(o+12),o+u32(o+16)
            for i in range(n):
                if fl&1: e=u32(o+h+4*i); idx,off=e&0xffff,(e>>16)*4
                elif fl&2: idx,off=i,u16(o+h+2*i)*4; off=0xffffffff if off==0xffff*4 else off
                else: idx,off=i,u32(o+h+4*i)
                r=pkg<<24|tid<<16|idx
                if off==0xffffffff or r not in W: continue
                p=st+off; f=u16(p+2)
                if f&8: assert f>>8==0x12; vo=p+4          # compact entry
                else: assert not f&1; vo=p+u16(p)+4; assert b[vo-1]==0x12
                struct.pack_into('<I',b,vo,0xffffffff if W[r] else 0); done[r]+=1
        o+=s
walk(u16(2),len(b),0); assert all(done.values()),done; open(sys.argv[2],'wb').write(b); print('changed',{hex(k):v for k,v in done.items()})
