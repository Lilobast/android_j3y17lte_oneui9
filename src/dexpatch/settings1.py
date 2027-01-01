# settings1.py <decompiled ManageApplications$RoundedDecoration.smali> <out.smali>: the list of apps made three new corner objects for every frame,
# each looks up resources and builds its outline from text again (35 ms per frame on the J3). Keep them; new ones only when the colour changes (dark mode).
import sys,re
t=open(sys.argv[1]).read(); K='Lcom/android/settings/applications/manageapplications/ManageApplications'; D=K+'$RoundedDecoration;'; S='Landroidx/appcompat/util/SeslRoundedCorner;'
t=t.replace('.field public this$0:Ljava/lang/Object;\n','.field public this$0:Ljava/lang/Object;\n\n.field public j3a:%s\n\n.field public j3b:%s\n\n.field public j3c:%s\n\n.field public j3col:I\n'%(S,S,S),1)
i=t.index('.method public seslOnDispatchDraw('); j=t.index('.end method',i); b=t[i:j]
def one(a,n):
    global b
    assert b.count(a)==1,(b.count(a),a); b=b.replace(a,n)
one('.registers 10','.registers 12')   # v6 = this, v7 = colour
one('    new-instance p3, %s\n'%S,'''    move-object v6, p0

    iget-object p3, p0, D->this$0:Ljava/lang/Object;

    check-cast p3, K;

    invoke-virtual {p3}, Landroidx/fragment/app/Fragment;->getResources()Landroid/content/res/Resources;

    move-result-object p3

    const v3, 0x7f060a60

    invoke-virtual {p3, v3}, Landroid/content/res/Resources;->getColor(I)I

    move-result v7

    iget-object p3, p0, D->j3a:S

    if-eqz p3, :j3new

    iget v0, p0, D->j3col:I

    if-ne v0, v7, :j3new

    iget-object v0, p0, D->j3b:S

    iget-object v2, p0, D->j3c:S

    const/4 v1, 0x0

    goto :j3draw

    :j3new
    new-instance p3, S
'''.replace('D->',D+'->').replace(', K;',', '+K+';').replace(', S',', '+S).replace(':S\n',':'+S+'\n'))
a='    invoke-virtual {p2}, Landroid/view/ViewGroup;->getChildCount()I\n'
one(a,'    iput-object p3, v6, %s->j3a:%s\n\n    iput-object v0, v6, %s->j3b:%s\n\n    iput-object v2, v6, %s->j3c:%s\n\n    iput v7, v6, %s->j3col:I\n\n    :j3draw\n'%(D,S,D,S,D,S,D)+a)
open(sys.argv[2],'w').write(t[:i]+b+t[j:]); print('ok')
