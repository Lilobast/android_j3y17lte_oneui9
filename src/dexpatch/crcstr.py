# crcstr.py <in.apk> <out.apk> <old text> <new text of the same length> [...]: changes text constants in every dex of an app and keeps
# CRC32 and adler32 of each dex, so the compiled code (odex/vdex) stays valid. The end of a long log message in the same dex is the filler for that.
import sys,struct,zlib,zipfile,functools,random
I,O,*E=sys.argv[1:]; E=[(a.encode(),b.encode()) for a,b in zip(E[::2],E[1::2])]; assert all(len(a)==len(b) for a,b in E)
j=bytearray(open(I,'rb').read()); Z=zipfile.ZipFile(I)
mul=lambda m,v: functools.reduce(lambda r,i: r^(m[i] if v>>i&1 else 0),range(32),0)
def zeros(c,k):
    mat=[0xEDB88320 if i==0 else 1<<(i-1) for i in range(32)]; k*=8
    while k:
        if k&1: c=mul(mat,c)
        mat=[mul(mat,x) for x in mat]; k>>=1
    return c
total=0
for zi in Z.infolist():
    if not (zi.filename.startswith('classes') and zi.filename.endswith('.dex')): continue
    raw=Z.read(zi)
    n,off=struct.unpack_from('<II',raw,0x38); pos=struct.unpack_from('<%dI'%n,raw,off); T=[]
    for p in pos:
        q=p
        while raw[q]&0x80: q+=1
        T.append((q+1,raw[q+1:raw.index(b'\0',q+1)]))
    todo=[(i,b) for i,(p,t) in enumerate(T) for a,b in E if t==a]
    if not todo: continue
    assert zi.compress_type==0 and struct.unpack_from('<I',raw,32)[0]==len(raw)
    d=bytearray(raw)
    for i,b in todo:
        assert T[i-1][1]<b<T[i+1][1],(T[i-1],b,T[i+1]); d[T[i][0]:T[i][0]+len(b)]=b
    # filler: message with spaces, plain letters, at least 90 long; its neighbours differ in the part that stays
    F=[i for i in range(1,n-1) if 90<=len(T[i][1])<=400 and T[i][1].count(b' ')>8 and all(32<=c<127 for c in T[i][1]) and not any(T[k][1][:30]==T[i][1][:30] for k in (i-1,i+1)) and b'%' not in T[i][1] and b'SELECT' not in T[i][1].upper() and b'{' not in T[i][1] and b'/' not in T[i][1]]
    F=[i for i in F if any(w in T[i][1].lower() for w in (b'fail',b'error',b'invalid',b'illegal',b'cannot',b'unexpected'))]; assert F,zi.filename
    f=max(F,key=lambda i:len(T[i][1])); p0=T[f][0]+len(T[f][1])-54; d[p0:p0+54]=b'P'*54; size=len(d)
    # adler and CRC with the filler in place
    d[8:12]=raw[8:12]; S=[p0+3*g for g in range(18)]
    ad=zlib.adler32(bytes(d[12:])); wa,=struct.unpack_from('<I',raw,8)
    d[8:12]=struct.pack('<I',ad); want=zlib.crc32(d)^zi.CRC
    base={b:zlib.crc32(bytes([1<<b]))^zlib.crc32(b'\0') for b in range(8)}; unit={p:[zeros(base[b],size-p-1) for b in range(8)] for s in S for p in (s,s+1,s+2)}
    def eff(p,x): return functools.reduce(lambda r,b:r^(unit[p][b] if x>>b&1 else 0),range(8),0)
    c=0x50; opts=[[(eff(s,c^(c+k))^eff(s+1,c^(c-2*k))^eff(s+2,c^(c+k)),k) for k in range(-20,21)] for s in S[:9]]
    def half(gs):
        r=[(0,())]
        for g in gs: r=[(x^y,ks+(k,)) for x,ks in r for y,k in opts[g]]
        return r
    L=dict(half((0,1,2))); hit=None
    for c1,k1 in half((3,4)):
        for c2,k2 in half((5,6)):
            if (c1^c2^want) in L: hit=L[c1^c2^want]+k1+k2; break
        if hit: break
    assert hit,'no solution'
    for s,k in zip(S,hit): d[s]+=k; d[s+1]-=2*k; d[s+2]+=k
    assert zlib.crc32(d)==zi.CRC and zlib.adler32(bytes(d[12:]))==struct.unpack_from('<I',d,8)[0]
    a=zi.header_offset+30+sum(struct.unpack_from('<HH',j,zi.header_offset+26)); assert j[a:a+size]==raw; j[a:a+size]=d; total+=len(todo)
    print(zi.filename,'texts',[b.decode() for _,b in todo],'filler in:',T[f][1][:60].decode(),'crc kept')
assert total; open(O,'wb').write(j); assert zipfile.ZipFile(O).testzip() is None; print('OK',total)
