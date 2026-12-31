.class public final Lcom/honeyspace/transition/anim/floating/J3Cover;
.super Ljava/lang/Object;
.implements Ljava/lang/Runnable;

# App opening: once the app's window is opaque and lies over the growing icon and the home page, the launcher need not draw them.

.field public static hidden:Landroid/view/ViewGroup;
.field public static final back:Lcom/honeyspace/transition/anim/floating/J3Cover;

.method static constructor <clinit>()V
    .registers 1
    new-instance v0, Lcom/honeyspace/transition/anim/floating/J3Cover;
    invoke-direct {v0}, Lcom/honeyspace/transition/anim/floating/J3Cover;-><init>()V
    sput-object v0, Lcom/honeyspace/transition/anim/floating/J3Cover;->back:Lcom/honeyspace/transition/anim/floating/J3Cover;
    return-void
.end method

.method public constructor <init>()V
    .registers 1
    invoke-direct {p0}, Ljava/lang/Object;-><init>()V
    return-void
.end method

.method public run()V
    .registers 1
    invoke-static {}, Lcom/honeyspace/transition/anim/floating/J3Cover;->show()V
    return-void
.end method

.method public static show()V
    .registers 5
    sget-object v0, Lcom/honeyspace/transition/anim/floating/J3Cover;->hidden:Landroid/view/ViewGroup;
    if-eqz v0, :end
    const/4 v1, 0x0
    sput-object v1, Lcom/honeyspace/transition/anim/floating/J3Cover;->hidden:Landroid/view/ViewGroup;
    sget-object v1, Lcom/honeyspace/transition/anim/floating/J3Cover;->back:Lcom/honeyspace/transition/anim/floating/J3Cover;
    invoke-virtual {v0, v1}, Landroid/view/View;->removeCallbacks(Ljava/lang/Runnable;)Z
    invoke-virtual {v0}, Landroid/view/ViewGroup;->getChildCount()I
    move-result v1
    const/high16 v4, 0x3f800000    # 1.0f
    :loop
    add-int/lit8 v1, v1, -0x1
    if-ltz v1, :end
    invoke-virtual {v0, v1}, Landroid/view/ViewGroup;->getChildAt(I)Landroid/view/View;
    move-result-object v2
    invoke-virtual {v2, v4}, Landroid/view/View;->setTransitionAlpha(F)V
    goto :loop
    :end
    return-void
.end method

# p0 player, p1 the alpha its icon should get; returns the alpha to use
.method public static alpha(Lcom/honeyspace/transition/anim/floating/PlayerImpl;F)F
    .registers 14
    invoke-virtual {p0}, Lcom/honeyspace/transition/anim/floating/PlayerImpl;->isForward()Z
    move-result v0
    if-eqz v0, :no
    invoke-virtual {p0}, Lcom/honeyspace/transition/anim/floating/PlayerImpl;->isTranslucent()Z
    move-result v0
    if-nez v0, :no
    invoke-virtual {p0}, Lcom/honeyspace/transition/anim/floating/PlayerImpl;->getFinalRemoteTargets()Lcom/honeyspace/sdk/transition/TransitionTargets;
    move-result-object v0
    if-eqz v0, :no
    invoke-virtual {p0}, Lcom/honeyspace/transition/anim/floating/PlayerImpl;->getCurrentWindowAlpha()F
    move-result v0
    const v1, 0x3f7fbe77    # 0.999f
    cmpg-float v0, v0, v1
    if-ltz v0, :no
    invoke-virtual {p0}, Lcom/honeyspace/transition/anim/floating/PlayerImpl;->getContainerView()Lcom/honeyspace/transition/anim/floating/view/ContainerView;
    move-result-object v0
    if-eqz v0, :no
    invoke-virtual {v0}, Lcom/honeyspace/transition/anim/floating/view/ContainerView;->getCenterMostView()Landroid/view/View;
    move-result-object v1
    if-nez v1, :no
    invoke-virtual {v0}, Landroid/view/View;->getParent()Landroid/view/ViewParent;
    move-result-object v1
    instance-of v2, v1, Landroid/view/ViewGroup;
    if-eqz v2, :yes
    check-cast v1, Landroid/view/ViewGroup;
    invoke-virtual {p0}, Lcom/honeyspace/transition/anim/floating/PlayerImpl;->getCurrentRectF()Landroid/graphics/RectF;
    move-result-object v2
    if-eqz v2, :yes
    invoke-virtual {v1}, Landroid/view/ViewGroup;->getChildCount()I
    move-result v3
    :loop
    add-int/lit8 v3, v3, -0x1
    if-ltz v3, :yes
    invoke-virtual {v1, v3}, Landroid/view/ViewGroup;->getChildAt(I)Landroid/view/View;
    move-result-object v4
    if-eq v4, v0, :loop
    invoke-virtual {v4}, Landroid/view/View;->getVisibility()I
    move-result v5
    if-nez v5, :loop
    new-instance v5, Landroid/graphics/RectF;
    invoke-virtual {v4}, Landroid/view/View;->getWidth()I
    move-result v6
    int-to-float v6, v6
    invoke-virtual {v4}, Landroid/view/View;->getHeight()I
    move-result v7
    int-to-float v7, v7
    const/4 v8, 0x0
    invoke-direct {v5, v8, v8, v6, v7}, Landroid/graphics/RectF;-><init>(FFFF)V
    invoke-virtual {v4}, Landroid/view/View;->getMatrix()Landroid/graphics/Matrix;
    move-result-object v6
    invoke-virtual {v6, v5}, Landroid/graphics/Matrix;->mapRect(Landroid/graphics/RectF;)Z
    invoke-virtual {v4}, Landroid/view/View;->getLeft()I
    move-result v6
    int-to-float v6, v6
    invoke-virtual {v4}, Landroid/view/View;->getTop()I
    move-result v7
    int-to-float v7, v7
    invoke-virtual {v5, v6, v7}, Landroid/graphics/RectF;->offset(FF)V
    invoke-virtual {v2, v5}, Landroid/graphics/RectF;->contains(Landroid/graphics/RectF;)Z
    move-result v5
    if-eqz v5, :loop
    invoke-virtual {v4, v8}, Landroid/view/View;->setTransitionAlpha(F)V
    sget-object v5, Lcom/honeyspace/transition/anim/floating/J3Cover;->hidden:Landroid/view/ViewGroup;
    if-eq v5, v1, :loop
    sput-object v1, Lcom/honeyspace/transition/anim/floating/J3Cover;->hidden:Landroid/view/ViewGroup;
    sget-object v5, Lcom/honeyspace/transition/anim/floating/J3Cover;->back:Lcom/honeyspace/transition/anim/floating/J3Cover;
    const-wide/16 v6, 0x5dc
    invoke-virtual {v1, v5, v6, v7}, Landroid/view/View;->postDelayed(Ljava/lang/Runnable;J)Z
    goto :loop
    :yes
    const/4 v0, 0x0
    return v0
    :no
    invoke-static {}, Lcom/honeyspace/transition/anim/floating/J3Cover;->show()V
    return p1
.end method
