# keystrings.py <root/system> <DRParser.apk>: our own list of dialer codes (Samsung's comes with the country package, which is not in the image). RSA blocks of 64 bytes, the key is in the app itself.
import sys,zipfile,os,re
R=sys.argv[1]; z=zipfile.ZipFile(sys.argv[2]); g=lambda f:int.from_bytes(z.read('assets/'+f),'big')
n,d,e=g('mod_pri_key.txt'),g('exp_pri_key.txt'),65537
F,S='com.sec.android.app.factorykeystring','com.sec.android.app.servicemodeapp'
C=[('*#06#','06',S),('*#1234#','1234',F),('*#0228#','0228',F),('*#0*#','0*','com.sec.android.app.hwmoduletest')]
# alwaysopen: without it the program drops the code on a "user" build. No white space between the tags: the parser would take it as the value
x='<keystrings>'+''.join(f'<keystring><keysequence>{a}</keysequence><isblocking>false</isblocking><output>{h}</output><packagename>{p}</packagename><factorymode>false</factorymode><category>0</category><uri>android_secret_code://{h}</uri><enable>true</enable><alwaysopen>true</alwaysopen></keystring>' for a,h,p in C)+'</keystrings>'
b=x.encode(); out=b''.join(pow(int.from_bytes(b[i:i+60],'big'),e,n).to_bytes(64,'big') for i in range(0,len(b),60))
back=b''.join((lambda m:m.to_bytes((m.bit_length()+7)//8,'big'))(pow(int.from_bytes(out[i:i+64],'big'),d,n)) for i in range(0,len(out),64)); assert back==b
m=re.search(r'^ro.product.system.model=(.*)$',open(R+'/build.prop').read(),re.M); models={m[1].strip()} if m else set()
for p in ('product/etc/build.prop','vendor/build.prop','vendor/odm/etc/build.prop','system_ext/etc/build.prop','build.prop'):
    if os.path.exists(R+'/'+p): models|={k.strip() for k in re.findall(r'^ro\.product\.(?:\w+\.)?model=(.+)$',open(R+'/'+p,errors='replace').read(),re.M)}
models|={'SM-J330'+v for v in ('F','FN','G','L','N')}   # the model name comes from the bootloader (j3model.rc)
for k in models: open(f'{R}/etc/{k}_keystrings.dat','wb').write(out); os.chmod(f'{R}/etc/{k}_keystrings.dat',0o644)
assert models; print('dialer codes:',' '.join(c[0] for c in C),'for',models)
