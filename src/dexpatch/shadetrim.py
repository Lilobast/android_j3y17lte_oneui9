# shadetrim.py <ShadeControllerImpl.smali>: makeExpandedInvisible hands the memory drop to ShadeTrim.later()
import re,sys
f=sys.argv[1]; s=open(f,encoding='utf8').read()
K='Lcom/android/systemui/statusbar/policy/KeyguardStateControllerImpl;'; S='Lcom/android/systemui/shade/ShadeControllerImpl;'
r=re.compile(r'    iget-object p0, p0, '+re.escape(S)+r'->mKeyguardStateController:Lcom/android/systemui/statusbar/policy/KeyguardStateController;\s+check-cast p0, '+re.escape(K)+r'\s+iget-boolean p0, p0, '+re.escape(K)+r'->mShowing:Z\s+if-nez p0, (:\w+)\s+invoke-static \{\}, Landroid/view/WindowManagerGlobal;->getInstance\(\)Landroid/view/WindowManagerGlobal;\s+move-result-object p0\s+const/16 v0, 0x14\s+invoke-virtual \{p0, v0\}, Landroid/view/WindowManagerGlobal;->trimMemory\(I\)V\s+return-void\n')
s,n=r.subn(lambda m:'    iget-object v0, p0, '+S+'->mKeyguardStateController:Lcom/android/systemui/statusbar/policy/KeyguardStateController;\n\n    check-cast v0, '+K+'\n\n    invoke-static {p0, v0}, Lcom/android/systemui/shade/ShadeTrim;->later('+S+K+')V\n\n    return-void\n',s)
assert n==1 and 'trimMemory' not in s; open(f,'w',encoding='utf8',newline='\n').write(s); print('shade: memory drop 10 s later')
