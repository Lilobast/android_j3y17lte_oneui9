# fade2.sh: SystemUI.in.apk -> SystemUI2.apk with FadeMask2.smali and FadeMaskKt.fadingEdge without the full-size offscreen layer
set -e; cd "$(dirname "$0")/../../tools/dexlib2"; J="$(ls *.jar | tr '\n' ';')."; rm -rf fm2; mkdir fm2
P=com/android/systemui/samsung/common; java -cp "$J" com.android.tools.smali.baksmali.Main d classes3.dex -o fm2/a --classes 'Lcom/android/systemui/samsung/common/FadeMaskKt;'
f=fm2/a/$P/FadeMaskKt.smali; [ "$(grep -c 'sget v11, .*CompositingStrategy;->Offscreen:I' $f)" = 1 ]; sed -i 's/sget v11, .*CompositingStrategy;->Offscreen:I/const\/4 v11, 0x0/' $f
mkdir -p fm2/s; cp $f ../../src/dexpatch/FadeMask2.smali fm2/s/; java -cp "$J" com.android.tools.smali.smali.Main a fm2/s -o fm2.dex; java -cp "$J" DexMerge classes3.dex fm2.dex classes3-2.dex
"${PY:-/c/Program Files/Python313/python}" ../../src/dexpatch/apkput.py SystemUI.in.apk classes3.dex classes3-2.dex SystemUI2.apk
