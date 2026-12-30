# chklist.py <mounted image root> <o9pin.txt>: every file of the list exists with the size and pages the list says
import sys,os
r,l=sys.argv[1:]; t=n=0
for x in open(l):
    a=x.split()
    if not a or a[0][0]=='#': continue
    p=a[0]; p=p.replace('/vendor/','/system/vendor/',1) if p.startswith('/vendor/') else p
    s=int(a[1])
    if p.startswith(('/apex/','/data/')): print('not checkable',p); continue
    f=r+p
    if not os.path.isfile(f) or os.path.getsize(f)!=s: print('BAD',p,s,os.path.exists(f) and os.path.getsize(f)); sys.exit(1)
    for q in a[2:]:
        b,c=map(int,q.split('+')); assert b>=0 and c>0 and (b+c-1)*4096<s,(p,q); t+=c
    n+=1
print(f'{n} files, {t*4/1024:.1f} MB')
