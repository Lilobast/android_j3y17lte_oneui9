# halpreview.py <SamsungCamera.apk of the S24 FE> <out.apk>: the photo makers that draw the preview by hand (NV21, which stops the J3's GPU) leave it to the
# camera driver, as the others do. MakerBase sets mPreviewUpdateByHal = true; three subclasses overwrite it: those three writes become nops.
# The CRC32 of classes2.dex stays Samsung's, so its profile still fits. How: the SHA-1 in the dex header is checked by nobody; steps of (+d,-2d,+d) on
# three neighbouring bytes of it leave adler32 as it is, a meet-in-the-middle search brings the CRC32 back (as in s2-noknoxguard-crc.py).
import sys,struct,zlib,zipfile
src,dst=sys.argv[1:]; j=bytearray(open(src,'rb').read()); zi=zipfile.ZipFile(src).getinfo('classes2.dex'); assert zi.compress_type==0
h=zi.header_offset; a=h+30+sum(struct.unpack_from('<HH',j,h+26)); size=zi.file_size; old=zi.CRC; orig=bytes(j[a:a+size]); dex=bytearray(orig); assert zlib.crc32(dex)==old
u=lambda o:struct.unpack_from('<I',dex,o)[0]; assert dex[:4]==b'dex\n' and u(32)==size and zlib.adler32(dex[12:])==u(8)
def uleb(o):
    r=s=0
    while 1:
        b=dex[o]; o+=1; r|=(b&127)<<s; s+=7
        if b<128: return r,o
def text(i): o=u(u(60)+4*i); n,o=uleb(o); return bytes(dex[o:dex.index(0,o)]).decode('utf8','replace')
ty=lambda i:text(u(u(68)+4*i)); M='Lcom/samsung/android/camera/core2/maker/'
F=[i for i in range(u(80)) if text(u(u(84)+8*i+4))=='mPreviewUpdateByHal' and ty(struct.unpack_from('<H',dex,u(84)+8*i)[0]).startswith(M)]
want=struct.pack('<BBH',0x5b,0x01,0)[:2]; done=[]
# constructors of the three classes
for c in range(u(96)):
    o=u(100)+32*c; n=ty(u(o))
    if n not in (M+'AutoBeautyPhotoMaker;',M+'BeautyPhotoMaker;',M+'SingleBokehPhotoMaker;'): continue
    p=u(o+24); k=[0]*4
    for q in range(4): k[q],p=uleb(p)
    for q in range(2*(k[0]+k[1])): _,p=uleb(p)
    m=0
    for q in range(k[2]):
        d,p=uleb(p); m+=d; _,p=uleb(p); code,p=uleb(p)
        if text(u(u(92)+8*m+4))!='<init>': continue
        b=code+16; e=b+2*u(code+12); hits=[x for x in range(b,e-3,2) if dex[x:x+2]==want and struct.unpack_from('<H',dex,x+2)[0] in F]
        assert len(hits)==1,(n,hits); dex[hits[0]:hits[0]+4]=bytes(4); done.append(n[len(M):-1])
assert len(done)==3,done
# recording: VideoMakerBase refuses every recorder size that is not in Samsung's own list (a vendor tag our driver doesn't have, so the list is empty; phone, 2026-12-25).
# The two checks (first and second recorder surface) return at once; the driver itself refuses sizes it can't do.
vid=0
for c in range(u(96)):
    o=u(100)+32*c
    if ty(u(o))!=M+'VideoMakerBase;': continue
    p=u(o+24); k=[0]*4
    for q in range(4): k[q],p=uleb(p)
    for q in range(2*(k[0]+k[1])): _,p=uleb(p)
    m=0
    for q in range(k[2]):
        d,p=uleb(p); m+=d; _,p=uleb(p); code,p=uleb(p)
        if text(u(u(92)+8*m+4)).startswith('lambda$checkAvailableDeviceConfiguration$'): assert dex[code+16]==0x71; dex[code+16:code+22]=b'\x0e'+bytes(5); vid+=1 # the whole first instruction: return-void, nop, nop (leftover halves make ART reject the class)
assert vid==2,vid
# photos: "single processing" hands the uncompressed picture to Samsung's immediate processor, which the app only creates when the camera has the feature
# "dynamic shot info" (ours has not). The front camera asked for it (selfie correction): the picture was dropped, 10 s later "Camera failed" (phone, 2026-12-25).
# Answer always false: the driver's JPEG is used, as for the rear camera. const/4 p0,0; return p0; nop
one=0
for c in range(u(96)):
    o=u(100)+32*c
    if ty(u(o))!=M+'ProcessingPhotoMakerBase;': continue
    p=u(o+24); k=[0]*4
    for q in range(4): k[q],p=uleb(p)
    for q in range(2*(k[0]+k[1])): _,p=uleb(p)
    for part in (k[2],k[3]):
        m=0
        for q in range(part):
            d,p=uleb(p); m+=d; _,p=uleb(p); code,p=uleb(p)
            if text(u(u(92)+8*m+4))!='isSingleProcessingPictureCondition': continue
            regs,ins=struct.unpack_from('<HH',dex,code); assert regs==ins==4 and dex[code+16]==0x71; dex[code+16:code+22]=bytes([0x12,0,0x0f,0,0,0]); one+=1
assert one==1,one
dex[12:32]=bytes([128]*20); struct.pack_into('<I',dex,8,zlib.adler32(dex[12:])); after=size-30
def zeros(vals,k):                                            # CRC states after k more zero bytes (GF(2) matrix power)
    mat=[(0xEDB88320 if i==0 else 1<<(i-1)) for i in range(32)]; k*=8
    def mul(m,v):
        r=0; i=0
        while v:
            if v&1: r^=m[i]
            v>>=1; i+=1
        return r
    while k:
        if k&1: vals=[mul(mat,c) for c in vals]
        mat=[mul(mat,x) for x in mat]; k>>=1
    return vals
lin=lambda b:zlib.crc32(b)^zlib.crc32(bytes(len(b)))          # CRC change caused by xor pattern b at the end of a block
fl=zeros([lin(bytes([1<<b])+bytes(17-p)) for p in range(18) for b in range(8)],after); unit=[fl[8*p:8*p+8] for p in range(18)]
def eff(p,x):
    r=0
    for b in range(8):
        if x>>b&1: r^=unit[p][b]
    return r
opts=[[(eff(3*g,128^(128+d))^eff(3*g+1,128^(128-2*d))^eff(3*g+2,128^(128+d)),d) for d in range(-60,61)] for g in range(6)]
def half(gs):
    r=[(0,())]
    for g in gs: r=[(c^x,ds+(d,)) for c,ds in r for x,d in opts[g]]
    return r
need=zlib.crc32(dex)^old; L=dict(half((0,1,2))); hit=next(((L[c^need],ds) for c,ds in half((3,4,5)) if c^need in L),None); assert hit,'no solution'
for g,d in enumerate(hit[0]+hit[1]): dex[12+3*g]+=d; dex[13+3*g]-=2*d; dex[14+3*g]+=d
assert zlib.crc32(dex)==old and zlib.adler32(dex[12:])==u(8)
j[a:a+size]=dex; open(dst,'wb').write(j); z=zipfile.ZipFile(dst); assert z.testzip() is None and z.getinfo('classes2.dex').CRC==old
print('recorder size checks skipped:',vid,'- direct preview in',', '.join(done),'- crc %08x kept, %d bytes differ'%(old,sum(x!=y for x,y in zip(orig,dex))))
