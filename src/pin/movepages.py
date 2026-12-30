# movepages.py <old file> <new file> <list> <path in list>: the same code pages after a rebuild of one library (code only moved a bit); prints the new line
import sys,collections
o,n=(open(p,'rb').read() for p in sys.argv[1:3]); l=[x for x in open(sys.argv[3]) if x.startswith(sys.argv[4]+' ')][0].split()
new=set(); want=miss=0; S={}; W=[]; D={}
for i in range(0,len(n)-16,4):
    w=n[i:i+16]; D[w]=-1 if w in D else i
for r in l[2:]:
    a,c=map(int,r.split('+'))
    for p in range(a,a+c):
        want+=1; v=collections.Counter()
        for k in range(0,4096,64):
            w=o[p*4096+k:p*4096+k+16]
            if len(set(w))<6: continue
            i=D.get(w,-1)
            if i>=0: v[i-p*4096-k]+=1
        W.append(p)
        if v: S[p]=v.most_common(1)[0][0]
        else: miss+=1
for p in W:                          # a page without a match (addresses only) moves with its nearest neighbour
    b=p*4096+S[p if p in S else min(S,key=lambda q:abs(q-p))]; new.add(b//4096)
    if b%4096>1024: new.add(b//4096+1)
P=sorted(x for x in new if 0<=x<(len(n)+4095)//4096); out=[]; i=0
while i<len(P):
    j=i
    while j+1<len(P) and P[j+1]-P[j]<=1: j+=1
    out.append(f'{P[i]}+{j-i+1}'); i=j+1
print(l[0],len(n),*out); print(want,'pages before,',len(P),'now,',miss,'moved with a neighbour',file=sys.stderr)
