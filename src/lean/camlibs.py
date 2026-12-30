# camlibs.py <root/system> [delete]: *.camera.samsung.so libraries that nothing can load: not named in an app, framework jar, other library or program, directly or through one that is
import os,re,sys,glob,zipfile
R=sys.argv[1]; kill=len(sys.argv)>2
L={os.path.basename(p)[:-len('.camera.samsung.so')]:p for p in glob.glob(R+'/lib64/*.camera.samsung.so')}
K=b'.camera.samsung'; ok=re.compile(rb'[A-Za-z0-9_.+-]*\Z')
def names(b):   # the word before each ".camera.samsung"; a length byte or other text may be glued to its front, so every library name it ends with counts
    r=set(); i=b.find(K); seen=set()
    while i>=0:
        w=ok.search(b[max(0,i-60):i]).group().decode()
        if w not in seen:
            seen.add(w)
            for c in L:
                if w.endswith(c) or w.endswith(c[3:]): r.add(c)
        i=b.find(K,i+1)
    return r
seed={}
def add(b,src):
    for n in names(b): seed.setdefault(n,src)
for d,_,fs in os.walk(R):
    for f in fs:
        p=os.path.join(d,f)
        if f.startswith(("public.libraries","irremovable_list")) or os.path.islink(p) or f.endswith('.camera.samsung.so'): continue
        if f.endswith(('.apk','.jar')):
            z=zipfile.ZipFile(p)
            for i in z.infolist():
                if i.filename.endswith(('.dex','.so')): add(z.read(i),f)
        elif f.endswith(('.so','.xml','.json','.txt','.conf','.rc')) or '/bin/' in p: add(open(p,'rb').read(),f)
use=set(seed); todo=list(use)
while todo:
    n=todo.pop()
    for m in names(open(L[n],'rb').read()):
        if m not in use: use.add(m); todo.append(m)
gone=sorted(set(L)-use,key=lambda n:-os.path.getsize(L[n])); mb=sum(os.path.getsize(L[n]) for n in gone)/1048576
print(f'camera libraries: {len(L)}, needed {len(use)}, not reachable {len(gone)} = {mb:.0f} MB:',' '.join(gone))
if kill:
    for n in gone: os.remove(L[n])
