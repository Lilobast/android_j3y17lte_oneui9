# mk-blur.py <dump folder> <output folder>: finds the three passes of the compositor's blur (Kawase dual filter V2) among dumped shaders and writes
# versions with the same picture and less work: the matrix is applied once instead of per texture read (the passes only scale and move).
# Stops at anything it doesn't recognise. Look at the originals before shipping the result.
import sys,os,re,glob
A,B=sys.argv[1:3]; os.makedirs(B,exist_ok=True)
U=[(0,0),(1,0),(.623489802,.781831482),(-.222520934,.974927912),(-.900968868,.433883739),(.900968868,-.433883739),(-.222520934,-.974927912),(-.623489802,-.781831482)]
def num(t): return sorted(round(abs(float(x)),4) for x in t)
BODY={
'up':('''highp vec4 q = s * vec4(0.623489802, 0.781831482, -0.222520934, 0.974927912);
highp vec4 r = s * vec4(0.900968868, -0.433883739, 1.0, 0.0);
highp vec4 k = b.xyxy + q;
mediump vec3 c = T(k.xy) + T(k.zw);
k = b.xyxy - vec4(q.xy, -q.z, q.w);
c += T(k.xy) + T(k.zw);
k = b.xyxy + r;
c += T(k.xy) + T(k.zw);
k.xy = b - r.xy;
c += T(k.xy) + T(b);
''',U),
'half':('''highp vec4 q = s * vec4(0.5, 0.5, 0.5, -0.5);
highp vec4 k = b.xyxy + q;
mediump vec3 c = T(k.xy) + T(k.zw);
k = b.xyxy - q;
c += T(k.xy) + T(k.zw) + T(b) * 4.0;
''',[(0,0),(.5,.5),(.5,-.5),(-.5,-.5),(-.5,.5)]),
'quarter':('''highp vec4 q = s * vec4(0.25, 0.25, 0.25, -0.25);
highp vec4 k = b.xyxy + q;
mediump vec3 c = T(k.xy) + T(k.zw);
k = b.xyxy - q;
c += T(k.xy) + T(k.zw);
''',[(.25,.25),(.25,-.25),(-.25,-.25),(-.25,.25)])}
class V(list):
    def __add__(s,o): return V(a+b for a,b in zip(s,o))
    def __sub__(s,o): return V(a-b for a,b in zip(s,o))
    def __neg__(s): return V(-a for a in s)
    def __mul__(s,o): return V(a*b for a,b in zip(s,o))
def points(body):                       # runs the body with b=(0,0), s=1 and lists the places that are read
    v={'b':[0.,0.],'s':[1.]*4}; got=[]
    def ev(e):
        e=e.strip()
        e=re.sub(r'(?<![\w.])([bsqrk])(?:\.([xyzw]+))?(?!\w)',lambda m:'V(v[%r][i] for i in %r)'%(m[1],[ 'xyzw'.index(c) for c in (m[2] or 'xyzw'[:len(v[m[1]])])]),e)
        return eval(re.sub(r'vec4\(',r'J(',e),{'v':v,'V':V,'J':lambda *a:V(sum([list(x) if isinstance(x,list) else [x] for x in a],[]))})
    for l in body.strip().split('\n'):
        l=l.rstrip(';')
        if 'T(' in l: got+=[tuple(ev(x)) for x in re.findall(r'T\(([\w.]+)\)',l)]; continue
        n,e=l.split('=',1); n=n.replace('highp vec4','').strip()
        r=list(ev(e.replace('b.xyxy','b.xyxy')))
        if n.endswith('.xy'): v[n[:-3]][:2]=r
        else: v[n]=r
    return got
for f in sorted(glob.glob(A+'/FS_*.glsl')):
    t=open(f).read(); reads=len(re.findall(r'texture2D\(',t)); main=t[t.index('void main'):]
    kind='up' if '0.62348' in t else 'half' if re.search(r'\* 0\.125\b',t) and '0.5' in t else 'quarter' if re.search(r'\* 0\.25\b',t) and '-0.25' in t else None
    if not kind: continue
    def one(p):
        m=re.findall(p,t)
        if len(m)!=1: sys.exit(f'{f}: {kind}: {p}: {m}')
        return m[0]
    M=re.findall(r'uniform \w+ mat3 (\w+);',t)
    if len(M)!=1: sys.exit(f'{f}: {kind}: matrices {M}')
    S=one(r'uniform (?:\w+ )?sampler2D (\w+);'); P=one(r'varying highp vec2 (\w+);'); M=M[0]
    body,want=BODY[kind]; r=lambda l:sorted((round(x,6),round(y,6)) for x,y in l)
    assert r(points(body))==r(want),(kind,points(body))
    bias=re.search(r'texture2D\([^;]*?, (-0\.\d+)\)',t); bias=', '+bias[1] if bias else ''
    head=t[:t.index('void main')]; head=re.sub(r'\n[^\n;]*\([^{]*\{.*','\n',head,flags=re.S)
    o='*= '+one(r'uniform \w+ float (\w*blurOffset\w*);') if kind=='up' else ''
    if kind=='up':
        w=one(r'uniform \w+ float (\w*weightedCrossFade\w*);'); x=one(r'uniform \w+ float (\w*crossFade\w*);'); out='gl_FragColor = vec4(c * %s, %s);'%(w,x)
    else: out='gl_FragColor = vec4(c * %s, 1.0);'%('0.125' if kind=='half' else '0.25')
    n=head+f'#define T(c) texture2D({S}, c{bias}).xyz\nvoid main() {{\nhighp vec4 s = vec4({M}[0][0], {M}[1][1], {M}[0][0], {M}[1][1]);\nhighp vec2 b = {P} * s.xy + {M}[2].xy;\n'+(f's {o};\n' if o else '')+body+out+'\n}\n'
    open(B+'/'+os.path.basename(f),'w',newline='\n').write(n); print(kind,os.path.basename(f)[:11],'texture reads in the original text:',reads)
