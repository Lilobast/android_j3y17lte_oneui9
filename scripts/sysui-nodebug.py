# sysui-nodebug.py <SystemUI.apk> <output.apk>: two debug helpers of One UI's System UI do nothing any more. They collected a call stack and the
# time each time a quick settings view faded or the panel changed state (4-5 % of the main thread while the shade opens), only for bug reports.
#  - QSAnimView.nowWithDebugCallers(int) returns ""      - QuickPanelLoggerHelper$PanelStateLogger.log(...) returns at once
# Same file size and layout: the instructions are replaced in place, then the dex checksums and the zip CRCs. Refuses anything unexpected.
import sys,struct,zlib,hashlib,zipfile
src,dst=sys.argv[1:]; b=bytearray(open(src,'rb').read())
def uleb(d,p):
    r=s=0
    while 1:
        x=d[p];p+=1;r|=(x&127)<<s;s+=7
        if x<128: return r,p
def patch(d,cls,name,mk):
    so,to,po,_,mo,co,cn=[struct.unpack_from('<I',d,o)[0] for o in (0x3c,0x44,0x4c,0x54,0x5c,0x64,0x60)]
    def st(i):
        p=struct.unpack_from('<I',d,so+4*i)[0]; _,p=uleb(d,p); return bytes(d[p:d.index(0,p)]).decode('utf-8','replace')
    ty=lambda i: st(struct.unpack_from('<I',d,to+4*i)[0]); hit=[]
    for c in range(cn):
        f=struct.unpack_from('<8I',d,co+32*c)
        if not f[6] or ty(f[0])!=cls: continue
        p=f[6]; n=[]
        for _ in range(4): v,p=uleb(d,p); n.append(v)
        for _ in range(n[0]+n[1]): _,p=uleb(d,p); _,p=uleb(d,p)
        for k in n[2:]:
            m=0
            for _ in range(k):
                x,p=uleb(d,p); m+=x; _,p=uleb(d,p); code,p=uleb(d,p)
                if st(struct.unpack_from('<I',d,mo+8*m+4)[0])==name: hit.append(code)
    assert len(hit)==1,(cls,name,hit); c=hit[0]; regs,ins,outs,tries,dbg,n=struct.unpack_from('<4H2I',d,c); assert tries==0
    new=mk(d,st,regs,ins); assert len(new)<=2*n; d[c+16:c+16+2*n]=new+b'\0'*(2*n-len(new))
    print(name,'code',hex(c),'units',n,'regs',regs)
def empty(d,st,regs,ins):
    n=struct.unpack_from('<I',d,0x38)[0]; e=[i for i in range(min(n,200)) if st(i)=='']; assert len(e)==1 and regs>ins
    return struct.pack('<BBHBB',0x1a,0,e[0],0x11,0)                       # const-string v0,"" ; return-object v0
ret=lambda *a: b'\x0e\0'                                                  # return-void
todo={'classes3.dex':('Lcom/android/systemui/qs/animator/QSAnimView;','nowWithDebugCallers',empty),
      'classes2.dex':('Lcom/android/systemui/log/QuickPanelLoggerHelper$PanelStateLogger;','log',ret)}
z=zipfile.ZipFile(src)
for f,(cls,name,mk) in todo.items():
    i=z.getinfo(f); assert i.compress_type==0
    h=i.header_offset; a=h+30+sum(struct.unpack_from('<HH',b,h+26)); d=bytearray(b[a:a+i.file_size]); assert d[:4]==b'dex\n' and d==z.read(f)
    assert hashlib.sha1(d[32:]).digest()==d[12:32] and struct.unpack_from('<I',d,8)[0]==zlib.adler32(d[12:])
    patch(d,cls,name,mk); d[12:32]=hashlib.sha1(d[32:]).digest(); struct.pack_into('<I',d,8,zlib.adler32(d[12:])); b[a:a+i.file_size]=d
    old=struct.pack('<I',i.CRC); new=struct.pack('<I',zlib.crc32(d))
    if not i.flag_bits&8: assert b[h+14:h+18]==old; b[h+14:h+18]=new
    else: assert b[h+14:h+18] in (old,b'\0'*4); b[h+14:h+18]=new if b[h+14:h+18]==old else b'\0'*4; e=a+i.file_size; q=e+4 if b[e:e+4]==b'PK\x07\x08' else e; assert b[q:q+4]==old; b[q:q+4]=new
    p=z.start_dir
    while b[p:p+4]==b'PK\1\2':
        n,x,k=struct.unpack_from('<3H',b,p+28)
        if b[p+46:p+46+n]==f.encode(): assert b[p+16:p+20]==old; b[p+16:p+20]=new; break
        p+=46+n+x+k
    else: sys.exit('no central entry')
open(dst,'wb').write(b); z2=zipfile.ZipFile(dst); assert z2.testzip() is None; assert len(b)==z.fp.seek(0,2)
c=[n for n in z.namelist() if z.read(n)!=z2.read(n)]; assert sorted(c)==sorted(todo),c; print('ok',c)
