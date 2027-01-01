# canvasblur.py <framework.jar in> <out>: blurred areas inside an app window (floating buttons, tab bars: View blur mode "canvas") are captured and blurred
# at a smaller size. Samsung draws the whole window again for each of them and recolours it at full size (4-9 ms of the J3's graphics chip per area and frame).
# The framework has this scale built in (View.mScaleDownCanvasBlurRatio, Samsung's own table: 0.5 for radius 30-100, 0.2 above; the buttons use 300) but only for apps that ask for it.
# The blur stays live and as strong: radius * scale. Changes two methods in place (neither is precompiled in boot-framework.oat), keeps the CRC32
# of the dex, so all compiled code stays valid. The end of a long log message is the filler for that (same way as crcstr.py).
import sys,struct,zlib,zipfile,functools
I,O=sys.argv[1:]; j=bytearray(open(I,'rb').read()); Z=zipfile.ZipFile(I)
mul=lambda m,v: functools.reduce(lambda r,i: r^(m[i] if v>>i&1 else 0),range(32),0)
def zeros(c,k):
    mat=[0xEDB88320 if i==0 else 1<<(i-1) for i in range(32)]; k*=8
    while k:
        if k&1: c=mul(mat,c)
        mat=[mul(mat,x) for x in mat]; k>>=1
    return c
def uleb(d,p):
    r=s=0
    while 1:
        b=d[p]; p+=1; r|=(b&127)<<s; s+=7
        if b<128: return r,p
class Dex:
    def __init__(s,d):
        s.d=d; s.h=struct.unpack_from('<20I',d,32); g=lambda i:(struct.unpack_from('<I',d,i)[0],struct.unpack_from('<I',d,i+4)[0])
        s.sn,s.so=g(0x38); s.tn,s.to=g(0x40); s.fn,s.fo=g(0x50); s.mn,s.mo=g(0x58); s.cn,s.co=g(0x60)
    def st(s,i):
        p,=struct.unpack_from('<I',s.d,s.so+4*i); _,p=uleb(s.d,p); return bytes(s.d[p:s.d.index(b'\0',p)])
    def ty(s,i): return s.st(struct.unpack_from('<I',s.d,s.to+4*i)[0])
    def field(s,c,n):
        for i in range(s.fn):
            a,t,q=struct.unpack_from('<HHI',s.d,s.fo+8*i)
            if s.ty(a)==c and s.st(q)==n: return i
    def code(s,c,n):
        for i in range(s.cn):
            e=struct.unpack_from('<8I',s.d,s.co+32*i)
            if s.ty(e[0])!=c: continue
            p=e[6]; k=[]
            for _ in range(4): v,p=uleb(s.d,p); k.append(v)
            for _ in range(k[0]+k[1]): _,p=uleb(s.d,p); _,p=uleb(s.d,p)
            r=[]
            for cnt in k[2:]:
                m=0
                for _ in range(cnt):
                    v,p=uleb(s.d,p); m+=v; _,p=uleb(s.d,p); off,p=uleb(s.d,p)
                    if s.st(struct.unpack_from('<I',s.d,s.mo+8*m+4)[0])==n: r.append(off)
            assert len(r)==1,(n,r); return r[0]
