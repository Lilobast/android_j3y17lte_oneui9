# which AIDL radio versions are compiled into One UI 9's telephony/framework code (by the hash of each frozen version)
import os,glob
L=os.path.expanduser('~/los24/hardware/interfaces/radio/aidl/aidl_api/'); D=os.path.expanduser('~/oneui9/agents/ril/dex/')
blob={f:open(f,'rb').read() for f in glob.glob(D+'*/*.dex')}
for p in sorted(os.listdir(L)):
    for v in sorted(x for x in os.listdir(L+p) if x.isdigit()):
        h=open(L+p+'/'+v+'/.hash').read().split()[0].encode()
        w=[f.replace(D,'') for f,b in blob.items() if h in b]
        if w: print(p,'v'+v,w)
import re
n=set()
for f,b in blob.items(): n|=set(re.findall(rb'vendor[./]samsung[./]hardware[./]radio[A-Za-z0-9_./$@]*',b))
print(len(n)); print(b'\n'.join(sorted(x for x in n if b'$' not in x and (b'ISeh' in x or b'.I' in x)))[:3500].decode())
