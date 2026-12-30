#!/usr/bin/env python3
# seh-aidl.py <dexdump text of vendor.samsung.hardware.radio.*> <out dir>: writes .aidl files with the wire layout One UI uses (method order = transaction
# number, field order = writeToParcel). Interface facts only, no Samsung code. Then runs the aidl compiler (NDK backend).
import re,sys,os,subprocess,shutil
src,out=sys.argv[1:3]; shutil.rmtree(out,ignore_errors=True); PRE='vendor/samsung/hardware/radio/'; WANT=('sim/','messaging/','network/','data/','')
cls={}; cur=None
for l in open(src,errors='replace'):
    m=re.match(r"  Class descriptor  : 'L(.*);'",l)
    if m:
        c=m[1]; cur=c if c.startswith(PRE) and c[len(PRE):].rpartition('/')[0] in ('sim','messaging','network','data','') else None
        if cur: cls[cur]=dict(f={},c={},m={},w=[]); sec=''; meth=''
        continue
    if not cur: continue
    k=cls[cur]; s=l.strip(); m=re.match(r'(Static|Instance|Direct|Virtual)\s+(fields|methods)',s)
    if m: sec=m[1]; continue
    m=re.match(r"name\s+: '(.*)'",s)
    if m: name=m[1]
    m=re.match(r"type\s+: '(.*)'",s)
    if m:
        if sec=='Instance': k['f'][name]=m[1]
        if sec=='Virtual': k['m'][name]=m[1]
    m=re.match(r"value\s+: (.*)",s)
    if m and sec=='Static': k['c'][name]=m[1].strip('"')
    m=re.search(r'\|\[[0-9a-f]+\] (\S+)',l)
    if m: meth=m[1]
    if '.writeToParcel:' in meth:
        m=re.search(r'iget\S* \S+ \S+ L'+re.escape(cur)+r';\.(\w+):',l)
        if m and m[1] not in k['w']: k['w'].append(m[1])
def types(sig):
    r=[]; i=0
    while i<len(sig):
        a=''
        while sig[i]=='[': a+='[]'; i+=1
        if sig[i]=='L': j=sig.index(';',i); t=sig[i+1:j]; i=j+1
        else: t=sig[i]; i+=1
        n={'I':'int','Z':'boolean','B':'byte','J':'long','F':'float','D':'double','java/lang/String':'String'}.get(t) or t.replace('/','.')
        r.append(('@nullable ' if n=='String' and not a or n=='byte' and a else '')+n+a)
    return r
files=[]; todo=0
for c,k in cls.items():
    n=c[len(PRE):]
    if '$' in n: continue
    pkg=c.rpartition('/')[0].replace('/','.'); nm=c.rpartition('/')[2]; body=None
    if nm.startswith('ISeh'):
        t={x[12:]:int(v) for x,v in cls[c+'$Stub']['c'].items() if x.startswith('TRANSACTION_') and int(v)<16777214}; o=sorted(t,key=t.get)
        assert [t[x] for x in o]==list(range(1,len(o)+1)),nm; body=f'oneway interface {nm} {{\n'
        for x in o: body+=f"    void {x}({', '.join(f'in {y} a{i}' if ('.' in y and '.ISeh' not in y) or '[]' in y else f'{y} a{i}' for i,y in enumerate(types(k['m'][x][1:].split(')')[0])))});\n"
    elif k['f']:
        assert sorted(k['w'])==sorted(k['f']),(nm,k['w'],list(k['f'])); body=f'parcelable {nm} {{\n'+''.join(f"    {types(k['f'][x])[0]} {x};\n" for x in k['w'])
    if body is None: continue
    p=os.path.join(out,'src',c+'.aidl'); os.makedirs(os.path.dirname(p),exist_ok=True); open(p,'w').write(f'package {pkg};\n@VintfStability\n{body}}}\n'); files.append((n.rpartition('/')[0],p,k['c'].get('HASH')))
A=os.path.expanduser('~/los24/out/host/linux-x86/bin/aidl')
for d in sorted({f[0] for f in files}):
    h=next((x[2] for x in files if x[0]==d and x[2]),'notfrozen')
    r=subprocess.run([A,'--lang=ndk','--structured','--stability=vintf','--min_sdk_version=35','--version','1','--hash',h,'-I',out+'/src','-h',out+'/h','-o',out+'/cpp']+[x[1] for x in files if x[0]==d],capture_output=True,text=True)
    print(d or 'radio',len([1 for x in files if x[0]==d]),h[:8],'rc',r.returncode,r.stderr[:600])
