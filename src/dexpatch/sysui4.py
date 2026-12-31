# sysui4.py <decompiled dir with s_classes*> <out dir>: System UI without per-frame waste (31 December). Writes the changed classes to <out>/<dex name>/
import sys,os,re,shutil
S,O=sys.argv[1:3]; H=os.path.dirname(os.path.abspath(__file__)); shutil.rmtree(O,ignore_errors=True); done=set()
def load(d,p): return open(f'{S}/s_{d}/{p}.smali').read()
def save(d,p,t):
    q=f'{O}/{d}/{p}.smali'; os.makedirs(os.path.dirname(q),exist_ok=True); open(q,'w').write(t); done.add(p)
def sub(t,a,b,n=1):
    c=len(re.findall(a,t,re.S)); assert c==n,(a[:70],c); return re.sub(a,lambda m:m.expand(b) if '\\' in b else b,t,flags=re.S)
U='com/android/systemui/'; J='Lcom/android/systemui/qs/animator/J3Slide;'
L=lambda d,p:(d,U+p)
# 1. notification list: no stack trace text for every new position / transparency 0
d,p=L('classes3','statusbar/notification/stack/NotificationStackScrollLayout'); t=load(d,p)
a=t.index('.method public final setTranslationX(F)V'); b=t.index('.end method',a)
t=t[:a]+'''.method public final setTranslationX(F)V
    .registers 2

    iput p1, p0, Lcom/android/systemui/statusbar/notification/stack/NotificationStackScrollLayout;->mPreviousTranslationX:F

    invoke-super {p0, p1}, Landroid/view/ViewGroup;->setTranslationX(F)V

    return-void
'''+t[b:]
a=t.index('.method public final setAlpha(F)V'); b=t.index('.end method',a); m=t[a:b]
m=sub(m,r'invoke-super \{p0, v2\}, Landroid/view/ViewGroup;->setAlpha\(F\)V',r'\g<0>\n\n    return-void')
m=sub(m,r'(cmpl-float p1, p1, v2\s+(?:\.line \d+\s+)?)if-nez p1, (:cond_\w+)',r'\1goto/16 \2')
t=t[:a]+m+t[b:]; save(d,p,t)
# 2. quick settings page: Compose keeps its rest value while the view slides
d,p=L('classes3','samsung/quicksetting/SecQSPanelComposeAdapter'); t=load(d,p)
a=t.index('.method public final setSlideFraction(F)V'); b=t.index('.end method',a)
t=t[:a]+'''.method public final setSlideFraction(F)V
    .registers 4

    invoke-static {p1}, %s->apply(F)F

    move-result p1

    invoke-static {p1}, Ljava/lang/Float;->valueOf(F)Ljava/lang/Float;

    move-result-object p1

    const/4 v0, 0x0

    iget-object p0, p0, Lcom/android/systemui/samsung/quicksetting/SecQSPanelComposeAdapter;->_slideFraction:Lkotlinx/coroutines/flow/StateFlowImpl;

    invoke-virtual {p0, v0, p1}, Lkotlinx/coroutines/flow/StateFlowImpl;->updateState(Ljava/lang/Object;Ljava/lang/Object;)Z

    return-void
'''%J+t[b:]; save(d,p,t)
d,p=L('classes3','samsung/quicksetting/view/SecQSPanelComposeRoot'); t=load(d,p)
t=sub(t,r'(invoke-direct \{p0, p1, p2, p3\}, Landroid/widget/FrameLayout;-><init>\(Landroid/content/Context;Landroid/util/AttributeSet;I\)V)',r'\1\n\n    invoke-static {p0}, '+J+'->set(Landroid/view/View;)V'); save(d,p,t)
d,p=L('classes3','qs/animator/PanelTransitionAnimator'); t=load(d,p)
a=t.index('.method public final slide('); b=t.index('.end method',a); m=t[a:b]
m=sub(m,r'(iget-object v5, p0, \S+PanelTransitionAnimator;->composeAdapter:\S+)',r'sput-boolean v0, '+J+r'->rev:Z\n\n    \1')
m=re.sub(r'\n    invoke-static \{v2, \w+\}, Landroid/util/Log;->[di]\(Ljava/lang/String;Ljava/lang/String;\)I\n','\n',m)
t=t[:a]+m+t[b:]; save(d,p,t)
# 2b. pulling the quick settings: the whole page (Compose layer of 720x1216) fades in. Each piece gets the transparency itself (ModulateAlpha)
# instead of painting the page into a picture first and that picture onto the window (5 ms per frame); no log text per frame
d,p=L('classes3','samsung/quicksetting/ui/SecQuickSettingScene$Content$1$2$2$1'); t=load(d,p)
t=sub(t,r'(invoke-virtual \{p1, v0\}, (Landroidx/compose/ui/graphics/ReusableGraphicsLayerScope;)->setAlpha\(F\)V)',r'\1\n\n    const/4 v0, 0x2\n\n    invoke-virtual {p1, v0}, \2->setCompositingStrategy-aDBOjCE(I)V')
t=sub(t,r'    iget p0, p1, \S+->translationY:F.*?Landroid/util/Log;->d\(Ljava/lang/String;Ljava/lang/String;\)I\n',''); save(d,p,t)
# 2c. pulling, closing or scrolling the page only moves and grows the blocks of the grid: the renderer keeps a picture of each block (Offscreen)
# instead of painting all tiles again in every frame (main pass 18 -> 5 ms)
d,p=L('classes3','samsung/quicksetting/ui/panel/QuickSettingTileGridKt$$ExternalSyntheticLambda15'); t=load(d,p)
t=sub(t,r'(invoke-virtual \{p1, p0\}, (Landroidx/compose/ui/graphics/ReusableGraphicsLayerScope;)->setScaleY\(F\)V)',r'\1\n\n    const/4 v0, 0x1\n\n    invoke-virtual {p1, v0}, \2->setCompositingStrategy-aDBOjCE(I)V'); save(d,p,t)
# 3. no caller lists for the panel's log
n=0
for d in ('classes','classes2','classes3','classes4','classes5'):
    for q in ('blur/SecQSNewBlurView','log/QuickPanelLoggerHelper$PanelStateLogger','media/SecMediaHost$6','qs/QSTouchAwareFrameLayout','qs/SecQSPanel','qs/animator/QSAnimView','samsung/quicksetting/view/SecQSPanelComposeRoot'):
        p=U+q; f=f'{O}/{d}/{p}.smali'; g=f'{S}/s_{d}/{p}.smali'
        if not os.path.exists(g): continue
        t=open(f if os.path.exists(f) else g).read(); t,k=re.subn(r'Landroid/os/Debug;->getCallers\(',J+'->callers(',t); n+=k
        if k: save(d,p,t)
