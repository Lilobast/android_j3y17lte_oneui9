# which replies/indications of radio@1.0-1.2 does the (patched) compat library still drop?
import re,glob,os
M=os.path.expanduser('~/oneui9/agents/ril/m3/')
code={f:open(f).read() for f in glob.glob(M+'compat/libradiocompat/*/*.cpp')}
def names(cls,v):
    s=open(M+f'hidl/android/hardware/radio/{v}/{cls}.h').read(); i=s.index('Methods from ::android::hardware::radio' ) if 'Methods from ::android::hardware::radio' in s else 0
    return re.findall(r'virtual ::android::hardware::Return<void> (\w+)\(',s)
for cls,c2 in(('IRadioResponse','RadioResponse'),('IRadioIndication','RadioIndication')):
    allm=set()
    for v in('1.0','1.1','1.2'): allm|=set(names(cls,v))
    for n in sorted(allm-{'ping','interfaceChain','debug','interfaceDescriptor','getHashChain','setHALInstrumentation','getDebugInfo','notifySyspropsChanged','linkToDeath','unlinkToDeath'}):
        hit=[(f,m) for f,s in code.items() for m in re.finditer(c2+r'::'+n+r'\(',s)]
        if not hit: print('MISSING',cls,n); continue
        f,m=hit[0]; b=code[f][m.start():]; b=b[:b.index('\n}\n')]
        if 'LOG(ERROR)' in b: print('drops ',cls,n,'|',re.search(r'LOG\(ERROR\) << "([^"]*)',b).group(1)[:90])
