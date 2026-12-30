# The stretch at the end of a list (System UI's Compose lists: quick panel) without Android's extra full-screen layer.
# Android renders the content into a layer and bends it with a shader. Here the content is drawn directly in N horizontal strips; each strip's upper and
# lower edge sit exactly where the shader's curve puts them (StretchEffect.cpp: computeOverscrollStart/End, EdgeEffect.dampStretchVector), straight in between.
# The strongest stretch is 3.2 %, so with 3 strips no line is more than 0.8 pixel from the original (src/dexpatch/stretchcheck.py).
# debug.j3.stretch = number of strips, 0 = Android's own way. Horizontal stretches always go Android's way.
.class public final Landroidx/compose/foundation/J3Stretch;
.super Ljava/lang/Object;
.source "J3"

# EdgeEffect.dampStretchVector of the effect's distance; 0 without an effect
.method public static amount(Landroid/widget/EdgeEffect;)F
    .registers 9
    if-eqz p0, :none
    invoke-virtual {p0}, Landroid/widget/EdgeEffect;->getDistance()F
    move-result v0
    invoke-static {v0}, Ljava/lang/Math;->abs(F)F
    move-result v0
    const/4 v1, 0x0
    cmpg-float v1, v0, v1
    if-eqz v1, :none
    const/high16 v1, 0x3f800000    # 1.0f
    invoke-static {v0, v1}, Ljava/lang/Math;->min(FF)F
    move-result v0
    float-to-double v2, v0
    neg-double v2, v2
    const-wide v4, 0x4020797497e89f4fL    # e / 0.33
    mul-double/2addr v2, v4
    invoke-static {v2, v3}, Ljava/lang/Math;->exp(D)D
    move-result-wide v2
    double-to-float v2, v2
    sub-float/2addr v1, v2
    add-float/2addr v0, v1
    const v1, 0x3c83126f    # 0.016f
    mul-float/2addr v0, v1
    return v0
    :none
    const/4 v0, 0x0
    return v0
.end method

# which line of the content the shader shows at line p; H = height, o = stretch at the top
.method public static line(FFF)F
    .registers 8
    # p0=v5 p, p1=v6 H, p2=v7 o
    const/high16 v0, 0x3f800000    # 1.0f
    sub-float v1, p1, p0
    div-float v2, v1, p1
    const v3, 0x3f333333    # 0.7f
    mul-float/2addr v2, v3
    const v3, 0x3e99999a    # 0.3f
    add-float/2addr v2, v3
    mul-float/2addr v2, p2
    add-float/2addr v2, v0
    div-float/2addr v1, v2
    add-float v2, p2, v0
    div-float v2, p1, v2
    sub-float/2addr v2, v1
    return v2
.end method

