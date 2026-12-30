# apkput.py <in.apk> <entry> <new file> <out.apk>: replace one stored entry. Everything behind it moves by a multiple of 16384 bytes, so
# every alignment stays. The signing block is kept (invalid as before; system apps are not checked against it).
import sys,struct,zipfile,zlib
src,name,nf,dst=sys.argv[1:]; b=open(src,'rb').read(); d=open(nf,'rb').read(); z=zipfile.ZipFile(src); i=z.getinfo(name); assert i.compress_type==0
h=i.header_offset; a=h+30+sum(struct.unpack_from('<HH',b,h+26)); e=a+i.file_size; crc=zlib.crc32(d); cd=z.start_dir
dd=b[e:e+4]==b'PK\x07\x08'; k=max(0,-(-(len(d)-i.file_size)//16384)); g=k*16384; hd=bytearray(b[h:a])
struct.pack_into('<III',hd,14,crc,len(d),len(d)); flags=struct.unpack_from('<H',hd,6)[0]; struct.pack_into('<H',hd,6,flags&~8)   # sizes in the header, no data descriptor
tail=b[e:cd]                                                          # (an old data descriptor stays as unused bytes)
out=bytearray(b[:h]+hd+d+b'\0'*(i.file_size+g-len(d))+tail); ncd=len(out); assert ncd==cd+g
p=cd; c=bytearray(); n=0
while b[p:p+4]==b'PK\1\2':
    l,x,m=struct.unpack_from('<3H',b,p+28); r=bytearray(b[p:p+46+l+x+m]); o=struct.unpack_from('<I',r,42)[0]
    if o==h: assert r[46:46+l]==name.encode(); struct.pack_into('<III',r,16,crc,len(d),len(d)); f=struct.unpack_from('<H',r,8)[0]; struct.pack_into('<H',r,8,f&~8)
    elif o>h: struct.pack_into('<I',r,42,o+g)
    c+=r; p+=46+l+x+m; n+=1
eo=bytearray(b[p:]); assert eo[:4]==b'PK\5\6' and struct.unpack_from('<I',eo,16)[0]==cd; struct.pack_into('<I',eo,16,ncd); out+=c+eo; open(dst,'wb').write(out)
y=zipfile.ZipFile(dst); assert y.testzip() is None and y.namelist()==z.namelist()
diff=[q for q in z.namelist() if z.read(q)!=y.read(q)]; assert diff==[name],diff
off=lambda B,I: I.header_offset+30+sum(struct.unpack_from('<HH',B,I.header_offset+26)); assert all(off(b,z.getinfo(q))%16384==off(out,y.getinfo(q))%16384 for q in z.namelist())
print('ok',n,'entries, moved',g)
