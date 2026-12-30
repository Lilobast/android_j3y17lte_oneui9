# movenear.py <list> <out> <path in list>=<old file>=<new file> ...: like movepages.py for big files, looks only within 1 MB of the old place; all lines of these paths
import sys,collections
L,O,*A=sys.argv[1:]; F={}
for a in A: p,o,n=a.split('='); F[p]=(open(o,'rb').read(),open(n,'rb').read())
res=[]
for x in open(L):
    l=x.split()
    if not l or l[0] not in F: res.append(x.rstrip('\n')); continue
    o,n=F[l[0]]; assert int(l[1])==len(o),(l[0],l[1],len(o)); S={}; W=[]; new=set()
    for r in l[2:]:
        a,c=map(int,r.split('+'))
        for p in range(a,a+c):
            W.append(p); v=collections.Counter()
            for k in range(0,4096,160):
                w=o[p*4096+k:p*4096+k+24]
                if len(set(w))<8: continue
                b=p*4096+k; lo=max(0,b-(1<<20)); i=n.find(w,lo,b+(1<<20))
                if i>=0 and n.find(w,i+1,b+(1<<20))<0: v[i-b]+=1
            if v: S[p]=v.most_common(1)[0][0]
    for p in W:
        b=p*4096+(S[p if p in S else min(S,key=lambda q:abs(q-p))] if S else 0); new.add(b//4096)
        if b%4096>1024: new.add(b//4096+1)
    P=sorted(q for q in new if 0<=q<(len(n)+4095)//4096); out=[]; i=0
    while i<len(P):
        j=i
        while j+1<len(P) and P[j+1]-P[j]<=1: j+=1
        out.append(f'{P[i]}+{j-i+1}'); i=j+1
    res.append(' '.join([l[0],str(len(n)),*out])); print(l[0].split('/')[-1],len(W),'pages,',len(P),'now,',len(W)-len(S),'by neighbour, moves',collections.Counter(S.values()).most_common(3))
open(O,'w',newline='\n').write('\n'.join(res)+'\n')