V=b'Landroid/view/View;'; done=0
for zi in Z.infolist():
    if not (zi.filename.startswith('classes') and zi.filename.endswith('.dex')): continue
    raw=Z.read(zi)
    if b'\x14invalidateCanvasBlur\0' not in raw and b'invalidateCanvasBlur\0' not in raw: continue
    d=bytearray(raw); D=Dex(d); ratio=D.field(V,b'mScaleDownCanvasBlurRatio'); sd=D.field(V,b'mScaleDownCanvasBlurEnabled'); ex=D.field(V,b'mExpandedCanvasBlurEnabled'); rad=D.field(V,b'mBlurRadius'); assert None not in (ratio,sd,ex,rad)
    # 1. semSetBlurInfo: scale 0.5 (radius up to 100) or 0.25 instead of 1.0, for every canvas blur
    o=D.code(V,b'semSetBlurInfo'); n,=struct.unpack_from('<I',d,o+12); c=o+16; u=lambda k: struct.unpack_from('<H',d,c+2*k)[0]
    k=[k for k in range(n-20) if u(k)&255==0x55 and u(k+1)==ex and u(k+2)&255==0x39 and u(k+4)&255==0x55 and u(k+5)==sd and u(k+6)&255==0x38]; assert len(k)==1,k; k=k[0]
    t=k+2+u(k+3); assert t==k+6+u(k+7) and u(t)&255==0x19 and u(t+1)==0x3ff0 and u(t+2)&255==0x5a and u(t+3)==ratio,(k,t)
    g=t+4; q=u(g)>>8&15; w=u(g)>>12   # after the block: iget-object p1,p0,mBlurInfo; invoke-virtual {p1},getBlurRadius; move-result p1
    assert u(g)&255==0x54 and u(g+2)==0x106e and u(g+4)==q and u(g+5)==q<<8|0x0a and u(t+2)==w<<12|0x5a and u(t)==0x0019,[hex(u(g+i)) for i in range(6)]
    new=[u(g+i) for i in range(6)]+[0x0019,0x3fe0, 0x0213,100, 0x0037|q<<8|2<<12,4, 0x0019,0x3fd0, 0x005a|w<<12,ratio]   # scale=0.5; if (radius>100) scale=0.25
    new+=[0]*(g-k-len(new)); assert len(new)==g-k; struct.pack_into('<%dH'%len(new),d,c+2*k,*new)
    # 2. invalidateCanvasBlur: setBlurRadius(radius*scale). Room: the test of a flag that is always on in this system (its other branch is the filter of old versions)
    o=D.code(V,b'invalidateCanvasBlur'); n,=struct.unpack_from('<I',d,o+12); regs,=struct.unpack_from('<H',d,o); assert regs==6; c=o+16
    k=[k for k in range(n-24) if u(k)==0x0063 and u(k+2)==0x0038 and u(k+17)==0x5152 and u(k+18)==rad and u(k+19)==0x1182 and u(k+20)==0x206e]; assert len(k)==1,k; k=k[0]
    b=bytes(d[c+2*(k+4):c+2*(k+20)]); d[c+2*k:c+2*(k+16)]=b; struct.pack_into('<4H',d,c+2*(k+16),0x5253,ratio,0x228c,0x21c8)   # iget-wide v2,p0,ratio; double-to-float v2,v2; mul-float/2addr v1,v2
    # filler
    pos=struct.unpack_from('<%dI'%D.sn,d,D.so); T=[]
    for p in pos: _,q=uleb(d,p); T.append((q,bytes(d[q:d.index(b'\0',q)])))
    F=[i for i in range(1,D.sn-1) if 90<=len(T[i][1])<=400 and T[i][1].count(b' ')>8 and all(32<=x<127 for x in T[i][1]) and not any(T[q][1][:30]==T[i][1][:30] for q in (i-1,i+1)) and b'%' not in T[i][1] and any(w in T[i][1].lower() for w in (b'fail',b'error',b'invalid',b'illegal',b'cannot',b'unexpected'))]; assert F
    f=max(F,key=lambda i:len(T[i][1])); p0=T[f][0]+len(T[f][1])-54; d[p0:p0+54]=b'P'*54; size=len(d); S=[p0+3*g for g in range(18)]
    base={b:zlib.crc32(bytes([1<<b]))^zlib.crc32(b'\0') for b in range(8)}; unit={p:[zeros(base[b],size-p-1) for b in range(8)] for s in S for p in (s,s+1,s+2)}
    d[8:12]=struct.pack('<I',zlib.adler32(bytes(d[12:])))   # the steps below leave adler32 alone
    want=zlib.crc32(d)^zi.CRC
    def eff(p,v): return functools.reduce(lambda r,b:r^(unit[p][b] if v>>b&1 else 0),range(8),0)
    cc=0x50; opts=[[(eff(s,cc^(cc+g))^eff(s+1,cc^(cc-2*g))^eff(s+2,cc^(cc+g)),g) for g in range(-20,21)] for s in S[:9]]
    def half(gs):
        r=[(0,())]
        for g in gs: r=[(a^y,ks+(v,)) for a,ks in r for y,v in opts[g]]
        return r
    L=dict(half((0,1,2))); hit=None
    for c1,k1 in half((3,4)):
        for c2,k2 in half((5,6)):
            if (c1^c2^want) in L: hit=L[c1^c2^want]+k1+k2; break
        if hit: break
    assert hit,'crc: no solution'
    for s,v in zip(S,hit): d[s]+=v; d[s+1]-=2*v; d[s+2]+=v
    assert zlib.crc32(d)==zi.CRC and zlib.adler32(bytes(d[12:]))==struct.unpack_from('<I',d,8)[0] and len(d)==len(raw)
    assert zi.compress_type==0; a=zi.header_offset+30+sum(struct.unpack_from('<HH',j,zi.header_offset+26)); assert j[a:a+size]==raw; j[a:a+size]=d; done+=1
    print(zi.filename,'canvas blur at 1/2 or 1/4 size; filler in:',T[f][1][:60].decode(),'; crc kept;',sum(x!=y for x,y in zip(raw,d)),'bytes differ')
assert done==1; open(O,'wb').write(j); assert zipfile.ZipFile(O).testzip() is None; print('OK')
