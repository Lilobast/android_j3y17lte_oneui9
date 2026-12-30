# how far the strips are from the shader's curve, in pixels, over all stretches (both ends are mirror images)
import math,struct
H=1216; print('e/0.33 =',hex(struct.unpack('>Q',struct.pack('>d',math.e/.33))[0]),' 0.016f',hex(struct.unpack('>I',struct.pack('>f',.016))[0]))
damp=lambda d:.016*d+.016*(1-math.exp(-d*math.e/.33)); f=lambda p,o:H/(1+o)-(H-p)/(1+o*(.3+.7*(H-p)/H))
for N in(1,2,3,4,6):
    r=[]
    for d in(.05,.2,.5,1):
        o=damp(d); w=0
        for i in range(N):
            a,b=i*H//N,(i+1)*H//N
            for p in range(a,b): w=max(w,abs(f(a,o)+(f(b,o)-f(a,o))*(p-a)/(b-a)-f(p,o)))
        r.append('pull %.2f (%.1f px stretch): %.2f'%(d,H-f(H,o),w))
    print(N,'strips, largest distance in px:',', '.join(r))
