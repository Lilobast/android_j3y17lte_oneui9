# System UI drops its graphics memory the moment the shade closes: the drop blocks the main thread, and the next open rebuilds everything.
# Same drop, 10 seconds later, and only if the shade is still closed and the lock screen is not showing (idea: rINanDO's patch for the Galaxy S2, LineageOS 24).
.class public final Lcom/android/systemui/shade/ShadeTrim;
.super Ljava/lang/Object;
.implements Ljava/lang/Runnable;
.field private static sHandler:Landroid/os/Handler;
.field private static sTrim:Lcom/android/systemui/shade/ShadeTrim;
.field private final mKeyguard:Lcom/android/systemui/statusbar/policy/KeyguardStateControllerImpl;
.field private final mShade:Lcom/android/systemui/shade/ShadeControllerImpl;
.method private constructor <init>(Lcom/android/systemui/shade/ShadeControllerImpl;Lcom/android/systemui/statusbar/policy/KeyguardStateControllerImpl;)V
    .registers 3
    invoke-direct {p0}, Ljava/lang/Object;-><init>()V
    iput-object p1, p0, Lcom/android/systemui/shade/ShadeTrim;->mShade:Lcom/android/systemui/shade/ShadeControllerImpl;
    iput-object p2, p0, Lcom/android/systemui/shade/ShadeTrim;->mKeyguard:Lcom/android/systemui/statusbar/policy/KeyguardStateControllerImpl;
    return-void
.end method
.method public static later(Lcom/android/systemui/shade/ShadeControllerImpl;Lcom/android/systemui/statusbar/policy/KeyguardStateControllerImpl;)V
    .registers 6
    sget-object v0, Lcom/android/systemui/shade/ShadeTrim;->sHandler:Landroid/os/Handler;
    if-nez v0, :ready
    new-instance v0, Landroid/os/Handler;
    invoke-static {}, Landroid/os/Looper;->getMainLooper()Landroid/os/Looper;
    move-result-object v1
    invoke-direct {v0, v1}, Landroid/os/Handler;-><init>(Landroid/os/Looper;)V
    sput-object v0, Lcom/android/systemui/shade/ShadeTrim;->sHandler:Landroid/os/Handler;
    :ready
    sget-object v1, Lcom/android/systemui/shade/ShadeTrim;->sTrim:Lcom/android/systemui/shade/ShadeTrim;
    if-eqz v1, :none
    invoke-virtual {v0, v1}, Landroid/os/Handler;->removeCallbacks(Ljava/lang/Runnable;)V
    :none
    new-instance v1, Lcom/android/systemui/shade/ShadeTrim;
    invoke-direct {v1, p0, p1}, Lcom/android/systemui/shade/ShadeTrim;-><init>(Lcom/android/systemui/shade/ShadeControllerImpl;Lcom/android/systemui/statusbar/policy/KeyguardStateControllerImpl;)V
    sput-object v1, Lcom/android/systemui/shade/ShadeTrim;->sTrim:Lcom/android/systemui/shade/ShadeTrim;
    const-wide/16 v2, 0x2710
    invoke-virtual {v0, v1, v2, v3}, Landroid/os/Handler;->postDelayed(Ljava/lang/Runnable;J)Z
    return-void
.end method
.method public final run()V
    .registers 3
    iget-object v0, p0, Lcom/android/systemui/shade/ShadeTrim;->mShade:Lcom/android/systemui/shade/ShadeControllerImpl;
    invoke-virtual {v0}, Lcom/android/systemui/shade/ShadeControllerImpl;->isExpandedVisible()Z
    move-result v0
    if-nez v0, :no
    iget-object v0, p0, Lcom/android/systemui/shade/ShadeTrim;->mKeyguard:Lcom/android/systemui/statusbar/policy/KeyguardStateControllerImpl;
    iget-boolean v0, v0, Lcom/android/systemui/statusbar/policy/KeyguardStateControllerImpl;->mShowing:Z
    if-nez v0, :no
    invoke-static {}, Landroid/view/WindowManagerGlobal;->getInstance()Landroid/view/WindowManagerGlobal;
    move-result-object v0
    const/16 v1, 0x14
    invoke-virtual {v0, v1}, Landroid/view/WindowManagerGlobal;->trimMemory(I)V
    :no
    return-void
.end method