.method public static draw(Landroid/graphics/Canvas;Landroid/graphics/RenderNode;Landroidx/compose/foundation/EdgeEffectWrapper;)V
    .registers 19
    # p0=v16 canvas, p1=v17 node, p2=v18 effects
    move-object/from16 v0, p0
    move-object/from16 v1, p1
    move-object/from16 v2, p2
    const-string v3, "debug.j3.stretch"
    const/4 v4, 0x3
    invoke-static {v3, v4}, Landroid/os/SystemProperties;->getInt(Ljava/lang/String;I)I
    move-result v3
    if-lez v3, :android
    const/16 v4, 0x10
    if-gt v3, v4, :android
    const/4 v7, 0x0
    iget-object v4, v2, Landroidx/compose/foundation/EdgeEffectWrapper;->leftEffect:Landroid/widget/EdgeEffect;
    invoke-static {v4}, Landroidx/compose/foundation/J3Stretch;->amount(Landroid/widget/EdgeEffect;)F
    move-result v4
    cmpl-float v4, v4, v7
    if-nez v4, :android
    iget-object v4, v2, Landroidx/compose/foundation/EdgeEffectWrapper;->rightEffect:Landroid/widget/EdgeEffect;
    invoke-static {v4}, Landroidx/compose/foundation/J3Stretch;->amount(Landroid/widget/EdgeEffect;)F
    move-result v4
    cmpl-float v4, v4, v7
    if-nez v4, :android
    invoke-virtual {v1}, Landroid/graphics/RenderNode;->getHeight()I
    move-result v5
    if-lez v5, :android
    invoke-virtual {v1}, Landroid/graphics/RenderNode;->getWidth()I
    move-result v6
    iget-object v4, v2, Landroidx/compose/foundation/EdgeEffectWrapper;->topEffect:Landroid/widget/EdgeEffect;
    invoke-static {v4}, Landroidx/compose/foundation/J3Stretch;->amount(Landroid/widget/EdgeEffect;)F
    move-result v4
    iget-object v2, v2, Landroidx/compose/foundation/EdgeEffectWrapper;->bottomEffect:Landroid/widget/EdgeEffect;
    invoke-static {v2}, Landroidx/compose/foundation/J3Stretch;->amount(Landroid/widget/EdgeEffect;)F
    move-result v2
    # the node keeps the sum of all stretches so far (Compose takes last frame's away again): start from zero in every case
    invoke-virtual {v1}, Landroid/graphics/RenderNode;->clearStretch()Z
    cmpl-float v8, v4, v7
    if-nez v8, :top
    cmpl-float v8, v2, v7
    if-eqz v8, :android
    goto :strips
    :top
    cmpl-float v8, v2, v7
    if-eqz v8, :strips
    # both ends at once: Android's way
    sub-float/2addr v4, v2
    int-to-float v8, v6
    int-to-float v9, v5
    invoke-virtual {v1, v7, v4, v8, v9}, Landroid/graphics/RenderNode;->stretch(FFFF)Z
    goto :android
    :strips
    # v0 canvas v1 node v2 bottom v3 N v4 top v5 H v6 W v7 0f v8 i
    const/4 v8, 0x0
    :next
    if-ge v8, v3, :done
    mul-int v9, v8, v5
    div-int/2addr v9, v3
    add-int/lit8 v10, v8, 0x1
    mul-int/2addr v10, v5
    div-int/2addr v10, v3
    int-to-float v11, v9
    int-to-float v12, v10
    int-to-float v13, v5
    cmpl-float v14, v4, v7
    if-eqz v14, :bottom
    invoke-static {v11, v13, v4}, Landroidx/compose/foundation/J3Stretch;->line(FFF)F
    move-result v14
    invoke-static {v12, v13, v4}, Landroidx/compose/foundation/J3Stretch;->line(FFF)F
    move-result v15
    goto :have
    :bottom
    sub-float v14, v13, v11
    invoke-static {v14, v13, v2}, Landroidx/compose/foundation/J3Stretch;->line(FFF)F
    move-result v14
    sub-float v14, v13, v14
    sub-float v15, v13, v12
    invoke-static {v15, v13, v2}, Landroidx/compose/foundation/J3Stretch;->line(FFF)F
    move-result v15
    sub-float v15, v13, v15
    :have
    # v14, v15 = content lines at the strip's edges v11, v12
    sub-float/2addr v15, v14
    sub-float/2addr v12, v11
    div-float/2addr v12, v15
    mul-float/2addr v14, v12
    sub-float/2addr v11, v14
    invoke-virtual {v0}, Landroid/graphics/Canvas;->save()I
    move-result v13
    const/4 v14, 0x0
    invoke-virtual {v0, v14, v9, v6, v10}, Landroid/graphics/Canvas;->clipRect(IIII)Z
    invoke-virtual {v0, v7, v11}, Landroid/graphics/Canvas;->translate(FF)V
    const/high16 v14, 0x3f800000    # 1.0f
    invoke-virtual {v0, v14, v12}, Landroid/graphics/Canvas;->scale(FF)V
    invoke-virtual {v0, v1}, Landroid/graphics/Canvas;->drawRenderNode(Landroid/graphics/RenderNode;)V
    invoke-virtual {v0, v13}, Landroid/graphics/Canvas;->restoreToCount(I)V
    add-int/lit8 v8, v8, 0x1
    goto :next
    :done
    return-void
    :android
    invoke-virtual {v0, v1}, Landroid/graphics/Canvas;->drawRenderNode(Landroid/graphics/RenderNode;)V
    return-void
.end method
