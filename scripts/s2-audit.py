# Every split-permission source in etc/permissions must be declared by an app we keep: Android 17 kills system_server otherwise.
import sys,os,re,subprocess,glob,concurrent.futures as cf
R=os.path.expanduser('~/oneui9/build/root'); A=os.path.expanduser('~/los24/out/host/linux-x86/bin/aapt2')
apks=[]
for d,_,n in os.walk(R):
  apks+=[os.path.join(d,x) for x in n if x.endswith('.apk')]
dp=os.path.expanduser('~/oneui9/scr/apexd')
def one(a):
  t=subprocess.run([A,'dump','permissions',a],capture_output=True,text=True,errors='replace').stdout
  p=re.search(r'^package: (\S+)',t,re.M); return a,(p.group(1) if p else None),set(re.findall(r'^permission: (\S+)',t,re.M)),set(re.findall(r"^uses-permission: name='([^']+)'",t,re.M))
if os.environ.get('GMS'): apks+=glob.glob(os.path.expanduser('~/oneui9/scr/gms/pl/**/*.apk'),recursive=True) # Play services sit inside their own module
with cf.ThreadPoolExecutor(6) as ex: r=list(ex.map(one,apks))
decl=set().union(*[x[2] for x in r]); pk={x[1]:x for x in r}
print(len(apks),'apks,',sum(x[1] is None for x in r),'unreadable,',len(decl),'permissions declared')
xml=[f for f in glob.glob(R+'/**/etc/permissions/*.xml',recursive=True)+glob.glob(R+'/**/etc/sysconfig/*.xml',recursive=True)]
bad=0
for f in sorted(set(xml)):
  s=open(f,errors='replace').read(); s=re.sub(r'<!--.*?-->','',s,flags=re.S)
  for m in re.findall(r'<split-permission\s+name="([^"]+)"',s):
    if m not in decl: bad=1; print('  not declared:',m,f.replace(R,''))
print('FAIL' if bad else 'PASS','split permissions all declared'); sys.exit(bad)
