# Swipe between notification shade and quick settings: the quick settings page (Compose) stays as it is at rest,
# only its view is moved and faded (same distance and curve as Samsung's: 300 px * f, 1 - f), so its picture is reused.
.class public Lcom/android/systemui/qs/animator/J3Slide;
.super Ljava/lang/Object;

.field public static root:Ljava/lang/ref/WeakReference;
.field public static rev:Z

# true while the finger or the animation is between the two pages
.field public static moving:Z

.method public static set(Landroid/view/View;)V
    .registers 2
    new-instance v0, Ljava/lang/ref/WeakReference;
    invoke-direct {v0, p0}, Ljava/lang/ref/WeakReference;-><init>(Ljava/lang/Object;)V
    sput-object v0, Lcom/android/systemui/qs/animator/J3Slide;->root:Ljava/lang/ref/WeakReference;
    return-void
.end method

# f: 0 quick settings, 1 notification shade; result: the value Compose gets
.method public static apply(F)F
    .registers 6
    const/4 v1, 0x0
    cmpl-float v0, p0, v1
    if-lez v0, :still
    const/high16 v2, 0x3f800000    # 1.0f
    cmpg-float v0, p0, v2
    if-gez v0, :still
    const/4 v1, 0x1
    :still
    sput-boolean v1, Lcom/android/systemui/qs/animator/J3Slide;->moving:Z
    sget-object v0, Lcom/android/systemui/qs/animator/J3Slide;->root:Ljava/lang/ref/WeakReference;
    if-eqz v0, :out
    invoke-virtual {v0}, Ljava/lang/ref/WeakReference;->get()Ljava/lang/Object;
    move-result-object v0
    if-eqz v0, :out
    check-cast v0, Landroid/view/View;
    const/4 v1, 0x0
    const/high16 v2, 0x3f800000    # 1.0f
    cmpg-float v3, p0, v1
    if-lez v3, :rest
    cmpl-float v3, p0, v2
    if-gez v3, :away
    sub-float/2addr v2, p0
    invoke-virtual {v0, v2}, Landroid/view/View;->setAlpha(F)V
    const/high16 v2, 0x43960000    # 300.0f
    mul-float/2addr v2, p0
    invoke-virtual {v0}, Landroid/view/View;->getLayoutDirection()I
    move-result v3
    sget-boolean v4, Lcom/android/systemui/qs/animator/J3Slide;->rev:Z
    if-eq v3, v4, :plus
    neg-float v2, v2
    :plus
    invoke-virtual {v0, v2}, Landroid/view/View;->setTranslationX(F)V
    const p0, 0x3089705f    # 1.0E-9f, not 0: "is it at rest" checks keep working
    :out
    return p0
    :away
    invoke-virtual {v0, v1}, Landroid/view/View;->setAlpha(F)V
    invoke-virtual {v0, v1}, Landroid/view/View;->setTranslationX(F)V
    return p0
    :rest
    invoke-virtual {v0, v2}, Landroid/view/View;->setAlpha(F)V
    invoke-virtual {v0, v1}, Landroid/view/View;->setTranslationX(F)V
    return p0
.end method

.method public static callers(I)Ljava/lang/String;
    .registers 1
    const-string p0, ""
    return-object p0
.end method

.method public static callers(ILjava/lang/String;)Ljava/lang/String;
    .registers 2
    const-string p0, ""
    return-object p0
.end method

.method public static callers(II)Ljava/lang/String;
    .registers 2
    const-string p0, ""
    return-object p0
.end method

# true if the swipe between the pages is still in the state it had at the last call (only the finger moved)
.field public static last:I = -0x1

.method public static same(Lcom/android/systemui/shade/PanelTransitionStateChangeEvent;)Z
    .registers 4

    iget v0, p0, Lcom/android/systemui/shade/PanelTransitionStateChangeEvent;->state:I

    shl-int/lit8 v0, v0, 0x1

    iget-boolean v1, p0, Lcom/android/systemui/shade/PanelTransitionStateChangeEvent;->enabled:Z

    or-int/2addr v0, v1

    sget v1, Lcom/android/systemui/qs/animator/J3Slide;->last:I

    sput v0, Lcom/android/systemui/qs/animator/J3Slide;->last:I

    if-ne v0, v1, :new

    const/4 v0, 0x1

    return v0

    :new
    const/4 v0, 0x0

    return v0
.end method

# Cutting the area of a blurred card out of the window: Android paints it with a transparent colour in the mode SRC; with smooth edges the graphics
# chip has to read the picture back for that (2-4 ms per card and frame on this chip). CLEAR gives the same picture with normal blending.
.field public static final clear:Landroid/graphics/PorterDuffXfermode;

.method static constructor <clinit>()V
    .registers 2
    new-instance v0, Landroid/graphics/PorterDuffXfermode;
    sget-object v1, Landroid/graphics/PorterDuff$Mode;->CLEAR:Landroid/graphics/PorterDuff$Mode;
    invoke-direct {v0, v1}, Landroid/graphics/PorterDuffXfermode;-><init>(Landroid/graphics/PorterDuff$Mode;)V
    sput-object v0, Lcom/android/systemui/qs/animator/J3Slide;->clear:Landroid/graphics/PorterDuffXfermode;
    return-void
.end method

.method public static cut(Lcom/android/internal/graphics/drawable/BackgroundBlurDrawable;)V
    .registers 2
    sget-object v0, Lcom/android/systemui/qs/animator/J3Slide;->clear:Landroid/graphics/PorterDuffXfermode;
    invoke-virtual {p0, v0}, Lcom/android/internal/graphics/drawable/BackgroundBlurDrawable;->setXfermode(Landroid/graphics/Xfermode;)V
    return-void
.end method