print('caller lists',n)
# 4. header: set the constraints again only when its place or size changed. Each layout did it, and it asks for a new layout: an endless loop
d,p=L('classes3','shade/SecNotificationsQSContainerController$onInit$1'); t=load(d,p)
t=sub(t,r'(\.method public final onLayoutChange\(Landroid/view/View;IIIIIIII\)V\s+\.registers 10\n)',r'''\1
    if-ne p2, p6, :j3_new

    if-ne p3, p7, :j3_new

    if-ne p4, p8, :j3_new

    if-ne p5, p9, :j3_new

    return-void

    :j3_new
'''); save(d,p,t)
d,p=L('classes3','shade/SecNotificationsQSContainerController$panelTransitionStateListener$1'); t=load(d,p)
a=t.index('.method public final onPanelTransitionStateChanged('); i=t.index('    iget-object p0, p0,',a)
t=t[:i]+'''    invoke-static {p1}, %s->same(Lcom/android/systemui/shade/PanelTransitionStateChangeEvent;)Z

    move-result v0

    if-eqz v0, :j3_new

    return-void

    :j3_new
'''%J+t[i:]; save(d,p,t)
# 5. cards while the pages slide: place and strength of the blur behind a card change in every frame, the card's own picture does not. Ask for a
# new frame (the compositor gets the new place), but do not paint the cards again. Alpha 0 <-> more is painted, that is all the picture depends on
d,p=L('classes3','statusbar/notification/row/NotificationBackgroundView'); t=load(d,p); assert '->invalidateDrawable' not in t and ' invalidateDrawable(' not in t
N='Lcom/android/systemui/statusbar/notification/row/NotificationBackgroundView;'
t=sub(t,r'(\n\.method public constructor <init>)',r'\n.field public j3seen:Z\n\1')+'''
.method public invalidateDrawable(Landroid/graphics/drawable/Drawable;)V
    .registers 5

    instance-of v0, p1, Lcom/android/internal/graphics/drawable/BackgroundBlurDrawable;

    if-eqz v0, :paint

    invoke-virtual {p1}, Landroid/graphics/drawable/Drawable;->getAlpha()I

    move-result v0

    if-eqz v0, :zero

    const/4 v0, 0x1

    :zero
    iget-boolean v1, p0, %s->j3seen:Z

    iput-boolean v0, p0, %s->j3seen:Z

    if-ne v0, v1, :paint

    sget-boolean v2, %s->moving:Z

    if-eqz v2, :paint

    invoke-virtual {p0}, Landroid/view/View;->getRootView()Landroid/view/View;

    move-result-object p0

    invoke-virtual {p0}, Landroid/view/View;->invalidate()V

    return-void

    :paint
    invoke-super {p0, p1}, Landroid/view/View;->invalidateDrawable(Landroid/graphics/drawable/Drawable;)V

    return-void
.end method
'''%(N,N,J); save(d,p,t)
# notification cards and the panel's blur view: cheaper cutting out of the blurred area (J3Slide.cut)
for d,p,v in (('classes3','statusbar/notification/row/NotificationBackgroundView','v4'),('classes2','blur/SecQSNewBlurView','v0')):
    d,p=L(d,p); t=load(d,p); t=sub(t,r'check-cast %s, Lcom/android/internal/graphics/drawable/BackgroundBlurDrawable;'%v,r'\g<0>\n\n    invoke-static {%s}, %s->cut(Lcom/android/internal/graphics/drawable/BackgroundBlurDrawable;)V'%(v,J)); save(d,p,t)
q=f'{O}/classes3/{U}qs/animator/J3Slide.smali'; shutil.copy(H+'/J3Slide.smali',q)
print(len(done),'classes changed')
