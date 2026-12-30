# mklist.py <image root> <MB> <out> <hotA.txt> [<hotB.txt>] [--traces trace-text...]: chooses the code pages o9pin keeps in memory.
# hotA.txt: pages the shade, app drawer, recents and volume panel really used in the emulator (o9hot). Traces: file faults of the phone's drawing threads,
# hotB.txt: the same for app starts; framework.jar and services.jar only with pages used in both.
# for the graphics driver (the emulator draws with another one). Order = value: libraries of the drawing path first, then by number of processes using the page.
import sys,re,os,collections
a=sys.argv[1:]; root,mb,out,hot=a[:4]; tr=a[a.index('--traces')+1:] if '--traces' in a else []
rk=[(r'/lib64/(libhwui|libgallium_dri|libEGL|libGLESv2|libgui|libui|libvulkan|libft2|libharfbuzz_ng|libminikin|libinput|libandroid_runtime|libbinder|libutils|libcutils|libsync|libnativewindow|libhidlbase)\.so$',0),
    (r'/(libc|libm|libc\+\+|libart|libartbase|libart-runtime)\.so$|/bin/surfaceflinger$|/bin/hw/.*(composer|hwc)',1),
    (r'/boot(-[^/]*)?\.oat$',1),(r'/(SystemUI|TouchWizHome_2017)\.odex$',2),(r'/services\.odex$',3),(r'/framework/framework\.jar$',2.5)]
skip=re.compile(r'^/(data|apex)/|\.(art|vdex|ttf|otf|apk)$|swiftshader|pastel|angle',re.I)   # /apex files are shared copies with other paths
def real(p):
    q='/system'+p if p.startswith('/vendor/') else p
    return root+(q[7:] if q.startswith('/system/') and not os.path.exists(root+q) else q)
def read(hot):
    H={}
    for l in open(hot,errors='replace'):
        f=l.split()
        if len(f)<4 or f[0]!='HOT' or skip.search(f[1]): continue
        d=H.setdefault(f[1],{})
        for x in f[3:]:
            m=re.fullmatch(r'(\d+)\+(\d+):(\d+)',x)
            if m: d.update((i,int(m[3])) for i in range(int(m[1]),int(m[1])+int(m[2])))
    return H
H=read(hot) if hot!='-' else {}
if len(a)>4 and not a[4].startswith('--'):
    B=read(a[4])
    for p,d in H.items():
        both=[i for i in d if i in B.get(p,{})]; print(f'{p}: shade etc. {len(d)*4/1024:.1f} MB, also at app starts {len(both)*4/1024:.1f} MB') if len(d)>100 else None
        if p.endswith('.jar'): H[p]={i:d[i] for i in both}
    H={p:d for p,d in H.items() if d}
rx=re.compile(r'B\|\d+\|\d+ , (/\S+) , (\d+) , (\d+)')   # without hotA (-): every ranked file from the traces, value = number of traces
only=re.compile('gallium' if hot!='-' else '.'); seen=collections.defaultdict(set)
for t in tr:
    for l in open(t,errors='replace'):
        m=rx.search(l)
        if m and only.search(m[1]) and not skip.search(m[1]): [seen[m[1]].add((i,t)) for i in range(int(m[2]),int(m[2])+int(m[3]))]
for p,x in seen.items():
    d=H.setdefault(p,{})
    for i,t in x: d[i]=d.get(i,0)+1
L=[]
for p,d in H.items():
    r=next((v for x,v in rk if re.search(x,p)),None)
    if r is None: continue
    if hot=='-' and r>=2: d={i:c for i,c in d.items() if c>=3}
    if not d: continue
    f=real(p)
    if not os.path.isfile(f): print('not in the image:',p); continue
    s=os.path.getsize(f); n=(s+4095)//4096; d={i:c for i,c in d.items() if i<n}
    pg=sorted(d); g=[]
    for i in pg:                                     # bridge holes of up to 2 pages: one lock, one read
        if g and i-g[-1][1]<=3: g[-1][1]=i
        else: g.append([i,i])
    L.append((r,-max(d.values()),p,s,g,sum(b-a+1 for a,b in g)))
L.sort(); lim=int(float(mb)*256); tot=0; o=open(out,'w',newline='\n'); o.write('# made by src/pin/mklist.py: <file> <size> <page>+<count> ...\n')
for r,c,p,s,g,k in L:
    use=min(k,lim-tot); print(f'{r} {k*4/1024:6.1f} MB {"" if use==k else "cut to %.1f"%(use*4/1024)} {p}')
    if use<=0: continue
    o.write(f'{p} {s} '+' '.join(f'{x}+{y-x+1}' for x,y in g)+'\n'); tot+=use
print(f'{tot*4/1024:.1f} MB locked')
