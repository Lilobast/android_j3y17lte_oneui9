# launcher1.py <decompiled dir with s_classes*> <out dir>: launcher: no wallpaper zoom behind the full blur of the app drawer or a folder.
# Opening an app zooms the wallpaper; from the home screen that is visible and stays. From the drawer / a folder it only makes the compositor
# compute the blur of a moving picture in every frame (31 December).
import sys,os,re,shutil
S,O=sys.argv[1:3]; shutil.rmtree(O,ignore_errors=True); d='classes3'; p='com/honeyspace/transition/delegate/AppLaunchAnimationDelegate'
t=open(f'{S}/s_{d}/{p}.smali').read(); C='Lcom/honeyspace/transition/delegate/AppLaunchAnimationDelegate;'; N='Lcom/honeyspace/sdk/HomeScreen$Normal;'
new='''    iget-object v0, p0, %s->screenMgr:Lcom/honeyspace/sdk/HoneyScreenManager;

    sget-object p1, %s->INSTANCE:%s

    invoke-interface {v0, p1}, Lcom/honeyspace/sdk/HoneyScreenManager;->isFinalStateTo(Lcom/honeyspace/sdk/HoneyState;)Z

    move-result v0

    if-eqz v0, %%s

'''%(C,N,N)
n=0
def rep(m):
    global n
    b=m[0]
    if '->openStart(Landroid/graphics/Rect;)V' not in b: return b
    i=b.index('    new-instance p1, Landroid/graphics/Rect;'); e=re.search(r'->openStart\(Landroid/graphics/Rect;\)V\s+(?:\.line \d+\s+)*(:cond_\w+)',b)[1]
    assert b.count('new-instance p1, Landroid/graphics/Rect;')==1; n+=1; return b[:i]+new%e+b[i:]
t=re.sub(r'\.method .*?\.end method',rep,t,flags=re.S); assert n==2,n
q=f'{O}/{d}/{p}.smali'; os.makedirs(os.path.dirname(q)); open(q,'w').write(t); print('ok',n)
# 2. App opening from an icon: icon and home page are not drawn any more once the opaque app window hides them (J3Cover).
p='com/honeyspace/transition/anim/floating/PlayerImpl'; t=open(f'{S}/s_{d}/{p}.smali').read(); K='Lcom/honeyspace/transition/anim/floating/'
i=t.index('.method public applyContainer()V'); j=t.index('.end method',i); b=t[i:j]
a='    invoke-virtual {v3, v2}, Landroid/view/View;->setAlpha(F)V\n'; assert b.count(a)==1
b=b.replace(a,f'    invoke-static {{p0, v2}}, {K}J3Cover;->alpha({K}PlayerImpl;F)F\n\n    move-result v2\n\n'+a); t=t[:i]+b+t[j:]
a='.method private final reset()V\n    .registers 11\n'; assert t.count(a)==1
t=t.replace(a,a+f'\n    invoke-static {{}}, {K}J3Cover;->show()V\n')
q=f'{O}/{d}/{p}.smali'; os.makedirs(os.path.dirname(q),exist_ok=True); open(q,'w').write(t)
shutil.copy(os.path.join(os.path.dirname(os.path.abspath(__file__)),'J3Cover.smali'),os.path.dirname(q)); print('ok cover')
# 3. Recents: background, screenshot and dimming gradient of a card in one pass instead of three (launcher/.../J3Card.java).
d='classes2'; p='com/honeyspace/common/taskscene/TaskSceneView'; t=open(f'{S}/s_{d}/{p}.smali').read(); T='Lcom/honeyspace/common/taskscene/'
i=t.index('.method public onDraw(Landroid/graphics/Canvas;)V'); j=t.index('.end method',i); b=t[i:j]
a=f'    iget-object v3, v1, {T}TaskSceneView;->backgroundPaints:Ljava/util/List;\n'; assert b.count(a)==1
b=b.replace(a,f'    invoke-static {{v1, v2, v4, v0}}, {T}J3Card;->draw({T}TaskSceneView;Landroid/graphics/Canvas;Ljava/util/List;F)Z\n\n    move-result v3\n\n    if-eqz v3, :j3orig\n\n    return-void\n\n    :j3orig\n'+a)
q=f'{O}/{d}/{p}.smali'; os.makedirs(os.path.dirname(q),exist_ok=True); open(q,'w').write(t[:i]+b+t[j:])
d='classes4'; p='com/honeyspace/ui/common/taskScene/paintpallet/GradationPallet'; t=open(f'{S}/s_{d}/{p}.smali').read()
i=t.index('    new-instance v0, Landroid/graphics/Paint;'); j=t.index('.end method',i); assert t.count('new-instance v0, Landroid/graphics/Paint;')==1
t=t[:i]+f'''    iget-object p0, p0, Lcom/honeyspace/ui/common/taskScene/paintpallet/GradationPallet;->bound:Landroid/graphics/RectF;

    invoke-static {{p0, v7, v8}}, {T}J3Card;->ramp(Landroid/graphics/RectF;II)Landroid/graphics/Paint;

    move-result-object v0

    return-object v0
'''+t[j:]
q=f'{O}/{d}/{p}.smali'; os.makedirs(os.path.dirname(q),exist_ok=True); open(q,'w').write(t); print('ok cards')
